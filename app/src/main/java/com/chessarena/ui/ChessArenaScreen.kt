package com.chessarena.ui

import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.aspectRatio
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Button
import androidx.compose.material3.Card
import androidx.compose.material3.CardDefaults
import androidx.compose.material3.FilterChip
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.NavigationBar
import androidx.compose.material3.NavigationBarItem
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Slider
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.chessarena.data.GameRecordEntity
import com.chessarena.data.TrainingSessionEntity
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale

@Composable
fun ChessArenaRoot(vm: MainViewModel) {
    val tab by vm.tab.collectAsState()
    Scaffold(
        containerColor = Color(0xFF10151C),
        bottomBar = {
            NavigationBar(containerColor = Color(0xFF151D27)) {
                AppTab.entries.forEach { item ->
                    NavigationBarItem(
                        selected = tab == item,
                        onClick = { vm.selectTab(item) },
                        icon = { Text(item.glyph(), fontSize = 18.sp) },
                        label = { Text(item.label, fontSize = 10.sp) }
                    )
                }
            }
        }
    ) { padding ->
        when (tab) {
            AppTab.PLAY -> PlayScreen(vm, padding)
            AppTab.TRAIN -> TrainingScreen(vm, padding)
            AppTab.EVOLVE -> EvolutionScreen(vm, padding)
            AppTab.HISTORY -> HistoryScreen(vm, padding)
            AppTab.SETTINGS -> SettingsScreen(vm, padding)
        }
    }
}

private fun AppTab.glyph() = when (this) {
    AppTab.PLAY -> "♟"
    AppTab.TRAIN -> "⌁"
    AppTab.EVOLVE -> "♜"
    AppTab.HISTORY -> "◷"
    AppTab.SETTINGS -> "⚙"
}

@Composable
private fun PageColumn(padding: PaddingValues, content: @Composable () -> Unit) {
    Column(
        modifier = Modifier.fillMaxSize().padding(padding).verticalScroll(rememberScrollState()).padding(horizontal = 16.dp, vertical = 12.dp),
        verticalArrangement = Arrangement.spacedBy(12.dp)
    ) { content() }
}

@Composable
private fun Header(title: String, subtitle: String) {
    Column(verticalArrangement = Arrangement.spacedBy(3.dp)) {
        Text(title, fontSize = 24.sp, fontWeight = FontWeight.Bold, color = Color(0xFFF2F4F7))
        Text(subtitle, fontSize = 12.sp, color = Color(0xFF9BA8B8))
    }
}

@Composable
private fun InfoCard(title: String, body: String) {
    Card(colors = CardDefaults.cardColors(containerColor = Color(0xFF1A222C)), shape = RoundedCornerShape(18.dp)) {
        Column(Modifier.fillMaxWidth().padding(14.dp), verticalArrangement = Arrangement.spacedBy(5.dp)) {
            Text(title, fontWeight = FontWeight.SemiBold, color = Color(0xFFD3A85C))
            Text(body, fontSize = 12.sp, color = Color(0xFFB8C2CE), lineHeight = 17.sp)
        }
    }
}

