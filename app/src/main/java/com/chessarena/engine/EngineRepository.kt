package com.chessarena.engine

import android.content.Context
import org.json.JSONObject
import java.io.File

 data class EngineProgress(
    val running: Boolean = false,
    val paused: Boolean = false,
    val evolution: Boolean = false,
    val completedGames: Int = 0,
    val targetGames: Int = 0,
    val positions: Long = 0,
    val trainingSteps: Long = 0,
    val wins: Long = 0,
    val draws: Long = 0,
    val losses: Long = 0,
    val lastValue: Float = 0f,
    val message: String = "Ready"
)

class EngineRepository(context: Context) {
    private val appContext = context.applicationContext
    private val checkpointDirectory = File(appContext.filesDir, "chess-arena/engine-v1")
    val handle: Long

    init {
        checkpointDirectory.mkdirs()
        handle = NativeBridge.nativeCreate(checkpointDirectory.absolutePath)
        check(handle != 0L) { "Could not initialize the native Chess Arena engine" }
    }

    fun legalMoves(fen: String): List<String> {
        val raw = NativeBridge.nativeLegalMoves(fen)
        if (raw.startsWith("ERROR:")) return emptyList()
        return raw.split(';').filter(String::isNotBlank)
    }

    fun makeMove(fen: String, uci: String): String = NativeBridge.nativeMakeMove(fen, uci)
    fun status(fen: String): String = NativeBridge.nativeStatus(fen)
    fun bestMove(fen: String, simulations: Int): String = NativeBridge.nativeBestMove(handle, fen, simulations)
    fun train(games: Int, simulations: Int, learningRate: Float): Boolean =
        NativeBridge.nativeTrain(handle, games, simulations, learningRate)
    fun pause(paused: Boolean) = NativeBridge.nativePause(handle, paused)
    fun stop() = NativeBridge.nativeStop(handle)
    fun save(): Boolean = NativeBridge.nativeSave(handle)
    @Volatile var lastEvolutionReport: String = ""
        private set

    fun evolve(candidates: Int, gamesPerCandidate: Int, simulations: Int): String =
        NativeBridge.nativeEvolution(handle, candidates, gamesPerCandidate, simulations).also {
            lastEvolutionReport = it
        }

    fun progress(): EngineProgress {
        val json = JSONObject(NativeBridge.nativeProgress(handle))
        return EngineProgress(
            running = json.optBoolean("running"),
            paused = json.optBoolean("paused"),
            evolution = json.optBoolean("evolution"),
            completedGames = json.optInt("completedGames"),
            targetGames = json.optInt("targetGames"),
            positions = json.optLong("positions"),
            trainingSteps = json.optLong("trainingSteps"),
            wins = json.optLong("wins"),
            draws = json.optLong("draws"),
            losses = json.optLong("losses"),
            lastValue = json.optDouble("lastValue").toFloat(),
            message = json.optString("message", "Ready")
        )
    }
}
