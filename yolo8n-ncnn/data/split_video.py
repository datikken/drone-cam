#!/usr/bin/env python3
"""Split a video into YOLO-style training frames.

Input:  one video file per category (e.g. videos/my-category/foo.mp4)
Output: data/images/train/<category>/<frame>.jpg (and a val split)

Labels (.txt) are NOT created automatically — annotate frames in a YOLO-style
tool (LabelMe, CVAT) with one label per frame.
"""
import argparse
from pathlib import Path
import cv2
import random

IMAGE_EXT = ".jpg"


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--videos", required=True, help="video folder or single video")
    p.add_argument("--category", required=True, help="new object category name")
    p.add_argument("--out", default="./images", help="output images dir")
    p.add_argument("--stride", type=int, default=30, help="keep every Nth frame")
    p.add_argument("--max", type=int, default=0, help="max frames to keep (0 = unlimited)")
    p.add_argument("--val-ratio", type=float, default=0.15)
    p.add_argument("--seed", type=int, default=42)
    args = p.parse_args()

    src = Path(args.videos)
    if src.is_file():
        videos = [src]
    else:
        videos = [f for f in src.iterdir() if f.suffix.lower() in {".mp4", ".avi", ".mkv", ".mov"}]
    if not videos:
        print(f"No videos found in {src}")
        return

    out_train = Path(args.out) / "train" / args.category
    out_val = Path(args.out) / "val" / args.category
    out_train.mkdir(parents=True, exist_ok=True)
    out_val.mkdir(parents=True, exist_ok=True)

    frames = []
    for v in videos:
        cap = cv2.VideoCapture(str(v))
        idx = 0
        while True:
            ret, frame = cap.read()
            if not ret:
                break
            if idx % args.stride == 0:
                frames.append((v.name, idx, frame))
            idx += 1
        cap.release()

    random.Random(args.seed).shuffle(frames)
    if args.max:
        frames = frames[:args.max]

    n_val = max(1, int(len(frames) * args.val_ratio)) if frames else 0
    val_frames = frames[:n_val]
    train_frames = frames[n_val:]

    for i, (vname, fidx, frame) in enumerate(train_frames):
        cv2.imwrite(str(out_train / f"{vname}_{fidx}.jpg"), frame)
    for i, (vname, fidx, frame) in enumerate(val_frames):
        cv2.imwrite(str(out_val / f"{vname}_{fidx}.jpg"), frame)

    print(f"train: {len(train_frames)} frames  val: {len(val_frames)} frames (category '{args.category}')")
    print("Next: annotate data/labels/train/<category>/ and data/labels/val/<category>/")


if __name__ == "__main__":
    main()
