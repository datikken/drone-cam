#!/usr/bin/env python3
"""Fine-tune YOLOv8n on a dataset.

Example dataset layout:
  data/images/train/*.jpg  data/images/val/*.jpg
  data/labels/train/*.txt  data/labels/val/*.txt
  data/dataset.yaml  (with 'train:' / 'val:' / 'nc:' / 'names:')
"""
import argparse

from ultralytics import YOLO


def main():
    p = argparse.ArgumentParser(description="Train YOLOv8n")
    p.add_argument("--data", required=True, help="dataset YAML (see data/)")
    p.add_argument("--epochs", type=int, default=100)
    p.add_argument("--batch", type=int, default=16)
    p.add_argument("--imgsz", type=int, default=640)
    p.add_argument("--model", default="yolov8n.pt", help="base weights to start from")
    args = p.parse_args()

    model = YOLO(args.model)
    model.train(
        data=args.data,
        epochs=args.epochs,
        batch=args.batch,
        imgsz=args.imgsz,
        device="cuda",  # change to 'cpu' if you have no GPU
        project="runs/detect",
        name="yolov8n-train",
        patience=20,
    )
    print("Done:", model.ckpt_path)


if __name__ == "__main__":
    main()
