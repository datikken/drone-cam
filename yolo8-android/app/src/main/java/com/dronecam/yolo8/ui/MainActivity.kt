package com.dronecam.yolo8.ui

import android.Manifest
import android.content.Context
import android.content.pm.PackageManager
import android.graphics.Bitmap
import android.graphics.BitmapFactory
import android.graphics.Matrix
import android.net.Uri
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.util.Size
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.activity.result.PickVisualMediaRequest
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
import androidx.exifinterface.media.ExifInterface
import com.dronecam.yolo8.engine.Detection
import com.dronecam.yolo8.engine.Letterbox
import com.dronecam.yolo8.engine.YoloInference
import java.io.File
import java.io.IOException
import java.util.concurrent.Executors
import java.util.concurrent.TimeUnit

private const val MAX_PHOTO_DIMENSION = 1280

class MainActivity : ComponentActivity() {
    private var inference: YoloInference? = null
    private var previewView: PreviewView? = null
    private var boundCameraProvider: ProcessCameraProvider? = null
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
    private var viewingPhoto by mutableStateOf(false)
    private var photoBitmap by mutableStateOf<Bitmap?>(null)
    private var photoDetections by mutableStateOf<List<Detection>>(emptyList())
    private var photoStatus by mutableStateOf("Choose an image")
    private var photoProcessing by mutableStateOf(false)
    private var feedText by mutableStateOf("Starting …")
    private var showCamera by mutableStateOf(false)
    private var statusMessage by mutableStateOf("")

    private val permissionLauncher = registerForActivityResult(
        ActivityResultContracts.RequestPermission()
    ) { granted ->
        cameraPermissionGranted = granted
    }

