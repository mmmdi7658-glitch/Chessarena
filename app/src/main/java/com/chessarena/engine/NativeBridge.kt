package com.chessarena.engine

/** JNI facade for the portable C++ chess/search/training core. */
object NativeBridge {
    init {
        System.loadLibrary("chessarena")
    }

    external fun nativeCreate(directory: String): Long
    external fun nativeClose(handle: Long)
    external fun nativeLegalMoves(fen: String): String
    external fun nativeMakeMove(fen: String, uci: String): String
    external fun nativeStatus(fen: String): String
    external fun nativeBestMove(handle: Long, fen: String, simulations: Int): String
    external fun nativeTrain(handle: Long, games: Int, simulations: Int, learningRate: Float): Boolean
    external fun nativePause(handle: Long, pause: Boolean)
    external fun nativeStop(handle: Long)
    external fun nativeProgress(handle: Long): String
    external fun nativeEvolution(handle: Long, candidates: Int, gamesPerCandidate: Int, simulations: Int): String
    external fun nativeSave(handle: Long): Boolean
}
