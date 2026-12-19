#pragma once
#include "network.hpp"
#include <cstdint>
#include <memory>
#include <random>
#include <vector>

namespace ca {
struct SearchResult {
    Move move{};
    std::vector<PolicyTarget> policy;
    int simulations=0;
    float rootValue=0;
};
class Mcts {
public:
    explicit Mcts(const Network& network,uint64_t seed=0x4D435453ULL);
    SearchResult search(const Position& root,int simulations,float temperature=0.0f,bool explorationNoise=false);
private:
    struct Node;
    struct Edge { Move move;float prior=0;int visits=0;double valueSum=0;std::unique_ptr<Node> child; };
    struct Node { Position position;int visits=0;bool expanded=false;std::vector<Edge> edges;float value=0;explicit Node(const Position&p):position(p){} };
    const Network& network_;
    std::mt19937_64 rng_;
    float simulate(Node& node,int depth);
    float terminalValue(const Position& p,bool& terminal) const;
    void expand(Node& node,bool rootNoise=false);
};
} // namespace ca
