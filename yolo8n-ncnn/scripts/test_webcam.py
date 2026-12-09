#!/usr/bin/env python3
"""Test the newly trained YOLOv8n weights on the webcam (live feed).

Usage:
  python scripts/test_webcam.py [--weights runs/.../best.pt] [--camera 0] [--conf 0.4]

Press 'q' in the window to quit.
"""
import argparse
from pathlib import Path

import cv2
from ultralytics import YOLO

DEFAULT_WEIGHTS = "runs/detect/runs/detect/yolov8n-train-2/weights/best.pt"


def main():
    p = argparse.ArgumentParser(description="Run detection on the webcam")
    p.add_argument("--weights", default=DEFAULT_WEIGHTS, help="trained .pt weights")
    p.add_argument("--camera", type=int, default=0, help="camera index")
    p.add_argument("--conf", type=float, default=0.4, help="confidence threshold")
    args = p.parse_args()

    if not Path(args.weights).exists():
        raise SystemExit(f"Weights not found: {args.weights}")

    model = YOLO(args.weights)
    cap = cv2.VideoCapture(args.camera)
    if not cap.isOpened():
        raise SystemExit(f"Cannot open camera {args.camera}")

    print("Webcam running — press 'q' to quit")
    while True:
        ok, frame = cap.read()
        if not ok:
            break
        r = model.predict(frame, conf=args.conf, imgsz=640, verbose=False)[0]
        out_frame = r.plot()
        cv2.imshow("webcam — YOLO", out_frame)
        if cv2.waitKey(1) & 0xFF == ord("q"):
            break

    cap.release()
    cv2.destroyAllWindows()


if __name__ == "__main__":
    main()
