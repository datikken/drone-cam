# Deploy — Arduino Uno Q (Linux, 4 GB RAM, 32 GB eMMC)

The Uno Q runs a Linux image (Debian-class). It does NOT have a GPU.
YOLOv8n with ncnn is CPU-only and small; inference is roughly feasible
for a single 640x640 image, but real-time video at high FPS may not fit.

## Steps

1. Cross-compile ncnn for the Uno Q's ARM target (or install the ncnn
   package / prebuilt .so for its image). See ncnn/scripts and ncnn docs.
2. Copy the `deploy/detect.cpp` + `model.param` + `model.bin` to the board
   (eMMC has 32 GB; copy ~50 MB is trivial).
3. Build and run:

   make demo

4. Run inference on a test image / video stream:

   ./detect model.param model.bin input.jpg

## Requirements on the board
- ncnn runtime (CPU) + a small C++ (or Python via ncnn-py) inference wrapper
- model: yolov8n (~10-20 MB .param/.bin)
- input: one 640x640 RGB image or a video stream
- NOTE: 4 GB RAM is fine for inference; do not train on this device.

## What NOT to expect
- Real-time 30 FPS video inference: borderline; use a small image size (320)
  and/or a lower-resolution stream if you need FPS.
- Training: do not run training on the Uno Q.