@Composable
private fun PlayScreen(vm: MainViewModel, padding: PaddingValues) {
    val game by vm.game.collectAsState()
    val skin by vm.skin.collectAsState()
    PageColumn(padding) {
        Header("Chess Arena", "بازی شطرنج و موتور اختصاصی در حال رشد")
        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            FilterChip(selected = game.mode == GameMode.ENGINE, onClick = { vm.setMode(GameMode.ENGINE) }, label = { Text("در برابر موتور") })
            FilterChip(selected = game.mode == GameMode.LOCAL, onClick = { vm.setMode(GameMode.LOCAL) }, label = { Text("دو نفره محلی") })
        }
        Card(colors = CardDefaults.cardColors(containerColor = Color(0xFF1A222C)), shape = RoundedCornerShape(16.dp)) {
            Row(Modifier.fillMaxWidth().padding(12.dp), verticalAlignment = Alignment.CenterVertically) {
                Column(Modifier.weight(1f)) {
                    Text(game.status, fontWeight = FontWeight.SemiBold, color = Color(0xFFE9EDF2))
                    Text(if (game.mode == GameMode.ENGINE) "قدرت تطبیقی · ${game.adaptiveSimulations} شبیه‌سازی" else "نوبت‌ها به‌صورت محلی جابه‌جا می‌شوند", color = Color(0xFF9BA8B8), fontSize = 11.sp)
                }
                if (game.thinking) Text("محاسبه…", color = Color(0xFFD3A85C), fontSize = 12.sp)
            }
        }
        ChessBoard(
            fen = game.fen,
            selectedSquare = game.selectedSquare,
            legalMoves = game.legalMoves,
            skin = skin,
            onSquare = vm::tapSquare
        )
        if (game.promotionChoices.isNotEmpty()) {
            Card(colors = CardDefaults.cardColors(containerColor = Color(0xFF1A222C))) {
                Column(Modifier.padding(10.dp)) {
                    Text("مهره ارتقا را انتخاب کن", color = Color.White)
                    Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                        game.promotionChoices.forEach { uci ->
                            val name = when (uci.last()) { 'q' -> "وزیر"; 'r' -> "رخ"; 'b' -> "فیل"; else -> "اسب" }
                            OutlinedButton(onClick = { vm.choosePromotion(uci) }) { Text(name) }
                        }
                        TextButton(onClick = vm::cancelPromotion) { Text("لغو") }
                    }
                }
            }
        }
        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            Button(onClick = { vm.newGame(game.mode) }, modifier = Modifier.weight(1f)) { Text("بازی جدید") }
            OutlinedButton(onClick = vm::analyzePosition, enabled = !game.thinking && !game.gameFinished, modifier = Modifier.weight(1f)) { Text("تحلیل موقعیت") }
        }
        if (game.claimableDraw != null && !game.gameFinished) {
            OutlinedButton(onClick = vm::claimDraw, modifier = Modifier.fillMaxWidth()) { Text("اعلام تساوی · ${game.claimableDraw}") }
        }
        if (game.analysis.isNotBlank()) Text(game.analysis, color = Color(0xFFD3A85C), fontSize = 12.sp)
        if (game.moveHistory.isNotEmpty()) {
            Text("حرکت‌های اخیر", fontWeight = FontWeight.SemiBold, color = Color(0xFFCED7E2))
            Text(game.moveHistory.takeLast(12).joinToString("  ·  "), fontSize = 11.sp, color = Color(0xFF9BA8B8))
        }
        Text("موتور فعلی از وزن‌های تصادفی آغاز شده است؛ قدرت بازی آن هنوز حاصل آموزش‌های آینده نیست.", fontSize = 11.sp, color = Color(0xFF8995A4), lineHeight = 15.sp)
    }
}

@Composable
private fun ChessBoard(
    fen: String,
    selectedSquare: String?,
    legalMoves: List<String>,
    skin: BoardSkin,
    onSquare: (String) -> Unit
) {
    val board = remember(fen) { decodeBoard(fen) }
    val (light, dark) = when (skin) {
        BoardSkin.CLASSIC -> Color(0xFFF0D9B5) to Color(0xFFB58863)
        BoardSkin.WALNUT -> Color(0xFFE3C79F) to Color(0xFF896346)
        BoardSkin.MIDNIGHT -> Color(0xFFD5DCE5) to Color(0xFF526274)
    }
    val targets = remember(selectedSquare, legalMoves) {
        if (selectedSquare == null) emptySet() else legalMoves.filter { it.startsWith(selectedSquare) }.map { it.substring(2, 4) }.toSet()
    }
    Column(Modifier.fillMaxWidth().widthIn(max = 520.dp).aspectRatio(1f).background(Color(0xFF303A46), RoundedCornerShape(10.dp)).padding(4.dp)) {
        repeat(8) { row ->
            Row(Modifier.weight(1f)) {
                repeat(8) { file ->
                    val square = "${'a' + file}${8 - row}"
                    val piece = board.getOrNull(row * 8 + file) ?: '.'
                    val isSelected = selectedSquare == square
                    val isTarget = square in targets
                    Box(
                        Modifier.weight(1f).aspectRatio(1f)
                            .background(if ((row + file) % 2 == 0) light else dark)
                            .clickable { onSquare(square) },
                        contentAlignment = Alignment.Center
                    ) {
                        if (isSelected) Box(Modifier.fillMaxSize().background(Color(0x66FFD54F)))
                        if (isTarget) Box(Modifier.size(if (piece == '.') 11.dp else 34.dp).background(Color(0x884A8C63), CircleShape))
                        if (piece != '.') Text(pieceGlyph(piece), fontSize = 31.sp, color = if (piece.isUpperCase()) Color(0xFFFFFEF8) else Color(0xFF15191F), lineHeight = 31.sp)
                        if (file == 0) Text("${8 - row}", Modifier.align(Alignment.TopStart).padding(start = 3.dp, top = 1.dp), fontSize = 8.sp, color = Color(0xAA202020))
                        if (row == 7) Text("${'a' + file}", Modifier.align(Alignment.BottomEnd).padding(end = 3.dp, bottom = 1.dp), fontSize = 8.sp, color = Color(0xAA202020))
                    }
                }
            }
        }
    }
}

