#!/usr/bin/env python3
"""Split custom photos into a YOLO dataset layout.

Input: a folder of images (jpg/png/bmp).
Output: data/images/{train,val}/ + labels are NOT written here — labels
come from an annotation tool (e.g. LabelMe, CVAT, or YOLO-format text files).

This script only arranges pictures and writes a dataset.yaml.
"""
import argparse
import random
import shutil
from pathlib import Path

IMAGE_EXTS = {".jpg", ".jpeg", ".png", ".bmp"}


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--src", required=True, help="folder with custom photos")
    p.add_argument("--out", default="./images", help="output dataset dir")
    p.add_argument("--val-ratio", type=float, default=0.2)
    p.add_argument("--seed", type=int, default=42)
    args = p.parse_args()

    src = Path(args.src)
    images = [f for f in src.iterdir() if f.suffix.lower() in IMAGE_EXTS]
    if not images:
        print(f"No images found in {src}")
        return

    random.Random(args.seed).shuffle(images)
    n_val = max(1, int(len(images) * args.val_ratio))
    val, train = images[:n_val], images[n_val:]

    out = Path(args.out)
    for split, files in [("train", train), ("val", val)]:
        (out / split).mkdir(parents=True, exist_ok=True)
        for f in files:
            shutil.copy2(f, out / split / f.name)
        print(f"{split}: {len(files)} images")

    print("\nNext:")
    print("  1. Annotate with labels (boxes + class ids) in YOLO format:")
    print("     data/labels/train/<image>.txt   data/labels/val/<image>.txt")
    print("     each line:  <class_id> <x_center> <y_center> <w> <h>  (0-1 normalized)")
    print("  2. Fill in the class names + nc in data/dataset.yaml")


if __name__ == "__main__":
    main()
