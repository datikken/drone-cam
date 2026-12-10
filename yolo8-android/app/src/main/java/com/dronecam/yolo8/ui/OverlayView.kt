package com.dronecam.yolo8.ui

import android.content.Context
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
import android.view.View
import com.dronecam.yolo8.engine.Detection

/**
 * Draws YOLO boxes over the preview. Boxes are passed in FRAME coordinates
 * (0..frameW x 0..frameH). The preview area is letterbox-centered inside the
 * view, so the view draws with the same letterbox transform.
 */
class OverlayView(context: Context) : View(context) {
    private var detections: List<Detection> = emptyList()
    private var frameW = 1
    private var frameH = 1

    private val boxPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        style = Paint.Style.STROKE
        strokeWidth = 4f
        color = Color.rgb(0, 255, 0)
    }
    private val fillPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        style = Paint.Style.FILL
        color = Color.rgb(0, 180, 0)
        alpha = 70
    }
    private val textPaint = Paint(Paint.ANTI_ALIAS_FLAG).apply {
        color = Color.rgb(255, 255, 255)
        textSize = 26f
        typeface = android.graphics.Typeface.create(android.graphics.Typeface.DEFAULT, android.graphics.Typeface.BOLD)
    }

    fun setFrameSize(w: Int, h: Int) {
        frameW = w
        frameH = h
    }

    fun setDetections(d: List<Detection>) {
        detections = d
        invalidate()
    }

    override fun onDraw(canvas: Canvas) {
        super.onDraw(canvas)
        if (detections.isEmpty() || frameW == 0) return
        val rect = rect
        val viewW = rect.width().toFloat()
        val viewH = rect.height().toFloat()
        // Letterbox the frame into the view (same as PreviewView FIT_CENTER).
        val scale = minOf(viewW / frameW, viewH / frameH)
        val offX = (viewW - frameW * scale) / 2f
        val offY = (viewH - frameH * scale) / 2f
        for (det in detections) {
            val x0 = det.box[0] * scale + offX
            val y0 = det.box[1] * scale + offY
            val x1 = det.box[2] * scale + offX
            val y1 = det.box[3] * scale + offY
            canvas.drawRect(x0, y0, x1, y1, fillPaint)
            canvas.drawRect(x0, y0, x1, y1, boxPaint)
            canvas.drawText("%.2f c%d".format(det.confidence, det.classId), x0, y0 - 6f, textPaint)
        }
    }
}
