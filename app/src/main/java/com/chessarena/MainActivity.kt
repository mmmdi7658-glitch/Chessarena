package com.chessarena

import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.darkColorScheme
import androidx.compose.ui.graphics.Color
import androidx.lifecycle.viewmodel.compose.viewModel
import com.chessarena.ui.ChessArenaRoot
import com.chessarena.ui.MainViewModel

class MainActivity : ComponentActivity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        setContent {
            MaterialTheme(
                colorScheme = darkColorScheme(
                    primary = Color(0xFFD3A85C),
                    secondary = Color(0xFF89B9A6),
                    background = Color(0xFF10151C),
                    surface = Color(0xFF1A222C),
                    onBackground = Color(0xFFE9EDF2),
                    onSurface = Color(0xFFE9EDF2)
                )
            ) {
                val vm: MainViewModel = viewModel()
                ChessArenaRoot(vm)
            }
        }
    }
}
