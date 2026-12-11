package com.dronecam.yolo8.engine

import ai.onnxruntime.OnnxTensor
import ai.onnxruntime.OrtEnvironment
import ai.onnxruntime.OrtException
import ai.onnxruntime.OrtSession
import android.util.Log
import java.io.File
import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.nio.FloatBuffer
import java.util.Collections

/**
 * A detection in INPUT-tensor coordinates (0..inputW x 0..inputH).
 * Uses primitive fields instead of a FloatArray to avoid per-detection allocation.
 */
class Detection(
    @JvmField var x1: Float,
    @JvmField var y1: Float,
    @JvmField var x2: Float,
    @JvmField var y2: Float,
    @JvmField var confidence: Float,
    @JvmField var classId: Int,
)

/**
 * Preprocessing scratch space, allocated once and reused for every frame.
 *
 * CameraX gives us RGBA_8888 packed bytes (see ImageAnalysis.setOutputImageFormat),
 * so the YUV->RGB conversion is done natively. All we do here is:
 *   RGBA bytes -> letterboxed, normalised, planar RGB float tensor.
 */
class FramePreprocessor(
    val inputW: Int = 640,
    val inputH: Int = 640,
) {
    private val planeSize = inputW * inputH
    val pixels = FloatArray(3 * planeSize)

    /** Direct, native-order float buffer view over [pixels] (no copy). */
    private val pixelsBuffer: FloatBuffer = ByteBuffer
        .allocateDirect(pixels.size * 4)
        .order(ByteOrder.nativeOrder())
        .asFloatBuffer()

    private val shape = longArrayOf(1, 3, inputH.toLong(), inputW.toLong())

    /**
     * Writes RGBA bytes into the planar RGB float tensor.
     *
     * @return geometry used to map model coords back to frame coords.
     */
    fun fillFromRgba(rgba: ByteArray, frameW: Int, frameH: Int): Letterbox {
        val scale = minOf(inputW.toFloat() / frameW, inputH.toFloat() / frameH)
        val newW = (frameW * scale).toInt().coerceAtLeast(1)
        val newH = (frameH * scale).toInt().coerceAtLeast(1)
        val offX = (inputW - newW) / 2
        val offY = (inputH - newH) / 2

        // Zero only the letterbox borders that the previous frame may have used.
        // (The resized content region is fully overwritten below.)
        val rBase = 0
        val gBase = planeSize
        val bBase = 2 * planeSize
        if (offY > 0) {
            var i = 0
            val topEnd = offY * inputW
            while (i < topEnd) {
                pixels[rBase + i] = 0f
                pixels[gBase + i] = 0f
                pixels[bBase + i] = 0f
                i++
            }
        }
        val contentEnd = (offY + newH) * inputW
        if (contentEnd < planeSize) {
            var i = contentEnd
            while (i < planeSize) {
                pixels[rBase + i] = 0f
                pixels[gBase + i] = 0f
                pixels[bBase + i] = 0f
                i++
            }
        }
        if (offX > 0) {
            var y = 0
            while (y < newH) {
                val rowBase = (offY + y) * inputW
                var i = rowBase
                val rowEnd = rowBase + offX
                while (i < rowEnd) {
                    pixels[rBase + i] = 0f
                    pixels[gBase + i] = 0f
                    pixels[bBase + i] = 0f
                    i++
                }
                val rightStart = rowBase + offX + newW
                i = rightStart
                val rightEnd = rowBase + inputW
                while (i < rightEnd) {
                    pixels[rBase + i] = 0f
                    pixels[gBase + i] = 0f
                    pixels[bBase + i] = 0f
                    i++
                }
                y++
            }
        }

        // Inverse mapping table: model column -> source column (avoids divides per pixel).
        val srcX = IntArray(newW)
        for (x in 0 until newW) {
            srcX[x] = (x / scale).toInt().coerceIn(0, frameW - 1)
        }
        val invScale = 1f / 255f

        var dy = 0
        while (dy < newH) {
            val sy = (dy / scale).toInt().coerceIn(0, frameH - 1)
            val srcRowBase = sy * frameW * 4          // RGBA: 4 bytes per pixel
            val dstRowBase = (offY + dy) * inputW + offX
            var dx = 0
            while (dx < newW) {
                val si = srcRowBase + srcX[dx] * 4
                val di = dstRowBase + dx
                pixels[rBase + di] = (rgba[si].toInt() and 0xFF) * invScale
                pixels[gBase + di] = (rgba[si + 1].toInt() and 0xFF) * invScale
                pixels[bBase + di] = (rgba[si + 2].toInt() and 0xFF) * invScale
                dx++
            }
            dy++
        }

        return Letterbox(scale, offX, offY)
    }

    /** Copies [pixels] into the direct buffer and returns it, ready for a tensor. */
    fun asFloatBuffer(): FloatBuffer {
        pixelsBuffer.clear()
        pixelsBuffer.put(pixels)
        pixelsBuffer.rewind()
        return pixelsBuffer
    }

    fun shape(): LongArray = shape
}