    private val imagePicker = registerForActivityResult(
        ActivityResultContracts.PickVisualMedia(),
    ) { uri ->
        if (uri != null) {
            processSelectedImage(uri)
        }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        enableEdgeToEdge()
        requestCameraPermission()
        loadBundledModel()

        setContent {
            DroneCamTheme {
                if (viewingPhoto) {
                    PhotoResultScreen(
                        bitmap = photoBitmap,
                        statusText = photoStatus,
                        processing = photoProcessing,
                        detections = photoDetections,
                        onPickImage = { launchImagePicker() },
                        onReturnToCamera = {
                            viewingPhoto = false
                            photoBitmap = null
                            photoDetections = emptyList()
                        },
                    )
                } else if (showCamera && previewView != null) {
                    CameraScreen(
                        feedText = feedText,
                        detections = detections,
                        frameSize = frameSize,
                        previewView = previewView!!,
                        permissionGranted = cameraPermissionGranted,
                        onPickImage = { launchImagePicker() },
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
            val paramFile = copyAssetToCacheFile(this, "yolov8n.ncnn.param")
            val modelFile = copyAssetToCacheFile(this, "yolov8n.ncnn.bin")
            if (paramFile == null || modelFile == null) {
                showCamera = false
                statusMessage =
                    "Bundled NCNN model files are missing from app/src/main/assets/."
                return
            }
            inference = YoloInference(paramFile, modelFile)
            ensurePreviewView()
            showCamera = true
            feedText = if (inference?.usingVulkan == true) {
                "Running · Vulkan"
            } else {
                "Running · CPU"
            }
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

    private fun launchImagePicker() {
        imagePicker.launch(
            PickVisualMediaRequest(ActivityResultContracts.PickVisualMedia.ImageOnly),
        )
    }

    private fun processSelectedImage(uri: Uri) {
        viewingPhoto = true
        photoBitmap = null
        photoDetections = emptyList()
        photoProcessing = true
        photoStatus = "Loading image…"
        boundCameraProvider?.unbindAll()

        executor.execute {
            try {
                val bitmap = decodeSelectedImage(uri)
                val infer = inference ?: throw IllegalStateException("The model is not ready.")
                val rgba = bitmap.toRgbaBytes()
                val letterbox = infer.preprocessor().fillFromRgba(rgba, bitmap.width, bitmap.height)
                infer.run(confThreshold, inputDetections)
                val snapshot = mapDetectionsToFrame(bitmap.width, bitmap.height, letterbox)
                val backend = if (infer.usingVulkan) "Vulkan" else "CPU"
                handler.post {
                    photoBitmap = bitmap
                    photoDetections = snapshot
                    photoStatus = "${snapshot.size} boxes · $backend"
                    photoProcessing = false
                }
            } catch (e: IOException) {
                showPhotoError(e)
            } catch (e: SecurityException) {
                showPhotoError(e)
            } catch (e: IllegalArgumentException) {
                showPhotoError(e)
            } catch (e: IllegalStateException) {
                showPhotoError(e)
            }
        }
    }

    private fun showPhotoError(error: Exception) {
        handler.post {
            photoStatus = "Could not analyze image: ${error.message ?: "Unknown error"}"
            photoProcessing = false
        }
    }

    private fun decodeSelectedImage(uri: Uri): Bitmap {
        val exif = contentResolver.openInputStream(uri)?.use { ExifInterface(it) }
            ?: throw IOException("Unable to open the selected image.")

        val bounds = BitmapFactory.Options().apply { inJustDecodeBounds = true }
        val boundsStream = contentResolver.openInputStream(uri)
            ?: throw IOException("Unable to read the selected image.")
        boundsStream.use { BitmapFactory.decodeStream(it, null, bounds) }

        if (bounds.outWidth <= 0 || bounds.outHeight <= 0) {
            throw IOException("The selected file is not a supported image.")
        }

        var sampleSize = 1
        while (maxOf(bounds.outWidth, bounds.outHeight) / sampleSize > MAX_PHOTO_DIMENSION) {
            sampleSize *= 2
        }
        val options = BitmapFactory.Options().apply {
            inSampleSize = sampleSize
            inPreferredConfig = Bitmap.Config.ARGB_8888
        }
        val decoded = contentResolver.openInputStream(uri)?.use {
            BitmapFactory.decodeStream(it, null, options)
        } ?: throw IOException("Unable to decode the selected image.")

        val rotation = exif.rotationDegrees
        if (rotation == 0 && !exif.isFlipped) {
            return decoded
        }

        val matrix = Matrix().apply {
            postRotate(rotation.toFloat())
            if (exif.isFlipped) {
                postScale(-1f, 1f)
            }
        }
        return Bitmap.createBitmap(decoded, 0, 0, decoded.width, decoded.height, matrix, true)
            .also { if (it !== decoded) decoded.recycle() }
    }

    private fun Bitmap.toRgbaBytes(): ByteArray {
        val argbPixels = IntArray(width * height)
        getPixels(argbPixels, 0, width, 0, 0, width, height)
        val rgba = ByteArray(argbPixels.size * 4)
        for (i in argbPixels.indices) {
            val pixel = argbPixels[i]
            val offset = i * 4
            rgba[offset] = (pixel shr 16).toByte()
            rgba[offset + 1] = (pixel shr 8).toByte()
            rgba[offset + 2] = pixel.toByte()
            rgba[offset + 3] = (pixel ushr 24).toByte()
        }
        return rgba
    }

    private fun bindCamera() {
        ensurePreviewView()
        val providerFuture = ProcessCameraProvider.getInstance(this)
        providerFuture.addListener({
            try {
                if (viewingPhoto) {
                    return@addListener
                }
                val provider = providerFuture.get()
                boundCameraProvider = provider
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

        val snapshot = mapDetectionsToFrame(frameW, frameH, lb)

        val count = snapshot.size
        val now = System.currentTimeMillis()
        if (lastTimeMs > 0) lastFps = 1000.0f / (now - lastTimeMs)
        lastTimeMs = now

        handler.post {
            detections = snapshot
            frameSize = IntSize(frameW, frameH)
            feedText = "%.1f FPS  %d boxes  %s".format(
                lastFps,
                count,
                if (infer.usingVulkan) "Vulkan" else "CPU",
            )
        }

        imageProxy.close()
    }

    private fun mapDetectionsToFrame(width: Int, height: Int, letterbox: Letterbox): List<Detection> {
        frameDetections.clear()
        val inverseScale = 1f / letterbox.scale
        val frameWidth = width.toFloat()
        val frameHeight = height.toFloat()
        for (detection in inputDetections) {
            frameDetections.add(
                Detection(
                    ((detection.x1 - letterbox.offX) * inverseScale).coerceIn(0f, frameWidth),
                    ((detection.y1 - letterbox.offY) * inverseScale).coerceIn(0f, frameHeight),
                    ((detection.x2 - letterbox.offX) * inverseScale).coerceIn(0f, frameWidth),
                    ((detection.y2 - letterbox.offY) * inverseScale).coerceIn(0f, frameHeight),
                    detection.confidence,
                    detection.classId,
                )
            )
        }
        return ArrayList(frameDetections)
    }

    override fun onDestroy() {
        executor.shutdown()
        val closingInference = inference
        inference = null
        Thread({
            try {
                if (executor.awaitTermination(30, TimeUnit.SECONDS)) {
                    closingInference?.close()
                }
            } catch (e: InterruptedException) {
                Thread.currentThread().interrupt()
            }
        }, "ncnn-shutdown").start()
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
