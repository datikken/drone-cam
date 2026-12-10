package com.dronecam.yolo8.ui

import android.Manifest
import android.content.Context
import android.content.pm.PackageManager
import android.net.Uri
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.view.Gravity
import android.view.ViewGroup
import android.widget.Button
import android.widget.FrameLayout
import android.widget.LinearLayout
import android.widget.TextView
import androidx.activity.result.contract.ActivityResultContracts
import androidx.appcompat.app.AppCompatActivity
import androidx.camera.core.CameraSelector
import androidx.camera.core.ImageAnalysis
import androidx.camera.core.ImageProxy
import androidx.camera.core.Preview
import androidx.camera.lifecycle.ProcessCameraProvider
import androidx.camera.view.PreviewView
import androidx.core.app.ActivityCompat
import androidx.core.content.ContextCompat
import com.dronecam.yolo8.engine.DefaultModelGenerator
import com.dronecam.yolo8.engine.Detection
import com.dronecam.yolo8.engine.YoloInference
import java.io.File
import java.util.concurrent.Executors

class MainActivity : AppCompatActivity() {
    private var inference: YoloInference? = null
    private var overlayView: OverlayView? = null
    private var previewView: PreviewView? = null
    private var cameraProvider: ProcessCameraProvider? = null
    private val handler = Handler(Looper.getMainLooper())
    private val executor = Executors.newSingleThreadExecutor()
    private var confThreshold = 0.35f
    private var lastFps = 0.0f
    private var lastTimeMs = 0L
    private var frameCount = 0
    private var lastDetections = 0

    private val weightsPicker = registerForActivityResult(
        ActivityResultContracts.OpenDocument()
    ) { uri: Uri? ->
        if (uri != null) {
            launchCameraWithWeights(uri)
        }
    }

    private var statusView: TextView? = null
    private var feedView: TextView? = null
    private fun setStatus(msg: String) {
        statusView?.text = msg
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)

