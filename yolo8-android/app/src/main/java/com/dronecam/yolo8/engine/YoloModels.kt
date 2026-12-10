package com.dronecam.yolo8.engine

import ai.onnxruntime.OnnxTensor
import ai.onnxruntime.OrtEnvironment
import ai.onnxruntime.OrtSession
import java.io.File
import java.nio.FloatBuffer
import java.util.Collections

data class Detection(
    val box: FloatArray,          // [x1, y1, x2, y2] in INPUT tensor coordinates
    val confidence: Float,
    val classId: Int
)

/**
 * Runs an exported YOLOv8n ONNX model via ONNX Runtime (Android).
 * Input  (1, 3, H, W) float, 0-1 normalized, RGB.
 * Output (1, 4 + nc, anchors) -- center (x,y), w, h, per-class scores.
 * Shapes are read from the actual output tensor, not hardcoded.
 */
class YoloInference(modelFile: File, private val inputName: String = "images") {
    private val env: OrtEnvironment = OrtEnvironment.getEnvironment()
    private val session: OrtSession = env.createSession(modelFile.absolutePath)

    val inputW: Int = 640
    val inputH: Int = 640
    var numClasses = 1
    private var anchors = 8400

    private fun makeTensor(pixels: FloatArray, batch: Int, ch: Int, h: Int, w: Int): OnnxTensor {
        val buffer = FloatBuffer.wrap(pixels)
        val shape = longArrayOf(batch.toLong(), ch.toLong(), h.toLong(), w.toLong())
        return OnnxTensor.createTensor(env, buffer, shape)
    }

    init {
        probe()
    }

    private fun probe() {
        val dummy = FloatArray(1 * 3 * 640 * 640) { 0f }
        val tensor = makeTensor(dummy, 1, 3, 640, 640)
        val result = session.run(Collections.singletonMap(inputName, tensor))
        val entry = result.firstOrNull()
        if (entry != null && entry.value is OnnxTensor) {
            val outTensor = entry.value as OnnxTensor
            val shape = outTensor.info.shape
            if (shape.size >= 3) {
                numClasses = shape[1].toInt() - 4
                anchors = shape[2].toInt()
            }
        }
        tensor.close()
        result.close()
    }

    /**
     * Run inference on a letterboxed RGB input already scaled to inputW x inputH.
     * Boxes are returned in INPUT tensor coordinates (0..inputW/inputH).
     */
    fun run(inputPixels: FloatArray, confThreshold: Float): List<Detection> {
        val tensor = makeTensor(inputPixels, 1, 3, inputH, inputW)
        val result = session.run(Collections.singletonMap(inputName, tensor))
        val entry = result.firstOrNull()
        if (entry == null || entry.value !is OnnxTensor) {
            tensor.close()
            result.close()
            return emptyList()
        }

        val outTensor = entry.value as OnnxTensor
        val floatBuffer = outTensor.floatBuffer
        val data = FloatArray(floatBuffer.remaining())
        floatBuffer.get(data)

        val boxes = ArrayList<Detection>()
        for (i in 0 until anchors) {
            val cx = data[i]
            val cy = data[anchors + i]
            val w = data[2 * anchors + i]
            val h = data[3 * anchors + i]
            var bestClass = 0
            var bestScore = 0f
            for (c in 0 until numClasses) {
                val s = data[(4 + c) * anchors + i]
                if (s > bestScore) { bestScore = s; bestClass = c }
            }
            if (bestScore < confThreshold) continue
            boxes.add(
                Detection(
                    floatArrayOf(cx - w / 2, cy - h / 2, cx + w / 2, cy + h / 2),
                    bestScore, bestClass
                )
            )
        }
        tensor.close()
        result.close()
        return boxes
    }

    fun close() {
        session.close()
        env.close()
    }
}
