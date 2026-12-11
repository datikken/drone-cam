package com.dronecam.yolo8.ui

import android.Manifest
import android.content.Context
import android.content.pm.PackageManager
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.util.Size
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.activity.result.contract.ActivityResultContracts
import androidx.camera.core.CameraSelector
import androidx.camera.core.ImageAnalysis
import androidx.camera.core.ImageProxy
import androidx.camera.core.Preview
import androidx.camera.core.resolutionselector.ResolutionSelector
import androidx.camera.core.resolutionselector.ResolutionStrategy
import androidx.camera.lifecycle.ProcessCameraProvider
import androidx.camera.view.PreviewView
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.compose.ui.unit.IntSize
import androidx.core.content.ContextCompat
import com.dronecam.yolo8.engine.Detection
import com.dronecam.yolo8.engine.Letterbox
import com.dronecam.yolo8.engine.YoloInference
import java.io.File
import java.util.concurrent.Executors

class MainActivity : ComponentActivity() {
    private var inference: YoloInference? = null
    private var previewView: PreviewView? = null
    private val handler = Handler(Looper.getMainLooper())
    private val executor = Executors.newSingleThreadExecutor()
    private var confThreshold = 0.35f

    // Reused per-frame scratch — avoids allocations in the hot path.
    private var rgbaBytes = ByteArray(0)
    private val inputDetections = ArrayList<Detection>(32)
    private val frameDetections = ArrayList<Detection>(32)

    private var lastFps = 0.0f
    private var lastTimeMs = 0L

    private var cameraPermissionGranted by mutableStateOf(false)
    private var detections by mutableStateOf<List<Detection>>(emptyList())
    private var frameSize by mutableStateOf(IntSize.Zero)
    private var feedText by mutableStateOf("Starting …")
    private var showCamera by mutableStateOf(false)
    private var statusMessage by mutableStateOf("")

    private val permissionLauncher = registerForActivityResult(
        ActivityResultContracts.RequestPermission()
    ) { granted ->
        cameraPermissionGranted = granted
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        enableEdgeToEdge()
        requestCameraPermission()
        loadBundledModel()

        setContent {
            DroneCamTheme {
                if (showCamera && previewView != null) {
                    CameraScreen(
                        feedText = feedText,
                        detections = detections,
                        frameSize = frameSize,
                        previewView = previewView!!,
                        permissionGranted = cameraPermissionGranted,
                        onBindCamera = { bindCamera() },
                    )
                } else {
                    SelectionScreen(message = statusMessage)
                }
            }
        }
    }

    private fun loadBundledModel() {
        try {
            val modelFile = copyAssetToCacheFile(this, "yolov8n.onnx")
            if (modelFile == null) {
                showCamera = false
                statusMessage =
                    "No bundled model found. Add a trained yolov8n.onnx to app/src/main/assets/."
                return
            }
            inference = YoloInference(modelFile)
            ensurePreviewView()
            showCamera = true
            feedText = "Running …"
        } catch (e: Exception) {
            showCamera = false
            statusMessage = "Failed to load bundled model: ${e.message}"
        }
    }

    private fun requestCameraPermission() {
        cameraPermissionGranted =
            ContextCompat.checkSelfPermission(this, Manifest.permission.CAMERA) ==
            PackageManager.PERMISSION_GRANTED
        if (!cameraPermissionGranted) {
            permissionLauncher.launch(Manifest.permission.CAMERA)
        }
    }

    private fun ensurePreviewView() {
        if (previewView == null) {
            previewView = PreviewView(this).apply {
                scaleType = PreviewView.ScaleType.FIT_CENTER
            }
        }
    }

    private fun bindCamera() {
        ensurePreviewView()
        val providerFuture = ProcessCameraProvider.getInstance(this)
        providerFuture.addListener({
            try {
                val provider = providerFuture.get()
                val preview = Preview.Builder().build().also {
                    it.surfaceProvider = previewView?.surfaceProvider
                }

                // Ask CameraX for RGBA_8888 so the YUV->RGB conversion happens in
                // native code, instead of the old per-pixel Kotlin BT.601 loop.
                //
                // Resolve to a small analysis stream: the model is 640x640, so
                // feeding it a 1280x960 frame just wastes downsample work.
                val resolutionSelector = ResolutionSelector.Builder()
                    .setResolutionStrategy(
                        ResolutionStrategy(
                            Size(640, 640),
                            ResolutionStrategy.FALLBACK_RULE_CLOSEST_LOWER_THEN_HIGHER,
                        )
                    )
                    .build()

                val imageAnalysis = ImageAnalysis.Builder()
                    .setBackpressureStrategy(ImageAnalysis.STRATEGY_KEEP_ONLY_LATEST)
                    .setOutputImageFormat(ImageAnalysis.OUTPUT_IMAGE_FORMAT_RGBA_8888)
                    .setResolutionSelector(resolutionSelector)
                    .build()

                imageAnalysis.setAnalyzer(executor) { imageProxy ->
                    handleFrame(imageProxy)
                }
                provider.unbindAll()
                provider.bindToLifecycle(
                    this,
                    CameraSelector.DEFAULT_BACK_CAMERA,
                    preview,
                    imageAnalysis,
                )
            } catch (e: Exception) {
                feedText = "Camera failed: ${e.message}"
            }
        }, ContextCompat.getMainExecutor(this))
    }

    private fun handleFrame(imageProxy: ImageProxy) {
        val infer = inference
        if (infer == null) {
            imageProxy.close()
            return
        }

        val frameW = imageProxy.width
        val frameH = imageProxy.height
        val expectedBytes = frameW * frameH * 4

        if (rgbaBytes.size < expectedBytes) {
            rgbaBytes = ByteArray(expectedBytes)
        }

        // Single bulk copy out of the ImageProxy plane.
        val planeBuffer = imageProxy.planes[0].buffer
        planeBuffer.rewind()
        planeBuffer.get(rgbaBytes, 0, minOf(expectedBytes, planeBuffer.remaining()))

        val pre = infer.preprocessor()
        val lb: Letterbox = pre.fillFromRgba(rgbaBytes, frameW, frameH)

        infer.run(confThreshold, inputDetections)

        // Map model coords -> frame coords, reusing the list.
        frameDetections.clear()
        val invScale = 1f / lb.scale
        val fw = frameW.toFloat()
        val fh = frameH.toFloat()
        for (i in inputDetections.indices) {
            val d = inputDetections[i]
            frameDetections.add(
                Detection(
                    ((d.x1 - lb.offX) * invScale).coerceIn(0f, fw),
                    ((d.y1 - lb.offY) * invScale).coerceIn(0f, fh),
                    ((d.x2 - lb.offX) * invScale).coerceIn(0f, fw),
                    ((d.y2 - lb.offY) * invScale).coerceIn(0f, fh),
                    d.confidence,
                    d.classId,
                )
            )
        }

        val count = frameDetections.size
        val now = System.currentTimeMillis()
        if (lastTimeMs > 0) lastFps = 1000.0f / (now - lastTimeMs)
        lastTimeMs = now

        // Hand a snapshot to Compose only; the scratch lists stay private.
        val snapshot = ArrayList(frameDetections)
        handler.post {
            detections = snapshot
            frameSize = IntSize(frameW, frameH)
            feedText = "%.1f FPS  %d boxes  %s".format(
                lastFps,
                count,
                infer.executionProvider,
            )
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

private fun copyAssetToCacheFile(context: Context, assetName: String): File? {
    try {
        val input = context.assets.open(assetName)
        val outFile = File(context.cacheDir, assetName)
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
