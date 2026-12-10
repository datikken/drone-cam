package com.dronecam.yolo8.ui

import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.darkColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.ui.graphics.Color

private val DroneCamColorScheme = darkColorScheme(
    primary = Color(0xFF3DDC5A),
    onPrimary = Color(0xFF002E11),
    primaryContainer = Color(0xFF0B3D1D),
    onPrimaryContainer = Color(0xFFB7F2C3),
    secondary = Color(0xFFB7CCB8),
    onSecondary = Color(0xFF223525),
    background = Color(0xFF0B0B0B),
    onBackground = Color(0xFFE2E3DD),
    surface = Color(0xFF141414),
    onSurface = Color(0xFFE2E3DD),
    surfaceVariant = Color(0xFF252725),
    onSurfaceVariant = Color(0xFFC6C9C4),
    error = Color(0xFFFFB4AB),
    onError = Color(0xFF690005),
)

@Composable
fun DroneCamTheme(content: @Composable () -> Unit) {
    MaterialTheme(
        colorScheme = DroneCamColorScheme,
        content = content,
    )
}
