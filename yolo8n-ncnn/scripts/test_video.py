#!/usr/bin/env python3
"""Test the newly trained YOLOv8n weights on a video.

Usage:
  python scripts/test_video.py --video my_video.mp4 [--weights runs/.../best.pt] [--out video_pred.mp4] [--conf 0.4]
"""
import argparse
from pathlib import Path

import cv2
from ultralytics import YOLO

DEFAULT_WEIGHTS = "runs/detect/runs/detect/yolov8n-train/weights/best.pt"


def main():
    p = argparse.ArgumentParser(description="Run detection on a video")
    p.add_argument("--weights", default=DEFAULT_WEIGHTS, help="trained .pt weights")
    p.add_argument("--video", required=True, help="input video")
    p.add_argument("--out", default=None, help="output video (default: <video>_pred.mp4)")
    p.add_argument("--conf", type=float, default=0.4, help="confidence threshold")
    args = p.parse_args()

    src = Path(args.video)
    if not src.exists():
        raise SystemExit(f"Video not found: {src}")
    if not Path(args.weights).exists():
        raise SystemExit(f"Weights not found: {args.weights}")

    model = YOLO(args.weights)
    cap = cv2.VideoCapture(str(src))
    if not cap.isOpened():
        raise SystemExit(f"Cannot open video: {src}")

    w = int(cap.get(cv2.CAP_PROP_FRAME_WIDTH))
    h = int(cap.get(cv2.CAP_PROP_FRAME_HEIGHT))
    fps = cap.get(cv2.CAP_PROP_FPS) or 30.0

    out = args.out or str(src.with_suffix("")) + "_pred.mp4"
    writer = cv2.VideoWriter(out, cv2.VideoWriter_fourcc(*"mp4v"), fps, (w, h))

    frame_idx = 0
    detected = 0
    while True:
        ok, frame = cap.read()
        if not ok:
            break
        r = model.predict(frame, conf=args.conf, imgsz=640, verbose=False)[0]
        n = len(r.boxes)
        detected += n
        out_frame = r.plot()
        writer.write(out_frame)
        frame_idx += 1

    cap.release()
    writer.release()
    print(f"Processed {frame_idx} frames, {detected} detections total")
    print(f"Saved: {out}")


if __name__ == "__main__":
    main()
