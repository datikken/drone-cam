# Seraphim Drone Detection dataset — how to use

Snapshot (already downloaded/extracted):
/home/kintoki/.cache/huggingface/hub/datasets--lgrzybowski--seraphim-drone-detection-dataset/snapshots/5b1c8348bf67e6836e3dbc42b053a5a4bfdec925

Layout (YOLO format, 1 class: drone, all images 640x640):
- train/images + train/labels: 75,134 images
- test/images  + test/labels:   8,349 images

## Steps

1. Config: `data/seraphim.yaml` (already created) pointing at the snapshot:
   - path: the snapshot dir
   - train: train/images
   - val: test/images  (no separate val split; test is used as val)
   - nc: 1, names: ["drone"]

2. Train (host machine, not the Uno Q):
   ```bash
   cd training
   source ../venv/bin/activate   # or venv
   python train_yolo.py --data=../data/seraphim.yaml --epochs=10 --batch=16
   ```
   Large (~75k imgs) — expect a long run. Use --epochs small or a subset for a quick check.
   Change device="cuda" to "cpu" in train_yolo.py if no GPU.

3. Export:
   ```bash
   cd export
   python export_onnx.py --weights=../training/runs/detect/runs/detect/yolov8n-train/weights/best.pt --imgsz=640
   ```

4. Convert ONNX -> ncnn:
   ```bash
   cd ncnn
   python convert_ncnn.py --onnx=../export/yolov8n.onnx --param=yolov8n.param --bin=yolov8n.bin
   ```

## Notes

- License: CC BY 4.0 — cite `lgrzybowski/seraphim-drone-detection-dataset` (Seraphim Defence Systems, 2025) if publishing the model.
- mix of real photos, marketing/product images, and synthetic images — fine for detection but generalization to real aerial scenarios may be weak.
- Label format per .txt line: `<class_id> <xc> <yc> <w> <h>` (0-1 normalized).