/** Geometry mapping a frame into the letterboxed model input. */
class Letterbox(
    @JvmField val scale: Float,
    @JvmField val offX: Int,
    @JvmField val offY: Int,
)

/**
 * Runs an exported YOLOv8n ONNX model via ONNX Runtime (Android).
 * Input  (1, 3, H, W) float, 0-1 normalized, RGB.
 * Output (1, 4 + nc, anchors) -- centre (x,y), w, h, per-class scores.
 *
 * The session, tensor and output buffers are all reused across frames so a
 * steady-state frame performs zero large allocations.
 */
class YoloInference(modelFile: File, private val inputName: String = "images") {
    private val env: OrtEnvironment = OrtEnvironment.getEnvironment()
    private val session: OrtSession
    private val preprocessor: FramePreprocessor
    private lateinit var inputTensor: OnnxTensor
    val executionProvider: String

    val inputW: Int = 640
    val inputH: Int = 640
    var numClasses = 1
        private set
    private var anchors = 8400

    /** Reused output scratch, grown once on the first frame if needed. */
    private var outData = FloatArray(0)

    init {
        val initializedSession = try {
            createSession(modelFile, useNnapi = true) to "NNAPI"
        } catch (e: OrtException) {
            Log.w(TAG, "NNAPI session creation failed; falling back to CPU", e)
            createSession(modelFile, useNnapi = false) to "CPU"
        }
        session = initializedSession.first
        executionProvider = initializedSession.second
        preprocessor = FramePreprocessor(inputW, inputH)
        inputTensor = OnnxTensor.createTensor(
            env,
            preprocessor.asFloatBuffer(),
            preprocessor.shape(),
        )
        probe()
    }

    private fun createSession(modelFile: File, useNnapi: Boolean): OrtSession {
        val options = OrtSession.SessionOptions()
        try {
            // Keep intra-op parallelism modest so inference does not starve the preview/UI.
            options.setIntraOpNumThreads(2)
            options.setOptimizationLevel(OrtSession.SessionOptions.OptLevel.ALL_OPT)
            options.setMemoryPatternOptimization(true)
            if (useNnapi) options.addNnapi()
            return env.createSession(modelFile.absolutePath, options)
        } finally {
            options.close()
        }
    }

    private fun probe() {
        val result = session.run(Collections.singletonMap(inputName, inputTensor))
        try {
            val entry = result.firstOrNull()
            if (entry != null && entry.value is OnnxTensor) {
                val shape = (entry.value as OnnxTensor).info.shape
                if (shape.size >= 3) {
                    numClasses = shape[1].toInt() - 4
                    anchors = shape[2].toInt()
                    outData = FloatArray((shape[0] * shape[1] * shape[2]).toInt())
                }
            }
        } finally {
            result.close()
        }
    }

    /** The shared preprocessor, so the caller writes straight into inference scratch. */
    fun preprocessor(): FramePreprocessor = preprocessor

    /**
     * Runs inference on the already-filled [preprocessor] scratch and returns
     * detections in INPUT-tensor coordinates, reusing [reuseList].
     */
    fun run(
        confThreshold: Float,
        reuseList: MutableList<Detection>,
    ) {
        reuseList.clear()

        val result = session.run(Collections.singletonMap(inputName, inputTensor))
        try {
            val entry = result.firstOrNull()
            if (entry == null || entry.value !is OnnxTensor) return
            val outTensor = entry.value as OnnxTensor
            val buffer = outTensor.floatBuffer
            val needed = buffer.remaining()
            if (outData.size < needed) outData = FloatArray(needed)
            buffer.get(outData, 0, needed)

            val data = outData
            val n = anchors
            for (i in 0 until n) {
                val cx = data[i]
                val cy = data[n + i]
                val w = data[2 * n + i]
                val h = data[3 * n + i]

                var bestClass = 0
                var bestScore = 0f
                var c = 0
                while (c < numClasses) {
                    val s = data[(4 + c) * n + i]
                    if (s > bestScore) {
                        bestScore = s
                        bestClass = c
                    }
                    c++
                }
                if (bestScore < confThreshold) continue

                val halfW = w * 0.5f
                val halfH = h * 0.5f
                reuseList.add(
                    Detection(
                        cx - halfW,
                        cy - halfH,
                        cx + halfW,
                        cy + halfH,
                        bestScore,
                        bestClass,
                    )
                )
            }
        } finally {
            result.close()
        }
    }

    fun close() {
        inputTensor.close()
        session.close()
    }

    private companion object {
        const val TAG = "YoloInference"
    }
}
