#include "chess.hpp"
#include "network.hpp"
#include "mcts.hpp"
#include "trainer.hpp"
#include <cassert>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <fstream>
#include <iterator>
#include <numeric>

static void corruptLastByte(const std::string& path) {
    std::fstream f(path,std::ios::in|std::ios::out|std::ios::binary);
    assert(f.good());
    f.seekg(-1,std::ios::end);char value=0;f.read(&value,1);assert(f.good());
    value=static_cast<char>(value^0x5a);f.seekp(-1,std::ios::end);f.write(&value,1);f.flush();assert(f.good());
}

int main(){
    using namespace ca;
    Position start;std::string error;assert(parseFen(START_FEN,start,&error));
    assert(legalMoves(start).size()==20);
    assert(perft(start,1)==20);assert(perft(start,2)==400);assert(perft(start,3)==8902);assert(perft(start,4)==197281);
    Position kiwi;assert(parseFen("r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1",kiwi,&error));
    assert(perft(kiwi,1)==48);assert(perft(kiwi,2)==2039);assert(perft(kiwi,3)==97862);
    Position ep;assert(parseFen("8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1",ep,&error));
    assert(perft(ep,1)==14);assert(perft(ep,2)==191);assert(perft(ep,3)==2812);assert(perft(ep,4)==43238);
    Move move;assert(parseUci("e2e4",start,move));Position after=applyMove(start,move);
    assert(toFen(after)=="rnbqkbnr/pppppppp/8/8/4P3/8/PPPP1PPP/RNBQKBNR b KQkq e3 0 1");
    assert(!parseUci("e2e5",start,move));
    Position invalidEp;assert(!parseFen("4k3/8/8/8/8/8/8/4K3 w - e4 0 1",invalidEp,&error));
    Position pinnedEp;assert(parseFen("8/8/8/4KPpr/8/8/8/7k w - g6 0 1",pinnedEp,&error));
    assert(!parseUci("f5g6",pinnedEp,move));
    Position castle;assert(parseFen("r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1",castle,&error));
    assert(parseUci("e1g1",castle,move));assert(toFen(applyMove(castle,move)).find("R4RK1")!=std::string::npos);
    Position attackedCastle;assert(parseFen("r3k2r/8/8/8/8/8/5r2/R3K2R w KQkq - 0 1",attackedCastle,&error));
    assert(!parseUci("e1g1",attackedCastle,move));
    Position promotion;assert(parseFen("4k3/P7/8/8/8/8/8/4K3 w - - 0 1",promotion,&error));
    assert(parseUci("a7a8n",promotion,move));assert(toFen(applyMove(promotion,move)).find("N3k3")!=std::string::npos);
    Position fifty;assert(parseFen("4k3/8/8/8/8/8/8/R3K3 w - - 100 1",fifty,&error));assert(gameStatus(fifty)=="claimable_draw");
    Position seventyFive;assert(parseFen("4k3/8/8/8/8/8/8/R3K3 w - - 150 1",seventyFive,&error));assert(gameStatus(seventyFive)=="draw");
    Network network(1234);auto evaluation=network.evaluate(start);assert(evaluation.policy.size()==20);float total=0;for(auto&item:evaluation.policy)total+=item.probability;assert(std::abs(total-1.0f)<1e-4f);
    Mcts search(network,1);auto oneVisit=search.search(start,1,1.0f,true);assert(oneVisit.policy.size()==1);assert(std::abs(oneVisit.policy.front().probability-1.0f)<1e-5f);
    auto result=search.search(start,16,1.0f,true);assert(!result.policy.empty());assert(!toUci(result.move).empty());
    float policySum=0.0f;for(const auto&t:result.policy)policySum+=t.probability;assert(std::abs(policySum-1.0f)<1e-4f);
    TrainingSample sample;sample.position=start;sample.policy=result.policy;sample.outcome=0.1f;network.trainSample(sample);assert(network.step()==1);
    const std::string checkpoint="/tmp/chessarena-test-model.cnn";assert(network.save(checkpoint,&error));Network restored(55);assert(restored.load(checkpoint,&error));assert(restored.step()==1);assert(restored.evaluate(start).policy.size()==20);
    const std::string badCheckpoint=checkpoint+".corrupt";std::filesystem::copy_file(checkpoint,badCheckpoint,std::filesystem::copy_options::overwrite_existing);corruptLastByte(badCheckpoint);Network untouched(55);assert(!untouched.load(badCheckpoint,&error));assert(untouched.step()==0);
    ExperienceBuffer replay(16);replay.add(sample);assert(replay.size()==1);const std::string replayPath="/tmp/chessarena-test-experience.cab";assert(replay.save(replayPath,&error));ExperienceBuffer replayRestored(16);assert(replayRestored.load(replayPath,&error));assert(replayRestored.size()==1);assert(replayRestored.samples().front().policy.size()==sample.policy.size());
    const std::string badReplay=replayPath+".corrupt";std::filesystem::copy_file(replayPath,badReplay,std::filesystem::copy_options::overwrite_existing);corruptLastByte(badReplay);ExperienceBuffer rejected(16);assert(!rejected.load(badReplay,&error));assert(rejected.size()==0);
    std::filesystem::remove(checkpoint);std::filesystem::remove(badCheckpoint);std::filesystem::remove(replayPath);std::filesystem::remove(badReplay);
    const std::string engineDir="/tmp/chessarena-engine-integration";
    std::filesystem::remove_all(engineDir);
    {
        Engine engine(engineDir);
        assert(engine.startTraining(1,2,0.0007f,&error));
        auto training=engine.progress();
        assert(!training.running);assert(training.completedGames==1);assert(training.trainingSteps>0);assert(training.positions>0);
        assert(engine.save(&error));
        std::string evolutionReport;
        assert(engine.runEvolution(1,2,2,&evolutionReport));
        auto evolution=engine.progress();
        assert(!evolution.running);assert(evolution.evolution==false);assert(evolution.completedGames==2);
        assert(evolution.targetGames==2);assert(evolutionReport.find("Candidate 1")!=std::string::npos);
    }
    {
        Engine restoredEngine(engineDir);
        auto best=restoredEngine.chooseMove(START_FEN,2);
        assert(best.size()==4);assert(parseUci(best,start,move));
    }
    std::filesystem::remove_all(engineDir);
    std::cout<<"Chess Arena native tests passed: legal move perft, special rules, MCTS, NN training, atomic checkpoints, replay validation, self-play training, evolution tournament and engine reload.\n";
}