        // Ensure default YOLO weights exist if user has not provided custom weights
        val defaultFile = File(filesDir, "default_yolov8n.onnx")
        if (defaultFile.exists()) {
            defaultFile.delete()
        }
        val weightsFile = DefaultModelGenerator.getOrCreateDefaultWeightsFile(defaultFile)
        try {
            inference = YoloInference(weightsFile)
            showCameraScreen()
        } catch (e: Exception) {
            setupInitialSelectionScreen("Default weights failed: ${e.message}")
        }
    }

    private fun setupInitialSelectionScreen(initialMessage: String) {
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
            text = "Load custom YOLOv8n weights (.onnx) or use built-in default model."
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
            text = "Pick Custom Weights (.onnx)"
            setOnClickListener { weightsPicker.launch(arrayOf("application/octet-stream", "*/*")) }
        }
        root.addView(pickBtn)

        setContentView(root)
        setStatus(initialMessage)
    }

    private fun launchCameraWithWeights(uri: Uri) {
        val weightsFile = copyUriToCacheFile(this, uri)
        if (weightsFile == null) {
            setStatus("Failed to read weights file.")
            return
        }
        try {
            inference?.close()
            inference = YoloInference(weightsFile)
        } catch (e: Exception) {
            setStatus("Weights failed to load: ${e.message}")
            return
        }
        showCameraScreen()
    }

    private fun showCameraScreen() {
        if (ContextCompat.checkSelfPermission(this, Manifest.permission.CAMERA) != PackageManager.PERMISSION_GRANTED) {
            ActivityCompat.requestPermissions(this, arrayOf(Manifest.permission.CAMERA), 42)
            return
        }
        buildCameraLayout()
    }

    override fun onRequestPermissionsResult(requestCode: Int, permissions: Array<out String>, grantResults: IntArray) {
        super.onRequestPermissionsResult(requestCode, permissions, grantResults)
        if (requestCode == 42 && grantResults.isNotEmpty() && grantResults[0] == PackageManager.PERMISSION_GRANTED) {
            buildCameraLayout()
        } else if (requestCode == 42) {
            setupInitialSelectionScreen("Camera permission denied.")
        }
    }

    private fun buildCameraLayout() {
        val layout = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(0, 0, 0, 0)
        }

        val topBar = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            setPadding(12, 8, 12, 8)
            setBackgroundColor(0xFF0B0B0B.toInt())
            gravity = Gravity.CENTER_VERTICAL
        }

        val statusLine = TextView(this).apply {
            setTextSize(14f)
            setTextColor(0xFF3DDC5A.toInt())
            layoutParams = LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f)
            text = "Running …"
        }
        this.feedView = statusLine
        topBar.addView(statusLine)

        val changeWeightsBtn = Button(this).apply {
            text = "Weights"
            setOnClickListener { weightsPicker.launch(arrayOf("application/octet-stream", "*/*")) }
        }
        topBar.addView(changeWeightsBtn)

        layout.addView(topBar)

        val container = FrameLayout(this).apply {
            layoutParams = LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, 0, 1f)
        }

        val previewView = PreviewView(this).apply {
            scaleType = PreviewView.ScaleType.FIT_CENTER
            layoutParams = ViewGroup.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT)
        }
        this.previewView = previewView
        container.addView(previewView)

        val overlayView = OverlayView(this).apply {
            layoutParams = ViewGroup.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT)
        }
        this.overlayView = overlayView
        container.addView(overlayView)

        layout.addView(container)
        setContentView(layout)
        bindCamera()
    }

    private fun bindCamera() {
        val cameraProviderFuture = ProcessCameraProvider.getInstance(this)
        cameraProviderFuture.addListener({
            try {
                val provider = cameraProviderFuture.get()
                this.cameraProvider = provider

                val preview = Preview.Builder().build().also {
                    it.surfaceProvider = previewView?.surfaceProvider
                }

                val imageAnalysis = ImageAnalysis.Builder()
                    .setBackpressureStrategy(ImageAnalysis.STRATEGY_KEEP_ONLY_LATEST)
                    .build()

                imageAnalysis.setAnalyzer(executor) { imageProxy ->
                    handleFrame(imageProxy)
                }

                val cameraSelector = CameraSelector.DEFAULT_BACK_CAMERA
                provider.unbindAll()
                provider.bindToLifecycle(this, cameraSelector, preview, imageAnalysis)
            } catch (e: Exception) {
                setStatus("Camera failed: ${e.message}")
            }
        }, ContextCompat.getMainExecutor(this))
    }

    private fun handleFrame(imageProxy: ImageProxy) {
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
        val scale = minOf(640f / frameW, 640f / frameH)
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
                val yByte = (bufY.get(yIdx).toInt() and 0xFF).toFloat()
                val uIdx = uRowStart + (sx / 2)
                val vIdx = vRowStart + (sx / 2)
                val uByte = if (uIdx < bufU.capacity()) (bufU.get(uIdx).toInt() and 0xFF).toFloat() else 128f
                val vByte = if (vIdx < bufV.capacity()) (bufV.get(vIdx).toInt() and 0xFF).toFloat() else 128f
                val r = (yByte + 1.4f * (vByte - 128f)).coerceIn(0f, 255f) / 255f
                val g = (yByte - 0.343f * (uByte - 128f) - 0.714f * (vByte - 128f)).coerceIn(0f, 255f) / 255f
                val b = (yByte + 2.0f * (uByte - 128f)).coerceIn(0f, 255f) / 255f
                val dst = (offY + y) * 640 + (offX + x)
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
}

private fun copyUriToCacheFile(context: Context, uri: Uri): File? {
    try {
        val input = context.contentResolver.openInputStream(uri) ?: return null
        val outFile = File(context.cacheDir, "weights.onnx")
        if (outFile.exists()) {
            outFile.delete()
        }
        outFile.createNewFile()
        input.use { inStream ->
            outFile.outputStream().use { outStream ->
                inStream.copyTo(outStream)
            }
        }
        return outFile
    } catch (e: Exception) {
        return null
    }
}
