#pragma once
#include "mcts.hpp"
#include <atomic>
#include <cstdint>
#include <mutex>
#include <shared_mutex>
#include <string>

namespace ca {
struct TrainingProgress {
    bool running=false;
    bool paused=false;
    bool evolution=false;
    int completedGames=0;
    int targetGames=0;
    uint64_t positions=0;
    uint64_t trainingSteps=0;
    uint64_t wins=0,draws=0,losses=0;
    float lastValue=0;
    std::string message="Ready";
};
class Engine {
public:
    explicit Engine(const std::string& dataDirectory);
    std::string chooseMove(const std::string& fen,int simulations);
    bool startTraining(int games,int simulations,float learningRate,std::string* error=nullptr);
    void requestPause(bool pause);
    void requestStop();
    void waitUntilIdle();
    bool runEvolution(int candidates,int gamesPerCandidate,int simulations,std::string* report=nullptr);
    TrainingProgress progress() const;
    bool save(std::string* error=nullptr);
    std::string dataDirectory() const { return dataDirectory_; }
private:
    std::string dataDirectory_,modelPath_,bufferPath_;
    Network network_;
    ExperienceBuffer replay_;
    std::atomic<bool> stop_{false},pause_{false};
    mutable std::mutex progressMutex_;
    mutable std::shared_mutex networkMutex_;
    mutable std::mutex replayMutex_;
    TrainingProgress progress_;
    std::mutex workerMutex_;
    bool gameAgainst(const Network& white,const Network& black,int simulations,int& result);
    void setMessage(const std::string& text);
};
} // namespace ca
