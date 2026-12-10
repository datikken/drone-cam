package com.dronecam.yolo8.ui

import android.Manifest
import android.app.Activity
import android.content.Intent
import android.content.pm.PackageManager
import android.os.Handler
import android.os.Looper
import android.view.Gravity
import android.view.View
import android.view.ViewGroup
import android.widget.Button
import android.widget.LinearLayout
import android.widget.TextView
import androidx.activity.result.ActivityResultContract
import androidx.activity.result.contract.ActivityResultContracts
import androidx.core.app.ActivityCompat
import androidx.core.content.ContextCompat
import androidx.camera.core.CameraX
import androidx.camera.core.Image
import androidx.camera.core.ImageAnalysis
import androidx.camera.core.Preview
import androidx.camera.view.PreviewView
import com.dronecam.yolo8.engine.Detection
import com.dronecam.yolo8.engine.YoloInference
import java.io.File
import java.util.concurrent.Executors

class MainActivity : Activity() {
    private var inference: YoloInference? = null
    private var overlayView: OverlayView? = null
    private var previewView: PreviewView? = null
    private var camera: CameraX? = null
    private val handler = Handler(Looper.getMainLooper())
    private val executor = Executors.newSingleThreadExecutor()
    private var confThreshold = 0.35f
    private var lastFps = 0.0f
    private var lastTimeMs = 0L
    private var frameCount = 0
    private var lastDetections = 0

    private val weightsPicker = registerForActivityResult(
        ActivityResultContracts.OpenDocument()
    ) { uri ->
        if (uri != null) {
            launchCameraWithWeights(uri)
        } else {
            setStatus("No weights picked.")
        }
    }

    private var statusView: TextView? = null
    private var feedView: TextView? = null
    private fun setStatus(msg: String) {
        statusView?.text = msg
    }

    override fun onCreate(savedInstanceState: android.os.Bundle?) {
        super.onCreate(savedInstanceState)
        setStatus("Pick a YOLOv8n weights file (.onnx) on your device.")

        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(16, 16, 16, 16)
            gravity = Gravity.CENTER
        }

        val title = TextView(this).apply {
            text = "DroneCam YOLO8n"
            setTextSize(24f)
            setTextColor(0xFFFFFFFF.toInt())
        }
        root.addView(title)

        val hint = TextView(this).apply {
            text = "Load YOLOv8n weights (.onnx) and highlight detected drones in boxes."
            setTextSize(13f)
            setTextColor(0xFF888888.toInt())
        }
        root.addView(hint)

        val status = TextView(this).apply {
            setTextSize(15f)
            setTextColor(0xFF3DDC5A.toInt())
        }
        this.statusView = status
        root.addView(status)

        val pickBtn = Button(this).apply {
            text = "Pick weights (.onnx)"
            setOnClickListener { weightsPicker.launch("application/octet-stream") }
        }
        root.addView(pickBtn)

