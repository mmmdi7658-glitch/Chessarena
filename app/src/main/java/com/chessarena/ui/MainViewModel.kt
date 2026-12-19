package com.chessarena.ui

import android.app.Application
import android.content.Context
import androidx.lifecycle.AndroidViewModel
import androidx.lifecycle.viewModelScope
import com.chessarena.ChessArenaApp
import com.chessarena.data.GameRecordEntity
import com.chessarena.data.TrainingSessionEntity
import com.chessarena.engine.EngineProgress
import com.chessarena.engine.NativeBridge
import com.chessarena.training.TrainingService
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.Job
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.flow.SharingStarted
import kotlinx.coroutines.flow.stateIn
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

const val START_FEN = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"

enum class AppTab(val label: String) { PLAY("بازی"), TRAIN("آموزش"), EVOLVE("تکامل"), HISTORY("سوابق"), SETTINGS("تنظیمات") }
enum class GameMode { ENGINE, LOCAL }
enum class BoardSkin(val title: String) { CLASSIC("کلاسیک"), WALNUT("گردویی"), MIDNIGHT("شب") }

data class GameUiState(
    val fen: String = START_FEN,
    val moveHistory: List<String> = emptyList(),
    val fenHistory: List<String> = listOf(START_FEN),
    val legalMoves: List<String> = emptyList(),
    val selectedSquare: String? = null,
    val promotionChoices: List<String> = emptyList(),
    val mode: GameMode = GameMode.ENGINE,
    val status: String = "نوبت سفید",
    val thinking: Boolean = false,
    val gameFinished: Boolean = false,
    val saved: Boolean = false,
    val claimableDraw: String? = null,
    val analysis: String = "",
    val adaptiveSimulations: Int = 16
)

data class TrainingUiState(
    val progress: EngineProgress = EngineProgress(),
    val evolutionReport: String = "",
    val isStarting: Boolean = false,
    val sessionStartedAt: Long = 0L,
    val isEvolution: Boolean = false,
    val requestedGames: Int = 0,
    val requestedSimulations: Int = 0
)

data class HistoryUiState(
    val games: List<GameRecordEntity> = emptyList(),
    val sessions: List<TrainingSessionEntity> = emptyList()
)

class MainViewModel(application: Application) : AndroidViewModel(application) {
    private val app = application as ChessArenaApp
    private val engine = app.engine
    private val dao = app.database.chessDao()
    private val preferences = application.getSharedPreferences("chess-arena-settings", Context.MODE_PRIVATE)

    private val _tab = MutableStateFlow(AppTab.PLAY)
    val tab: StateFlow<AppTab> = _tab.asStateFlow()

    private val _game = MutableStateFlow(GameUiState(adaptiveSimulations = preferences.getInt("adaptive_sims", 16)))
    val game: StateFlow<GameUiState> = _game.asStateFlow()

    private val _training = MutableStateFlow(TrainingUiState())
    val training: StateFlow<TrainingUiState> = _training.asStateFlow()

    private val _skin = MutableStateFlow(
        runCatching { BoardSkin.valueOf(preferences.getString("board_skin", "CLASSIC") ?: "CLASSIC") }.getOrDefault(BoardSkin.CLASSIC)
    )
    val skin: StateFlow<BoardSkin> = _skin.asStateFlow()

    val history = kotlinx.coroutines.flow.combine(
        dao.observeGames(), dao.observeTrainingSessions()
    ) { games, sessions -> HistoryUiState(games, sessions) }
        .stateIn(viewModelScope, SharingStarted.WhileSubscribed(5_000), HistoryUiState())

    private var progressJob: Job? = null
    private var lastSavedTrainingSession = 0L

    init {
        refreshGameLegalMoves()
    }

    fun selectTab(tab: AppTab) { _tab.value = tab }

    fun setSkin(skin: BoardSkin) {
        _skin.value = skin
        preferences.edit().putString("board_skin", skin.name).apply()
    }

