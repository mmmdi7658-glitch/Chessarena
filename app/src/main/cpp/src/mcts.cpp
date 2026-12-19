#include "mcts.hpp"
#include <algorithm>
#include <cmath>
#include <numeric>

namespace ca {
namespace {int promoBucketLocal(int p){switch(p){case KNIGHT:return 1;case BISHOP:return 2;case ROOK:return 3;case QUEEN:return 4;default:return 0;}}}
Mcts::Mcts(const Network& n,uint64_t seed):network_(n),rng_(seed){}
float Mcts::terminalValue(const Position& p,bool& terminal) const {
    auto moves=legalMoves(p);if(moves.empty()){terminal=true;return inCheck(p,p.side)?-1.0f:0.0f;}
    if(insufficientMaterial(p)||isDrawBy75Move(p)){terminal=true;return 0.0f;}terminal=false;return 0.0f;
}
void Mcts::expand(Node& node,bool rootNoise) {
    EvalResult eval=network_.evaluate(node.position);node.value=eval.value;node.edges.clear();node.edges.reserve(eval.policy.size());
    for(auto&pm:eval.policy)node.edges.push_back({pm.move,pm.probability,0,0,nullptr});
    if(rootNoise&&node.edges.size()>1){std::gamma_distribution<double> gamma(0.3,1.0);std::vector<double> noise(node.edges.size());double sum=0;for(double&v:noise){v=gamma(rng_);sum+=v;}if(sum>0)for(size_t i=0;i<noise.size();++i)node.edges[i].prior=0.75f*node.edges[i].prior+0.25f*static_cast<float>(noise[i]/sum);}
    node.expanded=true;
}
float Mcts::simulate(Node& node,int depth) {
    bool terminal=false;float tv=terminalValue(node.position,terminal);if(terminal)return tv;if(depth>=96)return 0.0f;
    if(!node.expanded){expand(node);return node.value;}
    const double root=std::sqrt(static_cast<double>(std::max(1,node.visits)));const double cpuct=1.35;
    size_t best=0;double bestScore=-1e30;
    for(size_t i=0;i<node.edges.size();++i){const Edge&e=node.edges[i];double q=e.visits?-e.valueSum/e.visits:0;double u=cpuct*e.prior*root/(1+e.visits);double score=q+u;if(score>bestScore){bestScore=score;best=i;}}
    Edge& edge=node.edges[best];if(!edge.child)edge.child=std::make_unique<Node>(applyMove(node.position,edge.move));float childValue=simulate(*edge.child,depth+1);edge.valueSum+=childValue;++edge.visits;++node.visits;return -childValue;
}
SearchResult Mcts::search(const Position& root,int simulations,float temperature,bool noise) {
    Node node(root);expand(node,noise);const int n=std::clamp(simulations,1,10000);
    SearchResult result;result.simulations=n;
    double backedUpRootValue=0.0;
    for(int i=0;i<n;++i)backedUpRootValue+=simulate(node,0);
    result.rootValue=static_cast<float>(backedUpRootValue/static_cast<double>(n));
    if(node.edges.empty())return result;
    std::vector<double> weights(node.edges.size());double sum=0;
    if(temperature<=0.001f){size_t best=0;for(size_t i=1;i<node.edges.size();++i)if(node.edges[i].visits>node.edges[best].visits)best=i;weights[best]=1;}
    else {
        const double inv=1.0/static_cast<double>(temperature);
        for(size_t i=0;i<node.edges.size();++i){
            const int visits=std::max(0,node.edges[i].visits);
            weights[i]=visits>0?std::pow(static_cast<double>(visits),inv):0.0;
            sum+=weights[i];
        }
        if(sum<=0){for(size_t i=0;i<weights.size();++i){weights[i]=node.edges[i].prior;sum+=weights[i];}}
    }
    if(sum<=0)sum=1;
    std::discrete_distribution<size_t> choose(weights.begin(),weights.end());
    size_t chosen=choose(rng_);result.move=node.edges[chosen].move;
    for(size_t i=0;i<node.edges.size();++i)if(weights[i]>0.0){float prob=temperature<=0.001f?static_cast<float>(weights[i]):static_cast<float>(weights[i]/sum);int key=actionIndex(node.edges[i].move)*5+promoBucketLocal(node.edges[i].move.promotion);result.policy.push_back({static_cast<uint16_t>(key),prob});}
    // In a zero-temperature search, retain the root's visit distribution for training.
    if(temperature<=0.001f){double total=0;for(auto&e:node.edges)total+=e.visits;result.policy.clear();for(auto&e:node.edges)if(e.visits>0)result.policy.push_back({static_cast<uint16_t>(actionIndex(e.move)*5+promoBucketLocal(e.move.promotion)),static_cast<float>(e.visits/total)});}
    return result;
}
} // namespace ca