        setContentView(root)
    }

    private fun launchCameraWithWeights(uri: android.net.Uri) {
        val weightsFile = copyUriToCacheFile(this, uri)
        if (weightsFile == null) {
            setStatus("Failed to read weights file.")
            return
        }
        try {
            inference = YoloInference(weightsFile)
        } catch (e: Exception) {
            setStatus("Weights failed to load: ${e.message}")
            return
        }
        setStatus("Weights loaded: ${weightsFile.name} (${inference!!.numClasses} classes)")
        showCameraScreen()
    }

    private fun showCameraScreen() {
        if (ContextCompat.checkSelfPermission(this, Manifest.permission.CAMERA) != PackageManager.PERMISSION_GRANTED) {
            ActivityCompat.requestPermissions(this, arrayOf(Manifest.permission.CAMERA), 42)
            return
        }
        buildCameraLayout()
    }

    private fun buildCameraLayout() {
        val layout = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(0, 0, 0, 0)
        }

        val statusLine = TextView(this).apply {
            setTextSize(14f)
            setTextColor(0xFF3DDC5A.toInt())
            setPadding(12, 8, 12, 4)
            setBackgroundColor(0xFF0B0B0B.toInt())
            text = "Running …"
        }
        this.feedView = statusLine
        layout.addView(statusLine)

        val container = android.widget.FrameLayout(this).apply {
            setLayoutParams(LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, 1f))
        }

        val previewView = PreviewView(this).apply {
            scale = PreviewView.Scale.FIT_CENTER
            setLayoutParams(ViewGroup.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT))
        }
        this.previewView = previewView
        container.addView(previewView)

        val overlayView = OverlayView(this).apply {
            setLayoutParams(ViewGroup.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT))
        }
        this.overlayView = overlayView
        container.addView(overlayView)

        layout.addView(container)
        setContentView(layout)
        bindCamera()
    }

    private fun bindCamera() {
        try {
            camera = CameraX.getInstance(this)
            val preview = Preview.Builder().build()
            camera?.bindTo(this, preview, previewView)
            val analysis = ImageAnalysis.Builder()
                .setBackpressureStrategy(ImageAnalysis.BACKPRESSURE_STREAM_REALTIME)
                .build()
            camera?.bindTo(this, analysis)
            analysis.setAnalyzer(
                executor,
                object : androidx.camera.core.Analyzer {
                    override fun analyze(imageProxy: Image) {
                        handleFrame(imageProxy)
                    }
                }
            )
        } catch (e: Exception) {
            setStatus("Camera failed: ${e.message}")
        }
    }

    private fun handleFrame(imageProxy: Image) {
        val frameW = imageProxy.width
        val frameH = imageProxy.height
        val planeY = imageProxy.planes[0]
        val planeU = imageProxy.planes[1]
        val planeV = imageProxy.planes[2]
        val bufY = planeY.buffer
        val bufU = planeU.buffer
        val bufV = planeV.buffer
        val rowStride = planeY.rowStride
        val pixelStrideY = planeY.pixelStride
        val rowStrideU = planeU.rowStride
        val rowStrideV = planeV.rowStride

        // Letterbox into 640x640
        val scale = minOf(640 / frameW.toFloat(), 640 / frameH.toFloat())
        val newW = (frameW * scale).toInt().coerceAtLeast(1)
        val newH = (frameH * scale).toInt().coerceAtLeast(1)
        val offX = (640 - newW) / 2
        val offY = (640 - newH) / 2

        val pixels = FloatArray(3 * 640 * 640) { 0f }
        for (y in 0 until newH) {
            val sy = (y / scale).toInt().coerceIn(0, frameH - 1)
            val rowStart = sy * rowStride
            val syU = sy / 2
            val uRowStart = syU * rowStrideU
            val vRowStart = syU * rowStrideV
            for (x in 0 until newW) {
                val sx = (x / scale).toInt().coerceIn(0, frameW - 1)
                val yIdx = rowStart + sx * pixelStrideY
                if (yIdx >= bufY.capacity()) continue
                val yByte = bufY.get(yIdx).toFloat()
                val uIdx = uRowStart + (sx / 2)
                val vIdx = vRowStart + (sx / 2)
                val uByte = if (uIdx < bufU.capacity()) bufU.get(uIdx).toFloat() else 128f
                val vByte = if (vIdx < bufV.capacity()) bufV.get(vIdx).toFloat() else 128f
                val r = (yByte + 1.4f * (vByte - 128f)).coerceIn(0f, 255f) / 255f
                val g = (yByte - 0.343f * (uByte - 128f) - 0.714f * (vByte - 128f)).coerceIn(0f, 255f) / 255f
                val b = (yByte + 2.0f * (uByte - 128f)).coerceIn(0f, 255f) / 255f
                val dst = offY * 640 + offX + y * 640 + x
                pixels[0 * 640 * 640 + dst] = r
                pixels[1 * 640 * 640 + dst] = g
                pixels[2 * 640 * 640 + dst] = b
            }
        }

        val infer = inference
        if (infer == null) { imageProxy.close(); return }
        val boxesInput = infer.run(pixels, confThreshold)

        // Convert INPUT coords back to frame coords
        val frameBoxes = boxesInput.map { det ->
            Detection(
                floatArrayOf(
                    ((det.box[0] - offX) / scale).coerceIn(0f, frameW.toFloat()),
                    ((det.box[1] - offY) / scale).coerceIn(0f, frameH.toFloat()),
                    ((det.box[2] - offX) / scale).coerceIn(0f, frameW.toFloat()),
                    ((det.box[3] - offY) / scale).coerceIn(0f, frameH.toFloat())
                ),
                det.confidence,
                det.classId
            )
        }

        frameCount++
        lastDetections = frameBoxes.size
        val now = System.currentTimeMillis()
        if (lastTimeMs > 0) lastFps = 1000.0f / (now - lastTimeMs)
        lastTimeMs = now

        handler.post {
            overlayView?.setFrameSize(frameW, frameH)
            overlayView?.setDetections(frameBoxes)
            feedView?.text = "%.1f FPS  %d boxes".format(lastFps, lastDetections)
        }
        imageProxy.close()
    }

    override fun onDestroy() {
        executor.shutdown()
        inference?.close()
        inference = null
        super.onDestroy()
    }

    override fun onActivityResult(requestCode: Int, result: Int, data: Intent?) {
        if (requestCode == 42 && result == RESULT_OK) {
            buildCameraLayout()
            return
        }
        super.onActivityResult(requestCode, result, data)
    }
}

private fun copyUriToCacheFile(context: Activity, uri: android.net.Uri): File? {
    try {
        val input = context.contentResolver.openInputStream(uri) ?: return null
        val outFile = File(context.cacheDir, "weights.onnx")
        outFile.createNewFile()
        input.use { in -> outFile.outputStream().use { out -> in.copyTo(out) } }
        return outFile
    } catch (e: Exception) {
        return null
    }
}