    fun newGame(mode: GameMode = _game.value.mode) {
        val current = _game.value
        if (current.moveHistory.isNotEmpty() && !current.saved) {
            viewModelScope.launch(Dispatchers.IO) { saveGameRecord(current, "ناتمام") }
        }
        val sims = preferences.getInt("adaptive_sims", 16).coerceIn(8, 128)
        _game.value = GameUiState(mode = mode, adaptiveSimulations = sims)
        refreshGameLegalMoves()
    }

    fun setMode(mode: GameMode) {
        if (_game.value.mode != mode) newGame(mode)
    }

    fun tapSquare(square: String) {
        val current = _game.value
        if (current.thinking || current.gameFinished || current.promotionChoices.isNotEmpty()) return
        if (current.mode == GameMode.ENGINE && current.fen.split(' ').getOrNull(1) != "w") return
        val selected = current.selectedSquare
        if (selected == null) {
            val hasMoves = current.legalMoves.any { it.startsWith(square) }
            _game.value = current.copy(selectedSquare = if (hasMoves) square else null, status = current.status)
            return
        }
        if (selected == square) {
            _game.value = current.copy(selectedSquare = null)
            return
        }
        val matching = current.legalMoves.filter { it.startsWith(selected + square) }
        if (matching.size > 1 && matching.all { it.length == 5 }) {
            _game.value = current.copy(selectedSquare = null, promotionChoices = matching)
            return
        }
        if (matching.size == 1) {
            commitMove(matching.first())
            return
        }
        val newOrigin = current.legalMoves.any { it.startsWith(square) }
        _game.value = current.copy(selectedSquare = if (newOrigin) square else null)
    }

    fun choosePromotion(uci: String) {
        if (uci in _game.value.promotionChoices) commitMove(uci)
    }

    fun cancelPromotion() { _game.value = _game.value.copy(promotionChoices = emptyList()) }

    private fun commitMove(uci: String) {
        val current = _game.value
        val nextFen = engine.makeMove(current.fen, uci)
        if (nextFen.startsWith("ERROR:")) {
            _game.value = current.copy(status = "حرکت غیرقانونی؛ لطفاً دوباره انتخاب کن")
            refreshGameLegalMoves()
            return
        }
        val moves = current.moveHistory + uci
        val fens = current.fenHistory + nextFen
        val legal = engine.legalMoves(nextFen)
        val nativeStatus = engine.status(nextFen)
        val repeatCount = countRepeatedPositions(fens, nextFen)
        val autoRepetitionDraw = repeatCount >= 5
        val canClaimRepetition = repeatCount >= 3
        val isFinished = nativeStatus in setOf("checkmate", "stalemate", "draw") || autoRepetitionDraw
        val claim = when {
            nativeStatus == "claimable_draw" -> "قانون ۵۰ حرکت"
            canClaimRepetition -> "تکرار سه‌باره وضعیت"
            else -> null
        }
        val status = when {
            autoRepetitionDraw -> "مساوی؛ تکرار پنج‌باره"
            nativeStatus == "checkmate" -> if (nextFen.split(' ').getOrNull(1) == "w") "کیش‌ومات؛ سیاه برنده شد" else "کیش‌ومات؛ سفید برنده شد"
            nativeStatus == "stalemate" -> "مساوی؛ پات"
            nativeStatus == "draw" -> "مساوی؛ شرایط خودکار تساوی"
            claim != null -> "امکان اعلام تساوی: $claim"
            nativeStatus == "check" -> if (nextFen.split(' ').getOrNull(1) == "w") "نوبت سفید؛ کیش" else "نوبت سیاه؛ کیش"
            else -> if (nextFen.split(' ').getOrNull(1) == "w") "نوبت سفید" else "نوبت سیاه"
        }
        val updated = current.copy(
            fen = nextFen,
            moveHistory = moves,
            fenHistory = fens,
            legalMoves = legal,
            selectedSquare = null,
            promotionChoices = emptyList(),
            status = status,
            gameFinished = isFinished,
            claimableDraw = claim
        )
        _game.value = updated
        if (isFinished) {
            adjustAdaptiveStrength(updated)
            saveFinishedGame(updated, status)
        } else if (updated.mode == GameMode.ENGINE && nextFen.split(' ').getOrNull(1) == "b") {
            playEngineMove()
        }
    }

