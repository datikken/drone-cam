#!/usr/bin/env python3
"""Export a trained YOLOv8n (.pt) to ONNX."""
import argparse

from ultralytics import YOLO


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--weights", required=True, help="best.pt from training")
    p.add_argument("--imgsz", type=int, default=640)
    p.add_argument("--out", default="yolov8n.onnx")
    args = p.parse_args()

    model = YOLO(args.weights)
    # export to ONNX (opset 12, simplify off by default)
    model.export(format="onnx", imgsz=args.imgsz, opset=12, simplify=False)
    print("Exported:", args.out)


if __name__ == "__main__":
    main()
