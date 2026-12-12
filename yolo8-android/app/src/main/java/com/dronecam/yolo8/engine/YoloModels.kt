package com.dronecam.yolo8.engine

import java.io.File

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

}

/** Geometry mapping a frame into the letterboxed model input. */
class Letterbox(
    @JvmField val scale: Float,
    @JvmField val offX: Int,
    @JvmField val offY: Int,
)

/**
 * Runs the bundled YOLOv8n NCNN model, using Vulkan when the device exposes a GPU.
 */
class YoloInference(paramFile: File, modelFile: File) {
    private val bindings = NcnnBindings()
    private val preprocessor: FramePreprocessor

    val inputW: Int = 640
    val inputH: Int = 640
    private var nativeHandle = 0L
    val usingVulkan: Boolean
        get() = nativeHandle != 0L && bindings.nativeUsesVulkan(nativeHandle)

    init {
        nativeHandle = bindings.nativeCreate(paramFile.absolutePath, modelFile.absolutePath)
        check(nativeHandle != 0L) { "Failed to load the NCNN model." }
        preprocessor = FramePreprocessor(inputW, inputH)
    }

    fun preprocessor(): FramePreprocessor = preprocessor

    fun run(
        confThreshold: Float,
        reuseList: MutableList<Detection>,
    ) {
        reuseList.clear()
        check(nativeHandle != 0L) { "NCNN inference is closed." }
        val values = bindings.nativeRun(nativeHandle, preprocessor.pixels, confThreshold)
        var index = 0
        while (index + 5 < values.size) {
            reuseList.add(
                Detection(
                    values[index],
                    values[index + 1],
                    values[index + 2],
                    values[index + 3],
                    values[index + 4],
                    values[index + 5].toInt(),
                )
            )
            index += 6
        }
    }

    fun close() {
        if (nativeHandle != 0L) {
            bindings.nativeDestroy(nativeHandle)
            nativeHandle = 0L
        }
    }
}

private class NcnnBindings {
    companion object {
        init {
            System.loadLibrary("drone_ncnn")
        }
    }

    external fun nativeCreate(paramPath: String, modelPath: String): Long
    external fun nativeUsesVulkan(handle: Long): Boolean
    external fun nativeRun(handle: Long, input: FloatArray, threshold: Float): FloatArray
    external fun nativeDestroy(handle: Long)
}