    private fun playEngineMove() {
        val current = _game.value
        _game.value = current.copy(thinking = true, status = "موتور در حال محاسبه حرکت است…")
        viewModelScope.launch {
            val best = withContext(Dispatchers.Default) {
                engine.bestMove(current.fen, current.adaptiveSimulations)
            }
            val latest = _game.value
            if (latest.fen != current.fen || latest.gameFinished) return@launch
            _game.value = latest.copy(thinking = false)
            if (best.startsWith("ERROR:") || best == "NONE" || best.length < 4) {
                _game.value = _game.value.copy(status = "موتور حرکتی برنگرداند؛ می‌توانی بازی را بازنشانی کنی", thinking = false)
            } else {
                commitMove(best)
            }
        }
    }

    private fun refreshGameLegalMoves() {
        val current = _game.value
        val legal = engine.legalMoves(current.fen)
        _game.value = current.copy(legalMoves = legal)
    }

    fun claimDraw() {
        val current = _game.value
        if (current.claimableDraw == null || current.gameFinished) return
        val finished = current.copy(gameFinished = true, claimableDraw = null, status = "مساوی اعلام شد؛ ${current.claimableDraw}")
        _game.value = finished
        saveFinishedGame(finished, finished.status)
    }

    fun analyzePosition() {
        val current = _game.value
        if (current.thinking || current.gameFinished) return
        _game.value = current.copy(analysis = "در حال تحلیل موقعیت…")
        viewModelScope.launch {
            val move = withContext(Dispatchers.Default) {
                engine.bestMove(current.fen, maxOf(24, current.adaptiveSimulations * 2))
            }
            if (_game.value.fen == current.fen) {
                _game.value = _game.value.copy(analysis = if (move.startsWith("ERROR:") || move == "NONE") "تحلیلی در دسترس نیست" else "پیشنهاد موتور: $move")
            }
        }
    }

    private fun adjustAdaptiveStrength(finished: GameUiState) {
        if (finished.mode != GameMode.ENGINE) return
        val sideToMove = finished.fen.split(' ').getOrNull(1)
        val humanWon = finished.status.contains("سفید برنده") || (finished.status.contains("کیش‌ومات") && sideToMove == "b")
        val humanLost = finished.status.contains("سیاه برنده") || (finished.status.contains("کیش‌ومات") && sideToMove == "w")
        val next = when {
            humanWon -> (finished.adaptiveSimulations + 8).coerceAtMost(128)
            humanLost -> (finished.adaptiveSimulations - 4).coerceAtLeast(8)
            else -> finished.adaptiveSimulations
        }
        preferences.edit().putInt("adaptive_sims", next).apply()
    }

    private fun saveFinishedGame(game: GameUiState, result: String) {
        if (game.saved) return
        _game.value = _game.value.copy(saved = true)
        viewModelScope.launch(Dispatchers.IO) { saveGameRecord(game, result) }
    }

    private suspend fun saveGameRecord(game: GameUiState, result: String) {
        runCatching {
            dao.insertGame(
                GameRecordEntity(
                    createdAt = System.currentTimeMillis(),
                    mode = if (game.mode == GameMode.ENGINE) "ENGINE" else "LOCAL",
                    result = result,
                    movesUci = game.moveHistory.joinToString(" "),
                    finalFen = game.fen
                )
            )
        }
    }

    private fun countRepeatedPositions(fens: List<String>, currentFen: String): Int {
        val key = repetitionKey(currentFen)
        return fens.count { repetitionKey(it) == key }
    }

    private fun repetitionKey(fen: String): String {
        val fields = fen.split(' ').toMutableList()
        if (fields.size < 4) return fen
        val ep = fields[3]
        if (ep != "-") {
            val canCapture = engine.legalMoves(fen).any { it.substring(2, 4) == ep }
            if (!canCapture) fields[3] = "-"
        }
        return fields.take(4).joinToString(" ")
    }

