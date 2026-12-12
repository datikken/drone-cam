package com.dronecam.yolo8.ui

import android.graphics.Bitmap
import androidx.camera.view.PreviewView
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.Image
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.TopAppBar
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.drawText
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.rememberTextMeasurer
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.unit.IntSize
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.viewinterop.AndroidView
import com.dronecam.yolo8.engine.Detection

@Composable
fun SelectionScreen(
    message: String,
) {
    Scaffold { innerPadding ->
        Column(
            modifier = Modifier
                .fillMaxSize()
                .padding(innerPadding)
                .padding(24.dp),
            verticalArrangement = Arrangement.Center,
            horizontalAlignment = Alignment.CenterHorizontally,
        ) {
            Text(
                text = "DroneCam YOLO8n",
                style = MaterialTheme.typography.headlineMedium,
                color = MaterialTheme.colorScheme.onBackground,
            )
            Spacer(Modifier.height(12.dp))
            Text(
                text = "Real-time drone detection using the bundled YOLOv8n model.",
                style = MaterialTheme.typography.bodyMedium,
                color = MaterialTheme.colorScheme.onSurfaceVariant,
                textAlign = TextAlign.Center,
            )
            Spacer(Modifier.height(24.dp))
            Text(
                text = message,
                style = MaterialTheme.typography.bodyMedium,
                color = MaterialTheme.colorScheme.primary,
                textAlign = TextAlign.Center,
            )
        }
    }
}

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun CameraScreen(
    feedText: String,
    detections: List<Detection>,
    frameSize: IntSize,
    previewView: PreviewView,
    permissionGranted: Boolean,
    onPickImage: () -> Unit,
    onBindCamera: () -> Unit,
) {
    LaunchedEffect(permissionGranted) {
        if (permissionGranted) {
            onBindCamera()
        }
    }

    Scaffold(
        topBar = {
            TopAppBar(
                title = {
                    Text(
                        text = feedText,
                        style = MaterialTheme.typography.titleMedium,
                        color = MaterialTheme.colorScheme.primary,
                    )
                },
                actions = {
                    TextButton(onClick = onPickImage) {
                        Text("Photo")
                    }
                },
            )
        },
    ) { innerPadding ->
        Box(
            modifier = Modifier
                .fillMaxSize()
                .padding(innerPadding),
        ) {
            AndroidView(
                factory = { previewView },
                modifier = Modifier.fillMaxSize(),
            )
            DetectionOverlay(
                detections = detections,
                frameSize = frameSize,
                modifier = Modifier.fillMaxSize(),
            )
        }
    }
}

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun PhotoResultScreen(
    bitmap: Bitmap?,
    statusText: String,
    processing: Boolean,
    detections: List<Detection>,
    onPickImage: () -> Unit,
    onReturnToCamera: () -> Unit,
) {
    Scaffold(
        topBar = {
            TopAppBar(
                title = {
                    Text(
                        text = statusText,
                        style = MaterialTheme.typography.titleMedium,
                        color = MaterialTheme.colorScheme.primary,
                    )
                },
                navigationIcon = {
                    TextButton(onClick = onReturnToCamera) {
                        Text("Live camera")
                    }
                },
                actions = {
                    TextButton(onClick = onPickImage, enabled = !processing) {
                        Text("Choose image")
                    }
                },
            )
        },
    ) { innerPadding ->
        Box(
            modifier = Modifier
                .fillMaxSize()
                .padding(innerPadding),
        ) {
            if (bitmap == null) {
                Column(
                    modifier = Modifier.align(Alignment.Center),
                    horizontalAlignment = Alignment.CenterHorizontally,
                ) {
                    if (processing) {
                        CircularProgressIndicator()
                        Spacer(Modifier.height(16.dp))
                    }
                    Text(
                        text = statusText,
                        style = MaterialTheme.typography.bodyMedium,
                        color = MaterialTheme.colorScheme.onSurfaceVariant,
                        textAlign = TextAlign.Center,
                    )
                }
            } else {
                Image(
                    bitmap = bitmap.asImageBitmap(),
                    contentDescription = "Selected image with object detections",
                    modifier = Modifier.fillMaxSize(),
                    contentScale = ContentScale.Fit,
                )
                DetectionOverlay(
                    detections = detections,
                    frameSize = IntSize(bitmap.width, bitmap.height),
                    modifier = Modifier.fillMaxSize(),
                )
            }
        }
    }
}

@Composable
private fun DetectionOverlay(
    detections: List<Detection>,
    frameSize: IntSize,
    modifier: Modifier = Modifier,
) {
    val textMeasurer = rememberTextMeasurer()
    val fillColor = Color(0x4600B400)
    val strokeColor = Color(0xFF00FF00)
    val labelColor = Color.White

    Canvas(modifier = modifier) {
        if (detections.isEmpty() || frameSize.width <= 0 || frameSize.height <= 0) {
            return@Canvas
        }

        val scale = minOf(
            size.width / frameSize.width.toFloat(),
            size.height / frameSize.height.toFloat(),
        )
        val offX = (size.width - frameSize.width * scale) / 2f
        val offY = (size.height - frameSize.height * scale) / 2f

        detections.forEach { det ->
            val x0 = det.x1 * scale + offX
            val y0 = det.y1 * scale + offY
            val x1 = det.x2 * scale + offX
            val y1 = det.y2 * scale + offY
            val boxW = x1 - x0
            val boxH = y1 - y0

            drawRect(
                color = fillColor,
                topLeft = Offset(x0, y0),
                size = Size(boxW, boxH),
            )
            drawRect(
                color = strokeColor,
                topLeft = Offset(x0, y0),
                size = Size(boxW, boxH),
                style = Stroke(width = 4f),
            )

            val label = "%.2f c%d".format(det.confidence, det.classId)
            drawText(
                textMeasurer = textMeasurer,
                text = label,
                topLeft = Offset(x0, (y0 - 26f).coerceAtLeast(0f)),
                style = TextStyle(
                    color = labelColor,
                    fontSize = 13.sp,
                    fontWeight = FontWeight.Bold,
                ),
            )
        }
    }
}
