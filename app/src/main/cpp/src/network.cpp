#include "network.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <sstream>

namespace ca {
namespace {
constexpr size_t O_W1=0;
constexpr size_t O_B1=Network::HIDDEN*Network::INPUTS;
constexpr size_t O_WP=O_B1+Network::HIDDEN;
constexpr size_t O_BP=O_WP+Network::ACTIONS*Network::HIDDEN;
constexpr size_t O_WPROMO=O_BP+Network::ACTIONS;
constexpr size_t O_BPROMO=O_WPROMO+4*Network::HIDDEN;
constexpr size_t O_WV=O_BPROMO+4;
constexpr size_t O_BV=O_WV+Network::HIDDEN;
constexpr uint32_t MODEL_VERSION=2;
constexpr uint64_t MODEL_MAGIC=0x43484152454E4131ULL; // CHARENA1
constexpr uint64_t BUFFER_MAGIC=0x4348415242554631ULL;
constexpr uint32_t BUFFER_VERSION=2;
uint64_t checksum(const void* data,size_t bytes) {const auto* p=static_cast<const uint8_t*>(data);uint64_t h=1469598103934665603ULL;for(size_t i=0;i<bytes;++i){h^=p[i];h*=1099511628211ULL;}return h;}
int kindOfLocal(int8_t p){return p<0?-p:p;}
int promoBucket(int p){switch(p){case KNIGHT:return 1;case BISHOP:return 2;case ROOK:return 3;case QUEEN:return 4;default:return 0;}}
template<typename T,typename Stream> bool writeValue(Stream& f,const T& v){f.write(reinterpret_cast<const char*>(&v),sizeof(T));return f.good();}
template<typename T,typename Stream> bool readValue(Stream& f,T& v){f.read(reinterpret_cast<char*>(&v),sizeof(T));return f.good();}
void encodePosition(std::ostream& f,const Position& p){f.write(reinterpret_cast<const char*>(p.board.data()),p.board.size());writeValue(f,p.side);writeValue(f,p.castling);writeValue(f,p.ep);writeValue(f,p.halfmove);writeValue(f,p.fullmove);}
bool decodePosition(std::istream& f,Position& p){f.read(reinterpret_cast<char*>(p.board.data()),p.board.size());return f.good()&&readValue(f,p.side)&&readValue(f,p.castling)&&readValue(f,p.ep)&&readValue(f,p.halfmove)&&readValue(f,p.fullmove);}
}

Network::Network(uint64_t seed):params_(PARAMS,0.0f),adamM_(PARAMS,0.0f),adamV_(PARAMS,0.0f) {
    if(seed==0){std::random_device rd;seed=(static_cast<uint64_t>(rd())<<32U)^static_cast<uint64_t>(rd());}
    std::mt19937_64 rng(seed);std::normal_distribution<float> d1(0.0f,std::sqrt(2.0f/INPUTS));
    for(size_t i=O_W1;i<O_B1;++i)params_[i]=d1(rng);
    std::normal_distribution<float> dout(0.0f,0.008f);
    for(size_t i=O_WP;i<O_BP;++i)params_[i]=dout(rng);
    for(size_t i=O_WPROMO;i<O_BPROMO;++i)params_[i]=dout(rng);
    // Zero value head: the model starts with no encoded chess preference.
}
std::vector<float> Network::encode(const Position& p) {
    std::vector<float> x(INPUTS,0.0f);
    for(int s=0;s<128;++s)if((s&0x88)==0&&p.board[s]) {int rank=s>>4,file=s&7,sq=rank*8+file;int plane=p.board[s]>0?0:6;x[(plane+kindOfLocal(p.board[s])-1)*64+sq]=1.0f;}
    for(int sq=0;sq<64;++sq)x[12*64+sq]=static_cast<float>(p.side);
    if(p.castling&1)std::fill(x.begin()+13*64,x.begin()+14*64,1.0f);
    if(p.castling&2)std::fill(x.begin()+14*64,x.begin()+15*64,1.0f);
    if(p.castling&4)std::fill(x.begin()+15*64,x.begin()+16*64,1.0f);
    if(p.castling&8)std::fill(x.begin()+16*64,x.begin()+17*64,1.0f);
    if(p.ep>=0){int sq=(p.ep>>4)*8+(p.ep&7);x[17*64+sq]=1.0f;}
    const float clock=static_cast<float>(std::min<int>(p.halfmove,150))/150.0f;
    std::fill(x.begin()+18*64,x.begin()+19*64,clock);
    return x;
}
float Network::logit(int action,const std::vector<float>& h) const {const size_t base=O_WP+static_cast<size_t>(action)*HIDDEN;float v=params_[O_BP+action];for(int i=0;i<HIDDEN;++i)v+=params_[base+i]*h[i];return v;}
float Network::promoLogit(int promo,const std::vector<float>& h) const {const int b=promoBucket(promo);if(!b)return 0;const size_t base=O_WPROMO+static_cast<size_t>(b-1)*HIDDEN;float v=params_[O_BPROMO+b-1];for(int i=0;i<HIDDEN;++i)v+=params_[base+i]*h[i];return v;}
EvalResult Network::evaluate(const Position& p) const {
    const auto moves=legalMoves(p);EvalResult result;if(moves.empty()){result.value=inCheck(p,p.side)?-1.0f:0.0f;return result;}
    auto x=encode(p);std::vector<float> h(HIDDEN);
    for(int j=0;j<HIDDEN;++j){float z=params_[O_B1+j];const size_t row=O_W1+static_cast<size_t>(j)*INPUTS;for(int i=0;i<INPUTS;++i)z+=params_[row+i]*x[i];h[j]=std::max(0.0f,z);}
    float v=params_[O_BV];for(int j=0;j<HIDDEN;++j)v+=params_[O_WV+j]*h[j];result.value=std::tanh(v);
    std::vector<float> logits;logits.reserve(moves.size());float maxLogit=-std::numeric_limits<float>::infinity();
    for(const Move& m:moves){int a=actionIndex(m);float z=logit(a,h)+promoLogit(m.promotion,h);logits.push_back(z);maxLogit=std::max(maxLogit,z);}
    double sum=0;for(float z:logits)sum+=std::exp(std::clamp(z-maxLogit,-40.0f,0.0f));
    result.policy.reserve(moves.size());for(size_t i=0;i<moves.size();++i)result.policy.push_back({moves[i],static_cast<float>(std::exp(std::clamp(logits[i]-maxLogit,-40.0f,0.0f))/sum)});
    return result;
}
void Network::adamUpdate(const std::vector<float>& grad,float lr) {
    ++step_;const float b1=0.9f,b2=0.999f,eps=1e-8f;const float c1=1.0f-std::pow(b1,static_cast<float>(step_)),c2=1.0f-std::pow(b2,static_cast<float>(step_));
    for(size_t i=0;i<params_.size();++i){float g=std::clamp(grad[i],-5.0f,5.0f);adamM_[i]=b1*adamM_[i]+(1-b1)*g;adamV_[i]=b2*adamV_[i]+(1-b2)*g*g;float mh=adamM_[i]/c1,vh=adamV_[i]/c2;params_[i]-=lr*mh/(std::sqrt(vh)+eps);}
}
void Network::trainSample(const TrainingSample& sample,float lr) {
    if(sample.policy.empty())return;
    auto legal=legalMoves(sample.position);if(legal.empty())return;
    auto x=encode(sample.position);std::vector<float> h(HIDDEN),pre(HIDDEN);
    for(int j=0;j<HIDDEN;++j){float z=params_[O_B1+j];size_t row=O_W1+static_cast<size_t>(j)*INPUTS;for(int i=0;i<INPUTS;++i)z+=params_[row+i]*x[i];pre[j]=z;h[j]=std::max(0.0f,z);}
    std::vector<float> logits;logits.reserve(legal.size());float mx=-std::numeric_limits<float>::infinity();
    for(auto&m:legal){float z=logit(actionIndex(m),h)+promoLogit(m.promotion,h);logits.push_back(z);mx=std::max(mx,z);}
    double denom=0;for(float z:logits)denom+=std::exp(std::clamp(z-mx,-40.0f,0.0f));
    std::vector<float> grad(PARAMS,0.0f),dh(HIDDEN,0.0f);
    for(size_t i=0;i<legal.size();++i){const Move&m=legal[i];const int key=actionIndex(m)*5+promoBucket(m.promotion);float target=0;for(const auto&t:sample.policy)if(t.key==key){target=t.probability;break;}
        const float prob=static_cast<float>(std::exp(std::clamp(logits[i]-mx,-40.0f,0.0f))/denom);const float dz=prob-target;const size_t row=O_WP+static_cast<size_t>(actionIndex(m))*HIDDEN;
        for(int j=0;j<HIDDEN;++j){grad[row+j]+=dz*h[j];dh[j]+=dz*params_[row+j];}grad[O_BP+actionIndex(m)]+=dz;
        int pb=promoBucket(m.promotion);if(pb){size_t pr=O_WPROMO+static_cast<size_t>(pb-1)*HIDDEN;for(int j=0;j<HIDDEN;++j){grad[pr+j]+=dz*h[j];dh[j]+=dz*params_[pr+j];}grad[O_BPROMO+pb-1]+=dz;}
    }
    float valueRaw=params_[O_BV];for(int j=0;j<HIDDEN;++j)valueRaw+=params_[O_WV+j]*h[j];float pred=std::tanh(valueRaw);float dv=2.0f*(pred-std::clamp(sample.outcome,-1.0f,1.0f))*(1.0f-pred*pred);
    grad[O_BV]+=dv;for(int j=0;j<HIDDEN;++j){grad[O_WV+j]+=dv*h[j];dh[j]+=dv*params_[O_WV+j];}
    for(int j=0;j<HIDDEN;++j){if(pre[j]<=0)continue;const float dz=dh[j];grad[O_B1+j]+=dz;size_t row=O_W1+static_cast<size_t>(j)*INPUTS;for(int i=0;i<INPUTS;++i)grad[row+i]+=dz*x[i];}
    // Cross-entropy is averaged per sampled position; do not dilute the value loss by branching factor.
    adamUpdate(grad,lr);
}
void Network::mutate(float sigma,uint64_t seed) {
    std::mt19937_64 rng(seed);
    std::normal_distribution<float> normal(0.0f,1.0f);
    const float relativeSigma=std::clamp(sigma,0.0f,1.0f);
    for(float& value:params_){
        const float localScale=std::max(std::abs(value),0.01f);
        value+=normal(rng)*relativeSigma*localScale;
    }
}
void Network::setParameters(const std::vector<float>& v){if(v.size()==params_.size()){params_=v;std::fill(adamM_.begin(),adamM_.end(),0);std::fill(adamV_.begin(),adamV_.end(),0);step_=0;}}
bool Network::save(const std::string& path,std::string* error) const {
    const std::string tmp=path+".tmp";
    std::ofstream f(tmp,std::ios::binary|std::ios::trunc);
    if(!f){if(error)*error="Cannot open checkpoint temporary file";return false;}
    writeValue(f,MODEL_MAGIC);writeValue(f,MODEL_VERSION);writeValue(f,step_);
    const uint64_t count=params_.size();writeValue(f,count);
    f.write(reinterpret_cast<const char*>(params_.data()),static_cast<std::streamsize>(params_.size()*sizeof(float)));
    f.write(reinterpret_cast<const char*>(adamM_.data()),static_cast<std::streamsize>(adamM_.size()*sizeof(float)));
    f.write(reinterpret_cast<const char*>(adamV_.data()),static_cast<std::streamsize>(adamV_.size()*sizeof(float)));
    f.flush();
    if(!f.good()){if(error)*error="Failed writing checkpoint";f.close();std::filesystem::remove(tmp);return false;}
    f.close();
    std::ifstream checkFile(tmp,std::ios::binary);
    if(!checkFile){if(error)*error="Cannot verify checkpoint temporary file";std::filesystem::remove(tmp);return false;}
    std::vector<char> bytes((std::istreambuf_iterator<char>(checkFile)),{});
    const uint64_t hash=checksum(bytes.data(),bytes.size());
    std::ofstream append(tmp,std::ios::binary|std::ios::app);
    if(!append||!writeValue(append,hash)){if(error)*error="Failed writing checkpoint checksum";append.close();std::filesystem::remove(tmp);return false;}
    append.flush();if(!append.good()){if(error)*error="Failed flushing checkpoint checksum";append.close();std::filesystem::remove(tmp);return false;}append.close();
    // Android/Linux rename replaces the destination atomically; never delete the prior good file first.
    std::error_code ec;std::filesystem::rename(tmp,path,ec);
    if(ec){if(error)*error="Atomic checkpoint rename failed: "+ec.message();std::filesystem::remove(tmp);return false;}
    return true;
}
bool Network::load(const std::string& path,std::string* error) {
    std::ifstream f(path,std::ios::binary);
    if(!f){if(error)*error="Checkpoint not found";return false;}
    std::vector<char> bytes((std::istreambuf_iterator<char>(f)),{});
    const uint64_t expected=sizeof(uint64_t)+sizeof(uint32_t)+sizeof(uint64_t)+sizeof(uint64_t)
        +static_cast<uint64_t>(params_.size())*sizeof(float)*3U+sizeof(uint64_t);
    if(bytes.size()!=expected){if(error)*error="Checkpoint size does not match this model version";return false;}
    uint64_t stored=0;std::memcpy(&stored,bytes.data()+bytes.size()-sizeof(uint64_t),sizeof(uint64_t));
    if(checksum(bytes.data(),bytes.size()-sizeof(uint64_t))!=stored){if(error)*error="Checkpoint checksum mismatch";return false;}
    std::istringstream in(std::string(bytes.data(),bytes.size()-sizeof(uint64_t)),std::ios::in|std::ios::binary);
    uint64_t magic=0,step=0,count=0;uint32_t version=0;
    if(!readValue(in,magic)||!readValue(in,version)||!readValue(in,step)||!readValue(in,count)
       ||magic!=MODEL_MAGIC||version!=MODEL_VERSION||count!=params_.size()){
        if(error)*error="Unsupported checkpoint format";
        return false;
    }
    std::vector<float> newParams(params_.size()),newM(adamM_.size()),newV(adamV_.size());
    auto readArray=[&](std::vector<float>& a){in.read(reinterpret_cast<char*>(a.data()),static_cast<std::streamsize>(a.size()*sizeof(float)));return in.good();};
    if(!readArray(newParams)||!readArray(newM)||!readArray(newV)){if(error)*error="Truncated checkpoint";return false;}
    params_=std::move(newParams);adamM_=std::move(newM);adamV_=std::move(newV);step_=step;
    return true;
}

void ExperienceBuffer::add(TrainingSample s){if(samples_.size()<capacity_)samples_.push_back(std::move(s));else{samples_[cursor_]=std::move(s);cursor_=(cursor_+1)%capacity_;}}
bool ExperienceBuffer::save(const std::string& path,std::string* error) const {
    const std::string tmp=path+".tmp";
    std::ofstream f(tmp,std::ios::binary|std::ios::trunc);
    if(!f){if(error)*error="Cannot open experience buffer";return false;}
    writeValue(f,BUFFER_MAGIC);writeValue(f,BUFFER_VERSION);
    const uint64_t count=samples_.size();const uint64_t cursor=cursor_;
    writeValue(f,count);writeValue(f,cursor);
    for(const auto&s:samples_){
        encodePosition(f,s.position);writeValue(f,s.outcome);
        const uint16_t n=static_cast<uint16_t>(s.policy.size());writeValue(f,n);
        for(const auto&t:s.policy){writeValue(f,t.key);writeValue(f,t.probability);}
    }
    f.flush();if(!f.good()){if(error)*error="Failed writing experience buffer";f.close();std::filesystem::remove(tmp);return false;}f.close();
    std::ifstream checkFile(tmp,std::ios::binary);if(!checkFile){if(error)*error="Cannot verify experience buffer";std::filesystem::remove(tmp);return false;}
    std::vector<char> bytes((std::istreambuf_iterator<char>(checkFile)),{});
    const uint64_t hash=checksum(bytes.data(),bytes.size());
    std::ofstream append(tmp,std::ios::binary|std::ios::app);
    if(!append||!writeValue(append,hash)){if(error)*error="Failed writing replay checksum";append.close();std::filesystem::remove(tmp);return false;}
    append.flush();if(!append.good()){if(error)*error="Failed flushing replay checksum";append.close();std::filesystem::remove(tmp);return false;}append.close();
    std::error_code ec;std::filesystem::rename(tmp,path,ec);
    if(ec){if(error)*error="Atomic experience-buffer rename failed: "+ec.message();std::filesystem::remove(tmp);return false;}
    return true;
}
bool ExperienceBuffer::load(const std::string& path,std::string* error) {
    std::ifstream f(path,std::ios::binary);if(!f){if(error)*error="Experience buffer not found";return false;}
    std::vector<char> bytes((std::istreambuf_iterator<char>(f)),{});
    if(bytes.size()<sizeof(uint64_t)*3+sizeof(uint32_t)){if(error)*error="Experience buffer is too small";return false;}
    uint64_t stored=0;std::memcpy(&stored,bytes.data()+bytes.size()-sizeof(uint64_t),sizeof(uint64_t));
    if(checksum(bytes.data(),bytes.size()-sizeof(uint64_t))!=stored){if(error)*error="Experience buffer checksum mismatch";return false;}
    std::istringstream in(std::string(bytes.data(),bytes.size()-sizeof(uint64_t)),std::ios::in|std::ios::binary);
    uint64_t magic=0,count=0,cursor=0;uint32_t version=0;
    if(!readValue(in,magic)||!readValue(in,version)||!readValue(in,count)||!readValue(in,cursor)
       ||magic!=BUFFER_MAGIC||version!=BUFFER_VERSION||count>capacity_){if(error)*error="Invalid experience buffer header";return false;}
    std::vector<TrainingSample> loaded;loaded.reserve(static_cast<size_t>(count));
    for(uint64_t i=0;i<count;++i){
        TrainingSample sample;
        if(!decodePosition(in,sample.position)||!readValue(in,sample.outcome)){if(error)*error="Truncated experience sample";return false;}
        uint16_t n=0;if(!readValue(in,n)||n>512){if(error)*error="Invalid policy sample";return false;}
        float policySum=0.0f;
        for(uint16_t j=0;j<n;++j){
            PolicyTarget target;
            if(!readValue(in,target.key)||!readValue(in,target.probability)
               ||target.key>=Network::ACTIONS*5||!std::isfinite(target.probability)
               ||target.probability<0.0f||target.probability>1.0001f){if(error)*error="Invalid policy target";return false;}
            policySum+=target.probability;sample.policy.push_back(target);
        }
        if(n==0||std::abs(policySum-1.0f)>0.01f){if(error)*error="Policy target probabilities are not normalized";return false;}
        if(sample.position.side!=1&&sample.position.side!=-1){if(error)*error="Invalid replay position side";return false;}
        if(!std::isfinite(sample.outcome)||sample.outcome < -1.001f || sample.outcome > 1.001f){if(error)*error="Invalid replay outcome";return false;}
        loaded.push_back(std::move(sample));
    }
    if(in.peek()!=std::char_traits<char>::eof()){if(error)*error="Unexpected trailing replay data";return false;}
    samples_=std::move(loaded);cursor_=capacity_?static_cast<size_t>(cursor%capacity_):0;
    if(samples_.size()<capacity_)cursor_=0;
    return true;
}

} // namespace ca
