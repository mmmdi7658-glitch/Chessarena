#include "trainer.hpp"
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <iomanip>
#include <random>
#include <stdexcept>
#include <sstream>
#include <system_error>
#include <thread>
#include <unordered_set>

namespace ca {
namespace {
std::string repetitionKey(const Position&p){std::string s; s.reserve(80);for(int i=0;i<128;++i)if((i&0x88)==0)s.push_back(static_cast<char>(p.board[i]+6));s.push_back(static_cast<char>(p.side+1));s.push_back(static_cast<char>(p.castling));s.push_back(static_cast<char>((p.ep<0?0:p.ep)+1));return s;}
float outcomeWhite(const Position&p){std::string status=gameStatus(p);if(status=="checkmate")return p.side==1?-1.0f:1.0f;return 0.0f;}
}
Engine::Engine(const std::string& dir):dataDirectory_(dir),modelPath_(dir+"/champion.cnn"),bufferPath_(dir+"/experience.cab"),network_(),replay_(12000) {
    std::filesystem::create_directories(dataDirectory_);
    std::string err;
    if(!network_.load(modelPath_,&err)){
        if(std::filesystem::exists(modelPath_)){
            const auto stamp=std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::system_clock::now().time_since_epoch()).count();
            const std::string quarantine=modelPath_+".unreadable-"+std::to_string(stamp);
            std::error_code copyError;
            std::filesystem::copy_file(modelPath_,quarantine,std::filesystem::copy_options::none,copyError);
            if(copyError){
                // Preserve the unreadable file and use a separate recovery path rather than overwriting it.
                modelPath_=dataDirectory_+"/champion-recovered.cnn";
                if(!network_.load(modelPath_,nullptr)&&!network_.save(modelPath_,&err))
                    throw std::runtime_error("Unable to initialize a fresh model: "+err);
            }else if(!network_.save(modelPath_,&err)){
                throw std::runtime_error("Unable to write initial model checkpoint: "+err);
            }
        }else if(!network_.save(modelPath_,&err)){
            throw std::runtime_error("Unable to write initial model checkpoint: "+err);
        }
    }
    std::string replayError;
    if(!replay_.load(bufferPath_,&replayError)&&std::filesystem::exists(bufferPath_)){
        const auto stamp=std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
        const std::string quarantine=bufferPath_+".unreadable-"+std::to_string(stamp);
        std::error_code copyError;
        std::filesystem::copy_file(bufferPath_,quarantine,std::filesystem::copy_options::none,copyError);
    }
    std::shared_lock<std::shared_mutex> modelLock(networkMutex_);
    std::lock_guard<std::mutex> lock(progressMutex_);
    progress_.trainingSteps=network_.step();progress_.message="Engine initialized; untrained from-zero model";
}
std::string Engine::chooseMove(const std::string& fen,int simulations){
    Position p;std::string err;if(!parseFen(fen,p,&err))return "ERROR:"+err;
    auto moves=legalMoves(p);if(moves.empty())return "NONE";
    std::shared_lock<std::shared_mutex> lock(networkMutex_);
    Mcts m(network_);auto r=m.search(p,std::max(1,simulations),0.0f,false);return toUci(r.move);
}
bool Engine::startTraining(int games,int sims,float lr,std::string* error) {
    std::lock_guard<std::mutex> workerLock(workerMutex_);
    {std::lock_guard<std::mutex> lock(progressMutex_);if(progress_.running){if(error)*error="Training is already running";return false;}progress_=TrainingProgress{};progress_.running=true;progress_.targetGames=std::clamp(games,1,100000);progress_.message="Starting self-play";progress_.trainingSteps=network_.step();}
    stop_=false;pause_=false;
    // Training is deliberately run by the caller's worker thread; Android calls this JNI method off the UI thread.
    int target=std::clamp(games,1,100000),simulations=std::clamp(sims,2,512);lr=std::clamp(lr,0.00001f,0.01f);
    std::mt19937_64 rng(std::random_device{}());
    for(int game=0;game<target&&!stop_;++game){
        while(pause_&&!stop_){std::this_thread::sleep_for(std::chrono::milliseconds(100));std::lock_guard<std::mutex> lock(progressMutex_);progress_.paused=true;progress_.message="Training paused; checkpoint remains safe";}
        if(stop_)break;
        {std::lock_guard<std::mutex> lock(progressMutex_);progress_.paused=false;progress_.message="Self-play game "+std::to_string(game+1)+" / "+std::to_string(target);}
        Position p;parseFen(START_FEN,p);std::vector<TrainingSample> gameSamples;std::unordered_set<std::string> seen;seen.insert(repetitionKey(p));int ply=0;float result=0;
        for(;ply<180&&!stop_;++ply){
            bool terminal=false;std::string status=gameStatus(p);if(status=="checkmate"){result=outcomeWhite(p);terminal=true;}else if(status=="stalemate"||status=="draw"){result=0;terminal=true;}else if(seen.count(repetitionKey(p))>=5){result=0;terminal=true;}if(terminal)break;
            while(pause_&&!stop_){std::this_thread::sleep_for(std::chrono::milliseconds(100));std::lock_guard<std::mutex> lock(progressMutex_);progress_.paused=true;progress_.message="Training paused";}
            if(stop_)break;
            const float temperature=ply<28?1.0f:0.18f;
            SearchResult sr;
            { std::shared_lock<std::shared_mutex> modelLock(networkMutex_); Mcts m(network_,rng()); sr=m.search(p,simulations,temperature,true); }
            if(sr.policy.empty())break;
            TrainingSample sample;sample.position=p;sample.policy=sr.policy;gameSamples.push_back(std::move(sample));p=applyMove(p,sr.move);seen.insert(repetitionKey(p));
            {std::lock_guard<std::mutex> lock(progressMutex_);++progress_.positions;progress_.lastValue=sr.rootValue;}
            if(p.halfmove>=150||insufficientMaterial(p)){result=0;break;}
        }
        if(stop_)break;
        if(ply>=180)result=0;
        for(auto&sample:gameSamples)sample.outcome=result*sample.position.side;
        {
            std::lock_guard<std::mutex> replayLock(replayMutex_);
            for(auto&sample:gameSamples)replay_.add(std::move(sample));
        }
        // Bounded replay updates; acquire model then replay locks in the same order used by save().
        {
            std::unique_lock<std::shared_mutex> modelLock(networkMutex_);
            std::lock_guard<std::mutex> replayLock(replayMutex_);
            if(replay_.size()){
                std::uniform_int_distribution<size_t> pick(0,replay_.size()-1);
                const int batch=std::min<int>(64,static_cast<int>(replay_.size()));
                for(int i=0;i<batch;++i)network_.trainSample(replay_.samples()[pick(rng)],lr);
            }
        }
        uint64_t currentStep=0;{std::shared_lock<std::shared_mutex> modelLock(networkMutex_);currentStep=network_.step();}
        {std::lock_guard<std::mutex> lock(progressMutex_);++progress_.completedGames;if(result>0)++progress_.wins;else if(result<0)++progress_.losses;else ++progress_.draws;progress_.trainingSteps=currentStep;}
        std::string saveError;save(&saveError);
    }
    save(nullptr);
    uint64_t finalStep=0;{std::shared_lock<std::shared_mutex> modelLock(networkMutex_);finalStep=network_.step();}
    {std::lock_guard<std::mutex> lock(progressMutex_);progress_.running=false;progress_.paused=false;progress_.message=stop_?"Training stopped safely":"Training session completed";progress_.trainingSteps=finalStep;}
    return true;
}
void Engine::requestPause(bool pause){pause_=pause;std::lock_guard<std::mutex> lock(progressMutex_);progress_.paused=pause;}
void Engine::requestStop(){stop_=true;pause_=false;}
void Engine::waitUntilIdle(){while(true){{std::lock_guard<std::mutex> lock(progressMutex_);if(!progress_.running)break;}std::this_thread::sleep_for(std::chrono::milliseconds(40));}}
TrainingProgress Engine::progress() const {std::lock_guard<std::mutex> lock(progressMutex_);return progress_;}
void Engine::setMessage(const std::string& s){std::lock_guard<std::mutex> lock(progressMutex_);progress_.message=s;}
bool Engine::save(std::string* error){
    if(error)error->clear();
    std::shared_lock<std::shared_mutex> modelLock(networkMutex_);
    const bool modelSaved=network_.save(modelPath_,error);
    std::lock_guard<std::mutex> replayLock(replayMutex_);
    std::string replayError;
    const bool replaySaved=replay_.save(bufferPath_,&replayError);
    if(!replaySaved&&error&&error->empty())*error=replayError;
    return modelSaved&&replaySaved;
}
bool Engine::gameAgainst(const Network& white,const Network& black,int sims,int& result){
    std::shared_lock<std::shared_mutex> modelLock(networkMutex_,std::defer_lock);
    if(&white==&network_||&black==&network_)modelLock.lock();
    Position p;parseFen(START_FEN,p);std::unordered_set<std::string> seen;seen.insert(repetitionKey(p));std::mt19937_64 rng(std::random_device{}());for(int ply=0;ply<160;++ply){
        while(pause_&&!stop_){std::this_thread::sleep_for(std::chrono::milliseconds(100));std::lock_guard<std::mutex> lock(progressMutex_);progress_.paused=true;progress_.message="Evolution paused";}
        if(stop_){result=0;return false;}
        auto status=gameStatus(p);if(status=="checkmate"){result=p.side==1?-1:1;return true;}if(status=="stalemate"||status=="draw"||seen.count(repetitionKey(p))>=5||p.halfmove>=150){result=0;return true;}const Network& net=p.side==1?white:black;Mcts m(net,rng());auto sr=m.search(p,sims,0.12f,false);if(sr.policy.empty()){result=0;return true;}p=applyMove(p,sr.move);seen.insert(repetitionKey(p));}result=0;return true;}
