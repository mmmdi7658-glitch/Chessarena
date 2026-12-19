#include "chess.hpp"
#include "trainer.hpp"
#include <jni.h>
#include <atomic>
#include <memory>
#include <mutex>
#include <sstream>
#include <unordered_map>

namespace {
std::mutex gMutex;
std::unordered_map<jlong,std::shared_ptr<ca::Engine>> gEngines;
std::atomic<jlong> gNext{1};
std::string fromJava(JNIEnv* env,jstring s){if(!s)return {};const char* p=env->GetStringUTFChars(s,nullptr);if(!p)return {};std::string out(p);env->ReleaseStringUTFChars(s,p);return out;}
jstring toJava(JNIEnv* env,const std::string& s){return env->NewStringUTF(s.c_str());}
std::shared_ptr<ca::Engine> getEngine(jlong id){std::lock_guard<std::mutex> l(gMutex);auto it=gEngines.find(id);return it==gEngines.end()?nullptr:it->second;}
std::string escapeJson(const std::string&s){std::string o;for(char c:s){if(c=='"'||c=='\\'){o+='\\';o+=c;}else if(c=='\n')o+="\\n";else if(static_cast<unsigned char>(c)>=32)o+=c;}return o;}
}
extern "C" JNIEXPORT jlong JNICALL Java_com_chessarena_engine_NativeBridge_nativeCreate(JNIEnv* env,jobject,jstring directory){try{auto engine=std::make_shared<ca::Engine>(fromJava(env,directory));jlong id=gNext++;std::lock_guard<std::mutex> l(gMutex);gEngines[id]=std::move(engine);return id;}catch(...){return 0;}}
extern "C" JNIEXPORT void JNICALL Java_com_chessarena_engine_NativeBridge_nativeClose(JNIEnv*,jobject,jlong id){std::shared_ptr<ca::Engine> e;{std::lock_guard<std::mutex>l(gMutex);auto it=gEngines.find(id);if(it!=gEngines.end()){e=it->second;gEngines.erase(it);}}if(e){e->requestStop();e->waitUntilIdle();}}
extern "C" JNIEXPORT jstring JNICALL Java_com_chessarena_engine_NativeBridge_nativeLegalMoves(JNIEnv* env,jobject,jstring fen){ca::Position p;std::string err;if(!ca::parseFen(fromJava(env,fen),p,&err))return toJava(env,"ERROR:"+err);std::ostringstream o;auto moves=ca::legalMoves(p);for(size_t i=0;i<moves.size();++i){if(i)o<<';';o<<ca::toUci(moves[i]);}return toJava(env,o.str());}
extern "C" JNIEXPORT jstring JNICALL Java_com_chessarena_engine_NativeBridge_nativeMakeMove(JNIEnv* env,jobject,jstring fen,jstring uci){ca::Position p,made;std::string err;if(!ca::parseFen(fromJava(env,fen),p,&err))return toJava(env,"ERROR:"+err);ca::Move m;if(!ca::parseUci(fromJava(env,uci),p,m))return toJava(env,"ERROR:Illegal move");made=ca::applyMove(p,m);return toJava(env,ca::toFen(made));}
extern "C" JNIEXPORT jstring JNICALL Java_com_chessarena_engine_NativeBridge_nativeStatus(JNIEnv* env,jobject,jstring fen){ca::Position p;std::string err;if(!ca::parseFen(fromJava(env,fen),p,&err))return toJava(env,"ERROR:"+err);return toJava(env,ca::gameStatus(p));}
extern "C" JNIEXPORT jstring JNICALL Java_com_chessarena_engine_NativeBridge_nativeBestMove(JNIEnv* env,jobject,jlong id,jstring fen,jint sims){auto e=getEngine(id);if(!e)return toJava(env,"ERROR:Engine is closed");return toJava(env,e->chooseMove(fromJava(env,fen),sims));}
extern "C" JNIEXPORT jboolean JNICALL Java_com_chessarena_engine_NativeBridge_nativeTrain(JNIEnv*,jobject,jlong id,jint games,jint sims,jfloat lr){auto e=getEngine(id);if(!e)return JNI_FALSE;std::string error;bool ok=e->startTraining(games,sims,lr,&error);return ok?JNI_TRUE:JNI_FALSE;}
extern "C" JNIEXPORT void JNICALL Java_com_chessarena_engine_NativeBridge_nativePause(JNIEnv*,jobject,jlong id,jboolean pause){auto e=getEngine(id);if(e)e->requestPause(pause==JNI_TRUE);}
extern "C" JNIEXPORT void JNICALL Java_com_chessarena_engine_NativeBridge_nativeStop(JNIEnv*,jobject,jlong id){auto e=getEngine(id);if(e)e->requestStop();}
extern "C" JNIEXPORT jstring JNICALL Java_com_chessarena_engine_NativeBridge_nativeProgress(JNIEnv* env,jobject,jlong id){auto e=getEngine(id);if(!e)return toJava(env,"{}");auto p=e->progress();std::ostringstream o;o<<"{\"running\":"<<(p.running?"true":"false")<<",\"paused\":"<<(p.paused?"true":"false")<<",\"evolution\":"<<(p.evolution?"true":"false")<<",\"completedGames\":"<<p.completedGames<<",\"targetGames\":"<<p.targetGames<<",\"positions\":"<<p.positions<<",\"trainingSteps\":"<<p.trainingSteps<<",\"wins\":"<<p.wins<<",\"draws\":"<<p.draws<<",\"losses\":"<<p.losses<<",\"lastValue\":"<<p.lastValue<<",\"message\":\""<<escapeJson(p.message)<<"\"}";return toJava(env,o.str());}
extern "C" JNIEXPORT jstring JNICALL Java_com_chessarena_engine_NativeBridge_nativeEvolution(JNIEnv* env,jobject,jlong id,jint candidates,jint games,jint sims){auto e=getEngine(id);if(!e)return toJava(env,"ERROR:Engine is closed");std::string report;if(!e->runEvolution(candidates,games,sims,&report))return toJava(env,"ERROR:"+report);return toJava(env,report);}
extern "C" JNIEXPORT jboolean JNICALL Java_com_chessarena_engine_NativeBridge_nativeSave(JNIEnv*,jobject,jlong id){auto e=getEngine(id);return e&&e->save()?JNI_TRUE:JNI_FALSE;}