private fun decodeBoard(fen: String): List<Char> {
    val rows = fen.substringBefore(' ').split('/')
    return buildList(64) {
        rows.take(8).forEach { row ->
            row.forEach { c ->
                if (c in '1'..'8') repeat(c - '0') { add('.') } else add(c)
            }
        }
    }.take(64).let { if (it.size == 64) it else List(64) { '.' } }
}

private fun pieceGlyph(piece: Char): String = when (piece) {
    'K' -> "♔"; 'Q' -> "♕"; 'R' -> "♖"; 'B' -> "♗"; 'N' -> "♘"; 'P' -> "♙"
    'k' -> "♚"; 'q' -> "♛"; 'r' -> "♜"; 'b' -> "♝"; 'n' -> "♞"; 'p' -> "♟︎"
    else -> ""
}

@Composable
private fun TrainingScreen(vm: MainViewModel, padding: PaddingValues) {
    val training by vm.training.collectAsState()
    var games by remember { mutableFloatStateOf(8f) }
    var simulations by remember { mutableFloatStateOf(12f) }
    var learningRate by remember { mutableFloatStateOf(0.0007f) }
    val p = training.progress
    PageColumn(padding) {
        Header("Training Center", "یادگیری تقویتی، خودبازی و حافظه تجربه")
        InfoCard("شروع از صفر", "مدل از وزن‌های تصادفی شروع می‌کند. در خودبازی تجربه تولید می‌کند و از نتیجه نهایی بازی‌ها برای به‌روزرسانی Policy و Value استفاده می‌کند.")
        Text("تعداد بازی‌ها: ${games.toInt()}", color = Color.White)
        Slider(value = games, onValueChange = { games = it }, valueRange = 1f..64f, enabled = !p.running)
        Text("شبیه‌سازی برای هر حرکت: ${simulations.toInt()}", color = Color.White)
        Slider(value = simulations, onValueChange = { simulations = it }, valueRange = 4f..48f, enabled = !p.running)
        Text("نرخ یادگیری: ${"%.5f".format(Locale.US, learningRate)}", color = Color.White)
        Slider(value = learningRate, onValueChange = { learningRate = it }, valueRange = 0.0001f..0.002f, enabled = !p.running)
        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            Button(onClick = { vm.startTraining(games.toInt(), simulations.toInt(), learningRate) }, enabled = !p.running && !training.isStarting, modifier = Modifier.weight(1f)) { Text("شروع آموزش") }
            OutlinedButton(onClick = vm::pauseTraining, enabled = p.running, modifier = Modifier.weight(1f)) { Text(if (p.paused) "ادامه" else "مکث") }
        }
        OutlinedButton(onClick = vm::stopTraining, enabled = p.running, modifier = Modifier.fillMaxWidth()) { Text("توقف امن و ذخیره") }
        HorizontalDivider(color = Color(0xFF303A46))
        Text(if (p.running) p.message else if (p.message == "Ready") "آماده آموزش" else p.message, color = Color(0xFFD3A85C), fontWeight = FontWeight.SemiBold)
        val fraction = if (p.targetGames > 0) (p.completedGames.toFloat() / p.targetGames).coerceIn(0f, 1f) else 0f
        LinearProgressIndicator(progress = { fraction }, modifier = Modifier.fillMaxWidth())
        MetricsGrid(
            listOf(
                "بازی" to "${p.completedGames}/${p.targetGames}",
                "موقعیت" to p.positions.toString(),
                "گام‌های آموزش" to p.trainingSteps.toString(),
                "برد / مساوی / باخت" to "${p.wins} / ${p.draws} / ${p.losses}"
            )
        )
        Text("Checkpoint پس از هر بازی ذخیره می‌شود. در صورت بسته‌شدن فرایند، آخرین مدل سالم باقی می‌ماند؛ جلسه نیمه‌تمام خودکار ادامه پیدا نمی‌کند.", fontSize = 11.sp, color = Color(0xFF9BA8B8), lineHeight = 16.sp)
    }
}