    fun startTraining(games: Int, simulations: Int, learningRate: Float) {
        if (_training.value.progress.running || _training.value.isStarting) return
        val now = System.currentTimeMillis()
        _training.value = _training.value.copy(isStarting = true, sessionStartedAt = now, isEvolution = false, requestedGames = games, requestedSimulations = simulations, evolutionReport = "")
        runCatching { TrainingService.startTraining(getApplication(), games, simulations, learningRate) }
            .onFailure { _training.value = _training.value.copy(isStarting = false, evolutionReport = "شروع آموزش ناموفق بود: ${it.message}") }
        observeTrainingProgress()
    }

    fun startEvolution(candidates: Int, gamesPerCandidate: Int, simulations: Int) {
        if (_training.value.progress.running || _training.value.isStarting) return
        val now = System.currentTimeMillis()
        _training.value = _training.value.copy(isStarting = true, evolutionReport = "در حال آماده‌سازی مسابقه تکامل…", sessionStartedAt = now, isEvolution = true, requestedGames = candidates * gamesPerCandidate, requestedSimulations = simulations)
        runCatching { TrainingService.startEvolution(getApplication(), candidates, gamesPerCandidate, simulations) }
            .onFailure { _training.value = _training.value.copy(isStarting = false, evolutionReport = "شروع تکامل ناموفق بود: ${it.message}") }
        observeTrainingProgress()
    }

    fun pauseTraining() {
        val paused = !_training.value.progress.paused
        engine.pause(paused)
        refreshProgressOnce()
    }

    fun stopTraining() {
        engine.stop()
        TrainingService.requestStop(getApplication())
        refreshProgressOnce()
    }

    private fun observeTrainingProgress() {
        if (progressJob?.isActive == true) return
        progressJob = viewModelScope.launch {
            delay(500)
            var sawRunning = false
            var polls = 0
            while (true) {
                val progress = withContext(Dispatchers.IO) { engine.progress() }
                val report = if (_training.value.isEvolution && engine.lastEvolutionReport.isNotBlank()) engine.lastEvolutionReport else _training.value.evolutionReport
                _training.value = _training.value.copy(
                    progress = progress,
                    isStarting = progress.running || (polls < 15 && !sawRunning),
                    evolutionReport = report
                )
                if (progress.running) sawRunning = true
                val completedWithoutObservation = !progress.running && (
                    progress.message.contains("completed", ignoreCase = true) || progress.completedGames > 0
                )
                if ((sawRunning && !progress.running) || completedWithoutObservation) {
                    _training.value = _training.value.copy(isStarting = false)
                    persistTrainingSession(progress)
                    engine.save()
                    break
                }
                if (!progress.running && !sawRunning && polls >= 15) {
                    _training.value = _training.value.copy(isStarting = false)
                    break
                }
                polls++
                delay(1_000)
            }
        }
    }

    private suspend fun persistTrainingSession(progress: EngineProgress) {
        val started = _training.value.sessionStartedAt
        if (started == 0L || started == lastSavedTrainingSession) return
        lastSavedTrainingSession = started
        runCatching {
            dao.insertTrainingSession(
                TrainingSessionEntity(
                    startedAt = started,
                    finishedAt = System.currentTimeMillis(),
                    games = progress.completedGames,
                    simulations = _training.value.requestedSimulations,
                    wins = progress.wins,
                    draws = progress.draws,
                    losses = progress.losses,
                    positions = progress.positions,
                    trainingSteps = progress.trainingSteps,
                    mode = if (_training.value.isEvolution) "EVOLUTION" else "SELF_PLAY_RL",
                    status = progress.message
                )
            )
        }
    }

    private fun refreshProgressOnce() {
        viewModelScope.launch {
            val p = withContext(Dispatchers.IO) { engine.progress() }
            _training.value = _training.value.copy(progress = p, isStarting = p.running)
        }
    }
}
