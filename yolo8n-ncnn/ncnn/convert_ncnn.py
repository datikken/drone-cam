#!/usr/bin/env python3
"""Convert YOLOv8n ONNX -> ncnn .param/.bin.

Requires ncnn (clone the ncnn repo or build it). Uses ncnn's converter:
  ncnn conv_onnx.py or onnx2ncnn script from the ncnn/scripts directory.

Note: YOLOv8-style exports have a custom head; the standard ncnn converter
may not handle all of YOLOv8's ops. Recommended: use the ncnn `yolo` export
path or hand-build a ncnn .param from the ONNX graph.
"""
import argparse
import subprocess
import sys


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--onnx", required=True)
    p.add_argument("--param", default="yolov8n.param")
    p.add_argument("--bin", default="yolov8n.bin")
    p.add_argument("--ncnn-script", default="scripts/conv_onnx.py",
                   help="path to ncnn's ONNX conversion script (from the ncnn repo)")
    args = p.parse_args()

    cmd = ["python3", args.ncnn_script,
           "--onnx", args.onnx,
           "--param", args.param,
           "--bin", args.bin]
    print("Running:", " ".join(cmd))
    subprocess.run(cmd, check=True)
    print("Done:", args.param, args.bin)


if __name__ == "__main__":
    main()