bool Engine::runEvolution(int candidates,int gamesPerCandidate,int sims,std::string* report){
    std::lock_guard<std::mutex> workerLock(workerMutex_);
    candidates=std::clamp(candidates,1,8);gamesPerCandidate=std::clamp(gamesPerCandidate,2,32);sims=std::clamp(sims,2,256);
    {
        std::lock_guard<std::mutex> lock(progressMutex_);
        if(progress_.running){if(report)*report="Training/evolution already running";return false;}
        progress_=TrainingProgress{};progress_.running=true;progress_.evolution=true;
        progress_.targetGames=candidates*gamesPerCandidate;progress_.message="Evolution tournament starting";
    }
    stop_=false;pause_=false;
    std::ostringstream out;int promoted=0;std::mt19937_64 rng(std::random_device{}());
    for(int c=0;c<candidates&&!stop_;++c){
        Network candidate;
        {std::shared_lock<std::shared_mutex> modelLock(networkMutex_);candidate.setParameters(network_.parameters());}
        candidate.mutate(0.15f,rng());int score=0,played=0;
        for(int g=0;g<gamesPerCandidate&&!stop_;++g){
            int result=0;bool completed=false;
            if(g%2==0)completed=gameAgainst(candidate,network_,sims,result);
            else {completed=gameAgainst(network_,candidate,sims,result);result=-result;}
            if(!completed)break;
            ++played;score+=result>0?2:result==0?1:0;
            std::lock_guard<std::mutex> lock(progressMutex_);
            ++progress_.completedGames;
            if(result>0)++progress_.wins;else if(result<0)++progress_.losses;else ++progress_.draws;
        }
        const float rate=played?static_cast<float>(score)/(2.0f*static_cast<float>(played)):0.0f;
        out<<"Candidate "<<(c+1)<<": "<<std::fixed<<std::setprecision(1)<<rate*100.0f<<"% score ("<<played<<" games)\n";
        // Promotion is allowed only after the entire balanced minimum sample is complete.
        if(!stop_&&played==gamesPerCandidate&&gamesPerCandidate>=8&&rate>=0.625f){
            std::unique_lock<std::shared_mutex> modelLock(networkMutex_);
            std::string backupError;
            if(network_.save(modelPath_+".previous",&backupError)){
                network_=std::move(candidate);
                std::string candidateError;
                if(network_.save(modelPath_,&candidateError)){
                    ++promoted;out<<"Promoted to champion.\n";
                }else{
                    Network restored;
                    if(restored.load(modelPath_+".previous",nullptr))network_=std::move(restored);
                    out<<"Promotion rolled back: "<<candidateError<<"\n";
                }
            }else out<<"Promotion skipped; champion backup failed: "<<backupError<<"\n";
        }
        {std::lock_guard<std::mutex> lock(progressMutex_);progress_.message="Evolution candidate "+std::to_string(c+1)+" / "+std::to_string(candidates);}
    }
    uint64_t currentStep=0;{std::shared_lock<std::shared_mutex> modelLock(networkMutex_);currentStep=network_.step();}
    {std::lock_guard<std::mutex> lock(progressMutex_);progress_.running=false;progress_.paused=false;progress_.evolution=false;progress_.message=stop_?"Evolution stopped safely":"Evolution tournament completed";progress_.trainingSteps=currentStep;}
    out<<"Promoted candidates: "<<promoted;
    if(report)*report=out.str();
    return true;
}
} // namespace ca