@Composable
private fun EvolutionScreen(vm: MainViewModel, padding: PaddingValues) {
    val training by vm.training.collectAsState()
    var candidates by remember { mutableFloatStateOf(2f) }
    var gamesEach by remember { mutableFloatStateOf(8f) }
    var simulations by remember { mutableFloatStateOf(12f) }
    val p = training.progress
    PageColumn(padding) {
        Header("Evolution Lab", "رقابت نسخه‌ها و انتخاب قهرمان")
        InfoCard("چرخه تکامل", "نسخه‌های جهش‌یافته از مدل قهرمان ساخته می‌شوند، با آن در رنگ‌های متناوب مسابقه می‌دهند و فقط در صورت عبور از آستانه امتیاز، جایگزین می‌شوند. نسخه قبلی پیش از ارتقا نگهداری می‌شود.")
        Text("تعداد نامزدها: ${candidates.toInt()}", color = Color.White)
        Slider(value = candidates, onValueChange = { candidates = it }, valueRange = 1f..4f, steps = 2, enabled = !p.running)
        Text("بازی برای هر نامزد: ${gamesEach.toInt()} (حداقل ۸)", color = Color.White)
        Slider(value = gamesEach, onValueChange = { gamesEach = it }, valueRange = 8f..24f, steps = 7, enabled = !p.running)
        Text("شبیه‌سازی هر حرکت: ${simulations.toInt()}", color = Color.White)
        Slider(value = simulations, onValueChange = { simulations = it }, valueRange = 4f..32f, enabled = !p.running)
        Button(
            onClick = { vm.startEvolution(candidates.toInt(), gamesEach.toInt(), simulations.toInt()) },
            enabled = !p.running && !training.isStarting,
            modifier = Modifier.fillMaxWidth()
        ) { Text("شروع مسابقه تکامل") }
        if (p.running && p.evolution) {
            Text(p.message, color = Color(0xFFD3A85C))
            Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                OutlinedButton(onClick = vm::pauseTraining, modifier = Modifier.weight(1f)) { Text(if (p.paused) "ادامه" else "مکث") }
                OutlinedButton(onClick = vm::stopTraining, modifier = Modifier.weight(1f)) { Text("توقف امن") }
            }
        }
        if (training.evolutionReport.isNotBlank()) Text(training.evolutionReport, color = Color(0xFFB8C2CE), fontSize = 12.sp)
        InfoCard("قانون ارتقا", "امتیاز نامزد باید دست‌کم ۶۲٫۵٪ باشد و حداقل ۸ بازی انجام شود. این مسابقه یک غربال اولیه است؛ برای ادعای Elo معتبر، تعداد بازی‌های بسیار بیشتری لازم است.")
    }
}

@Composable
private fun HistoryScreen(vm: MainViewModel, padding: PaddingValues) {
    val history by vm.history.collectAsState()
    PageColumn(padding) {
        Header("سوابق", "بازی‌ها و جلسات آزمایشگاه")
        Column(verticalArrangement = Arrangement.spacedBy(10.dp)) {
            Text("بازی‌ها", color = Color(0xFFD3A85C), fontWeight = FontWeight.SemiBold)
            if (history.games.isEmpty()) InfoCard("هنوز بازی‌ای ثبت نشده", "پس از پایان یک بازی، نتیجه و فهرست حرکت‌ها در این قسمت ذخیره می‌شوند.")
            history.games.forEach { game -> GameHistoryCard(game) }
            Spacer(Modifier.height(6.dp))
            Text("جلسات آموزش", color = Color(0xFFD3A85C), fontWeight = FontWeight.SemiBold)
            if (history.sessions.isEmpty()) InfoCard("هنوز جلسه آموزشی ثبت نشده", "پس از اجرای خودبازی یا تکامل، خلاصه جلسه اینجا قرار می‌گیرد.")
            history.sessions.forEach { session -> TrainingHistoryCard(session) }
        }
    }
}

