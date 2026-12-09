#!/usr/bin/env python3
"""Convert YOLOv8n ONNX -> ncnn .param/.bin.

Uses the pnnx tool (pip install pnnx), which is the supported ONNX->ncnn
converter for ncnn (the repo does not ship a scripts/conv_onnx.py).
"""
import argparse
import subprocess
import sys


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--onnx", required=True)
    p.add_argument("--param", default="yolov8n.param")
    p.add_argument("--bin", default="yolov8n.bin")
    p.add_argument("--pnnx", default="pnnx",
                   help="pnnx command (e.g. venv/bin/pnnx)")
    args = p.parse_args()

    cmd = [args.pnnx, args.onnx, f"ncnnparam={args.param}", f"ncnnbin={args.bin}"]
    print("Running:", " ".join(cmd))
    subprocess.run(cmd, check=True)
    print("Done:", args.param, args.bin)


if __name__ == "__main__":
    main()
