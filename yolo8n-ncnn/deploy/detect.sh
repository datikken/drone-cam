#!/bin/bash
# Example deployment script for the Arduino Uno Q.
# Copy this + model + ncnn binary to the board.
set -euo pipefail
MODEL_PARAM="model.param"
MODEL_BIN="model.bin"
INPUT="${2:-test.jpg}"

echo "Running YOLOv8n on $INPUT"
./detect "$MODEL_PARAM" "$MODEL_BIN" "$INPUT"