@Composable
private fun GameHistoryCard(game: GameRecordEntity) {
    Card(colors = CardDefaults.cardColors(containerColor = Color(0xFF1A222C))) {
        Column(Modifier.fillMaxWidth().padding(12.dp), verticalArrangement = Arrangement.spacedBy(4.dp)) {
            Text("${game.mode} · ${game.result}", color = Color.White, fontWeight = FontWeight.SemiBold)
            Text(formatDate(game.createdAt), color = Color(0xFF91A0B1), fontSize = 10.sp)
            Text("${game.movesUci.split(' ').filter(String::isNotBlank).size} حرکت", color = Color(0xFFB8C2CE), fontSize = 11.sp)
            Text(game.movesUci.take(180), color = Color(0xFF8995A4), fontSize = 10.sp)
        }
    }
}

@Composable
private fun TrainingHistoryCard(session: TrainingSessionEntity) {
    Card(colors = CardDefaults.cardColors(containerColor = Color(0xFF1A222C))) {
        Column(Modifier.fillMaxWidth().padding(12.dp), verticalArrangement = Arrangement.spacedBy(4.dp)) {
            Text(session.mode, color = Color.White, fontWeight = FontWeight.SemiBold)
            Text(formatDate(session.startedAt), color = Color(0xFF91A0B1), fontSize = 10.sp)
            Text("بازی: ${session.games} · موقعیت: ${session.positions} · گام آموزش: ${session.trainingSteps}", color = Color(0xFFB8C2CE), fontSize = 11.sp)
            Text("برد ${session.wins} · مساوی ${session.draws} · باخت ${session.losses}", color = Color(0xFFB8C2CE), fontSize = 11.sp)
        }
    }
}

@Composable
private fun SettingsScreen(vm: MainViewModel, padding: PaddingValues) {
    val skin by vm.skin.collectAsState()
    PageColumn(padding) {
        Header("تنظیمات", "ظاهر، منابع دستگاه و اطلاعات موتور")
        Text("پوسته صفحه شطرنج", color = Color.White, fontWeight = FontWeight.SemiBold)
        BoardSkin.entries.forEach { item ->
            FilterChip(selected = skin == item, onClick = { vm.setSkin(item) }, label = { Text(item.title) })
        }
        InfoCard("حالت اجرای موتور", "همه پردازش‌ها روی دستگاه انجام می‌شوند. برای گوشی، تعداد شبیه‌سازی کم و جلسه‌های کوتاه را شروع کن؛ سپس با توجه به دما، مصرف باتری و سرعت دستگاه مقدارها را افزایش بده.")
        InfoCard("داده‌ها", "مدل قهرمان، حافظه تجربه و Checkpointها در فضای خصوصی برنامه ذخیره می‌شوند. سوابق بازی و جلسه‌ها در پایگاه داده Room قرار دارند.")
        InfoCard("نسخه", "Chess Arena 0.1.0-alpha · موتور مستقل C++ · Kotlin + Jetpack Compose · بدون اتصال اینترنت و بدون API")
    }
}

@Composable
private fun MetricsGrid(items: List<Pair<String, String>>) {
    Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
        items.chunked(2).forEach { row ->
            Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                row.forEach { (label, value) ->
                    Card(Modifier.weight(1f), colors = CardDefaults.cardColors(containerColor = Color(0xFF1A222C))) {
                        Column(Modifier.fillMaxWidth().padding(10.dp)) {
                            Text(label, fontSize = 10.sp, color = Color(0xFF9BA8B8))
                            Text(value, fontSize = 16.sp, fontWeight = FontWeight.Bold, color = Color.White)
                        }
                    }
                }
                if (row.size == 1) Spacer(Modifier.weight(1f))
            }
        }
    }
}

private fun formatDate(time: Long): String = SimpleDateFormat("yyyy/MM/dd  HH:mm", Locale.getDefault()).format(Date(time))
