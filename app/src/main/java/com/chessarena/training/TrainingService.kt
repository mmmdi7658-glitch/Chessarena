package com.chessarena.training

import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.app.Service
import android.content.Context
import android.content.Intent
import android.content.pm.ServiceInfo
import android.os.Build
import android.os.IBinder
import android.os.PowerManager
import androidx.core.app.NotificationCompat
import androidx.core.content.ContextCompat
import com.chessarena.ChessArenaApp
import com.chessarena.MainActivity
import java.util.concurrent.Executors
import java.util.concurrent.ScheduledExecutorService
import java.util.concurrent.TimeUnit

/** User-started foreground worker. The native trainer checkpoints after every self-play game. */
class TrainingService : Service() {
    private val executor = Executors.newSingleThreadExecutor()
    private var thermalMonitor: ScheduledExecutorService? = null

    override fun onBind(intent: Intent?): IBinder? = null

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        val action = intent?.action ?: ACTION_TRAIN
        if (action == ACTION_STOP) {
            val engine = (application as ChessArenaApp).engine
            engine.stop()
            if (!engine.progress().running) stopSelf(startId)
            return START_NOT_STICKY
        }
        if (action == ACTION_PAUSE || action == ACTION_RESUME) {
            (application as ChessArenaApp).engine.pause(action == ACTION_PAUSE)
            return START_NOT_STICKY
        }

        createChannel()
        val foregroundNotification = notification(if (action == ACTION_EVOLVE) "Evolution tournament running" else "Self-play training running")
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.UPSIDE_DOWN_CAKE) {
            startForeground(NOTIFICATION_ID, foregroundNotification, ServiceInfo.FOREGROUND_SERVICE_TYPE_SPECIAL_USE)
        } else {
            startForeground(NOTIFICATION_ID, foregroundNotification)
        }
        startThermalMonitor()
        val app = application as ChessArenaApp
        val games = intent?.getIntExtra(EXTRA_GAMES, 8) ?: 8
        val simulations = intent?.getIntExtra(EXTRA_SIMULATIONS, 12) ?: 12
        val candidates = intent?.getIntExtra(EXTRA_CANDIDATES, 2) ?: 2
        val gamesPerCandidate = intent?.getIntExtra(EXTRA_GAMES_PER_CANDIDATE, 8) ?: 8
        val learningRate = intent?.getFloatExtra(EXTRA_LEARNING_RATE, 0.0007f) ?: 0.0007f

        executor.execute {
            try {
                if (action == ACTION_EVOLVE) {
                    app.engine.evolve(candidates, gamesPerCandidate, simulations)
                } else {
                    app.engine.train(games, simulations, learningRate)
                }
                app.engine.save()
            } finally {
                // Stop even if a later STOP command incremented Android's startId.
                stopSelf()
            }
        }
        return START_NOT_STICKY
    }

    override fun onDestroy() {
        thermalMonitor?.shutdownNow()
        executor.shutdown()
        super.onDestroy()
    }

    private fun startThermalMonitor() {
        if (thermalMonitor != null) return
        thermalMonitor = Executors.newSingleThreadScheduledExecutor().also { scheduler ->
            scheduler.scheduleAtFixedRate({
                if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
                    val power = getSystemService(POWER_SERVICE) as PowerManager
                    val severe = power.currentThermalStatus >= PowerManager.THERMAL_STATUS_SEVERE
                    if (severe) {
                        val engine = (application as ChessArenaApp).engine
                        // Re-apply if the user attempts to resume before the device has cooled.
                        if (!engine.progress().paused) engine.pause(true)
                    }
                }
            }, 10, 10, TimeUnit.SECONDS)
        }
    }

    private fun createChannel() {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
            val channel = NotificationChannel(CHANNEL_ID, "Chess Arena training", NotificationManager.IMPORTANCE_LOW)
            getSystemService(NotificationManager::class.java).createNotificationChannel(channel)
        }
    }

    private fun notification(message: String): Notification {
        val openIntent = Intent(this, MainActivity::class.java)
        val openPending = PendingIntent.getActivity(this, 1, openIntent, PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE)
        return NotificationCompat.Builder(this, CHANNEL_ID)
            .setSmallIcon(android.R.drawable.ic_media_play)
            .setContentTitle("Chess Arena")
            .setContentText(message)
            .setContentIntent(openPending)
            .setOngoing(true)
            .setOnlyAlertOnce(true)
            .build()
    }

    companion object {
        private const val CHANNEL_ID = "chess_arena_training"
        private const val NOTIFICATION_ID = 101
        private const val ACTION_TRAIN = "com.chessarena.action.TRAIN"
        private const val ACTION_EVOLVE = "com.chessarena.action.EVOLVE"
        private const val ACTION_STOP = "com.chessarena.action.STOP"
        private const val ACTION_PAUSE = "com.chessarena.action.PAUSE"
        private const val ACTION_RESUME = "com.chessarena.action.RESUME"
        private const val EXTRA_GAMES = "games"
        private const val EXTRA_SIMULATIONS = "simulations"
        private const val EXTRA_CANDIDATES = "candidates"
        private const val EXTRA_GAMES_PER_CANDIDATE = "games_per_candidate"
        private const val EXTRA_LEARNING_RATE = "learning_rate"

        fun startTraining(context: Context, games: Int, simulations: Int, learningRate: Float) {
            val intent = Intent(context, TrainingService::class.java).apply {
                action = ACTION_TRAIN
                putExtra(EXTRA_GAMES, games)
                putExtra(EXTRA_SIMULATIONS, simulations)
                putExtra(EXTRA_LEARNING_RATE, learningRate)
            }
            ContextCompat.startForegroundService(context, intent)
        }

        fun startEvolution(context: Context, candidates: Int, gamesPerCandidate: Int, simulations: Int) {
            val intent = Intent(context, TrainingService::class.java).apply {
                action = ACTION_EVOLVE
                putExtra(EXTRA_CANDIDATES, candidates)
                putExtra(EXTRA_GAMES_PER_CANDIDATE, gamesPerCandidate)
                putExtra(EXTRA_SIMULATIONS, simulations)
            }
            ContextCompat.startForegroundService(context, intent)
        }

        fun requestStop(context: Context) {
            context.startService(Intent(context, TrainingService::class.java).setAction(ACTION_STOP))
        }
    }
}
