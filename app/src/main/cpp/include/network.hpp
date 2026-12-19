#pragma once
#include "chess.hpp"
#include <cstdint>
#include <random>
#include <string>
#include <utility>
#include <vector>

namespace ca {

struct PolicyMove { Move move; float probability=0; };
struct EvalResult { float value=0; std::vector<PolicyMove> policy; };
struct PolicyTarget { uint16_t key=0; float probability=0; }; // actionIndex*5 + promotion bucket
struct TrainingSample { Position position; std::vector<PolicyTarget> policy; float outcome=0; };

class Network {
public:
    static constexpr int INPUTS=19*64;
    static constexpr int HIDDEN=64;
    static constexpr int ACTIONS=64*64;
    static constexpr int PARAMS=344453;
    explicit Network(uint64_t seed=0); // seed=0 uses device entropy for a fresh from-zero model
    EvalResult evaluate(const Position& p) const;
    void trainSample(const TrainingSample& sample,float learningRate=0.0007f);
    void mutate(float sigma,uint64_t seed);
    bool save(const std::string& path,std::string* error=nullptr) const;
    bool load(const std::string& path,std::string* error=nullptr);
    uint64_t step() const { return step_; }
    const std::vector<float>& parameters() const { return params_; }
    void setParameters(const std::vector<float>& values);
private:
    std::vector<float> params_,adamM_,adamV_;
    uint64_t step_=0;
    static std::vector<float> encode(const Position& p);
    float logit(int action,const std::vector<float>& hidden) const;
    float promoLogit(int promo,const std::vector<float>& hidden) const;
    void adamUpdate(const std::vector<float>& grad,float lr);
};

class ExperienceBuffer {
public:
    explicit ExperienceBuffer(size_t capacity=12000):capacity_(capacity){}
    void add(TrainingSample sample);
    size_t size() const { return samples_.size(); }
    const std::vector<TrainingSample>& samples() const { return samples_; }
    bool save(const std::string& path,std::string* error=nullptr) const;
    bool load(const std::string& path,std::string* error=nullptr);
private:
    size_t capacity_;
    std::vector<TrainingSample> samples_;
    size_t cursor_=0;
};

} // namespace ca
