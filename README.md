# YOLOv8n + ncnn — Arduino Uno Q (4 GB RAM, 32 GB eMMC)

Boilerplate for training YOLOv8n (nano) and deploying it as a small ncnn
model on an Arduino Uno Q.

## Key points

- **Training is done on a host machine** (GPU or CPU), NOT on the Arduino Uno Q.
  The Uno Q is an inference device: 4 GB LPDDR4 + 32 GB eMMC, CPU-only.
- **ncnn** is a small CPU/mobile inference runtime — ideal for the board.
  Model size: ~6 MB ONNX → ~10–20 MB `.param` + `.bin`. Well under the eMMC budget.
- **Real-time video at 30 FPS is borderline** on the Uno Q. Use 320–640 px
  and one image at a time; a lower-res stream is safer for FPS.
- YOLOv8 has a custom head — the stock ncnn ONNX converter may not parse the
  export directly. Expect to hand-build or extend the ncnn conversion path
  (see `ncnn/convert_ncnn.py`).
- Run/deploy: model + ncnn binary on the board, camera/test image as input,
  decode boxes and print predictions.

## How to train

```bash
cd training
pip install -r ../requirements.txt
python train_yolo.py --data=data/dataset.yaml --epochs=100 --batch=16
# output: runs/detect/yolov8n-train/weights/best.pt
```

(uses ultralytics to fine-tune the stock `yolov8n` pretrained weights.
Change `device="cuda"` to `"cpu"` if you have no GPU.)

## How to export (ONNX)

```bash
cd export
python export_onnx.py --weights=training/runs/detect/yolov8n-train/weights/best.pt --imgsz=640
```

## How to convert (ONNX → ncnn)

Requires the ncnn repo (cloned or built). Then:

```bash
cd ncnn
python convert_ncnn.py --onnx=export/yolov8n.onnx --param=yolov8n.param --bin=yolov8n.bin
```

See `ncnn/convert_ncnn.py` for the expected script invocation.

## How to deploy / run (Arduino Uno Q)

1. Cross-compile ncnn for the Uno Q's ARM target, or install a prebuilt ncnn.
2. Copy `deploy/detect.cpp` (or a Python/ncnn wrapper), `deploy/detect.sh`,
   `yolov8n.param` and `yolov8n.bin` onto the board.
3. Build and run:

   ```bash
   ./detect yolov8n.param yolov8n.bin input.jpg
   ```

4. Fill in the preprocess/decode logic in `deploy/detect.cpp` (input size,
   normalization, sigmoid/decode) to match your exact ONNX/ncnn graph.

See `deploy/README.md` for details.

## How to test

- **Host-side**: after training/export, run the stock ultralytics model on
  your val set (`train_yolo.py` prints metrics; use
  `yolo val data=data/dataset.yaml weights=best.pt`).
- **On-board**: run `deploy/detect.sh` against a held-out test image; print
  bounding boxes and compare with ground truth.
- **On-board perf**: measure inference time on a single frame, then check
  the FPS you get with a lower-res stream.

## Dataset format

YOLO-style layout:

```
data/
├── images/train/*.jpg          # unannotated pictures
├── images/val/*.jpg
├── labels/train/*.txt          # per-image YOLO label file
├── labels/val/*.txt
└── dataset.yaml                # nc, names, train/val paths
```

Each `.txt` label line:

```
<class_id> <x_center> <y_center> <w> <h>   # all 0-1 normalized to image size
```

`data/dataset.yaml` example:

```yaml
train: images/train
val: images/val
nc: 2
names: ["class1", "class2"]
```

## How to collect a dataset from custom photos

```bash
cd data
python collect_dataset.py --src=/path/to/your/photos --out=images --val-ratio=0.2
```

This arranges pictures into `images/train` and `images/val` (80/20 split,
seed 42). Labels are NOT automatic — you must annotate with a YOLO-style
tool (LabelMe, CVAT, Roboflow, or your own) producing `labels/{train,val}/*.txt`
with the normalized `<class_id> <xc> <yc> <w> <h>` format.

Tips:
- Keep photos consistent (same viewpoint, lighting, object size/orientation).
- Add a few class variants so the model learns rather than overfits.
- Keep train/val split by class and ensure no near-duplicate photos in both.
- Validate the label file format by loading one sample with ultralytics before
  training (`YOLO("yolov8n.pt").predict(...)` on your val set).

## Size budget (32 GB eMMC)

- YOLOv8n weights (ONNX): ~6 MB
- ncnn `.param` + `.bin`: ~10–20 MB
- ncnn runtime + binary: ~10 MB
- Sample images / test data: tens of MB
Total well under 100 MB — plenty of headroom.

## Notes / limitations

- Do NOT train on the Uno Q.
- YOLOv8's custom head may break the stock ncnn converter — hand-build
  or extend `ncnn/convert_ncnn.py` if conversion fails.
- 4 GB RAM is fine for inference; real-time 30 FPS is borderline.
