package com.chessarena

import android.app.Application
import com.chessarena.data.ChessDatabase
import com.chessarena.engine.EngineRepository

class ChessArenaApp : Application() {
    lateinit var engine: EngineRepository
        private set
    val database by lazy { ChessDatabase.get(this) }

    override fun onCreate() {
        super.onCreate()
        engine = EngineRepository(this)
    }
}
