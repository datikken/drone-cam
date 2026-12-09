#!/usr/bin/env python3
"""Test the newly trained YOLOv8n weights on a photo.

Usage:
  python scripts/test_photo.py --image drone.jpg [--weights runs/.../best.pt] [--out runs_photo_pred.jpg]
"""
import argparse
from pathlib import Path

from ultralytics import YOLO

DEFAULT_WEIGHTS = "/home/kintoki/Documents/drone-cam/yolo8n-ncnn/training/runs/detect/runs/detect/yolov8n-train-2/weights/best.pt"


def main():
    p = argparse.ArgumentParser(description="Run detection on a photo")
    p.add_argument("--weights", default=DEFAULT_WEIGHTS, help="trained .pt weights")
    p.add_argument("--image", required=True, help="input image")
    p.add_argument("--out", default=None, help="output image path (default: <image>_pred.jpg)")
    p.add_argument("--conf", type=float, default=0.4, help="confidence threshold")
    args = p.parse_args()

    src = Path(args.image)
    if not src.exists():
        raise SystemExit(f"Image not found: {src}")
    if not Path(args.weights).exists():
        raise SystemExit(f"Weights not found: {args.weights}")

    model = YOLO(args.weights)
    results = model.predict(source=str(src), conf=args.conf, imgsz=640, verbose=False)
    r = results[0]

    n = len(r.boxes)
    print(f"{src}: {n} detection(s)")
    for box in r.boxes:
        cls = int(box.cls[0])
        print(f"  {model.names[cls]}  conf={float(box.conf[0]):.2f}  box={box.xyxy[0].tolist()}")

    out = args.out or str(src.with_suffix("")) + "_pred.jpg"
    r.save(filename=out)
    print(f"Saved annotated image: {out}")


if __name__ == "__main__":
    main()
