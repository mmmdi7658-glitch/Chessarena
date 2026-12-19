package com.chessarena.data

import android.content.Context
import androidx.room.Dao
import androidx.room.Database
import androidx.room.Entity
import androidx.room.Insert
import androidx.room.PrimaryKey
import androidx.room.Query
import androidx.room.Room
import androidx.room.RoomDatabase
import kotlinx.coroutines.flow.Flow

@Entity(tableName = "game_records")
data class GameRecordEntity(
    @PrimaryKey(autoGenerate = true) val id: Long = 0,
    val createdAt: Long,
    val mode: String,
    val result: String,
    val movesUci: String,
    val finalFen: String
)

@Entity(tableName = "training_sessions")
data class TrainingSessionEntity(
    @PrimaryKey(autoGenerate = true) val id: Long = 0,
    val startedAt: Long,
    val finishedAt: Long,
    val games: Int,
    val simulations: Int,
    val wins: Long,
    val draws: Long,
    val losses: Long,
    val positions: Long,
    val trainingSteps: Long,
    val mode: String,
    val status: String
)

@Entity(tableName = "engine_versions")
data class EngineVersionEntity(
    @PrimaryKey(autoGenerate = true) val id: Long = 0,
    val createdAt: Long,
    val generation: Int,
    val parentGeneration: Int,
    val modelFile: String,
    val note: String
)

@Dao
interface ChessDao {
    @Insert suspend fun insertGame(game: GameRecordEntity): Long
    @Insert suspend fun insertTrainingSession(session: TrainingSessionEntity): Long
    @Insert suspend fun insertEngineVersion(version: EngineVersionEntity): Long

    @Query("SELECT * FROM game_records ORDER BY createdAt DESC LIMIT 100")
    fun observeGames(): Flow<List<GameRecordEntity>>

    @Query("SELECT * FROM training_sessions ORDER BY startedAt DESC LIMIT 100")
    fun observeTrainingSessions(): Flow<List<TrainingSessionEntity>>

    @Query("SELECT * FROM engine_versions ORDER BY createdAt DESC LIMIT 100")
    fun observeEngineVersions(): Flow<List<EngineVersionEntity>>
}

@Database(
    entities = [GameRecordEntity::class, TrainingSessionEntity::class, EngineVersionEntity::class],
    version = 1,
    exportSchema = true
)
abstract class ChessDatabase : RoomDatabase() {
    abstract fun chessDao(): ChessDao

    companion object {
        @Volatile private var instance: ChessDatabase? = null

        fun get(context: Context): ChessDatabase = instance ?: synchronized(this) {
            instance ?: Room.databaseBuilder(
                context.applicationContext,
                ChessDatabase::class.java,
                "chess-arena.db"
            ).build().also { instance = it }
        }
    }
}
