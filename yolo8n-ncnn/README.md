# YOLOv8n + ncnn — Arduino Uno Q (4 GB RAM, 32 GB eMMC)

Boilerplate for training YOLOv8n (nano) and deploying it as a small ncnn
model on an Arduino Uno Q.


## One-command pipeline (scripts/pipeline.sh)

`yolo8n-ncnn/scripts/pipeline.sh` runs the whole flow step by step:

1. **collect**  photos from a category folder (`collect_dataset.py`)
2. **videos**   extract frames from raw videos (`split_video.py`)
3. **annotate** prompt + sanity check (labels must be manual — tool-dependent)
4. **train**    YOLOv8n fine-tune (`training/train_yolo.py`)
5. **export**   trained model → ONNX (`export/export_onnx.py`)
6. **convert**  ONNX → ncnn `.param/.bin` (`ncnn/convert_ncnn.py`)
7. **deploy**   copy model to the Uno Q over SSH (`--host user@uno-q --deploy`)

```bash
cd yolo8n-ncnn
./scripts/pipeline.sh --category drones --src ../data/drones --video-src data/drones --epochs 20 --batch 16 --imgsz 640 --host uno-q --deploy
```

Skip a single step: `--step collect` (or `videos|annotate|train|export|convert|deploy`).

Every step logs what it is doing and aborts if its input is missing.
Annotation is the one manual gate — the script will stop and ask you to confirm.

## Python version required

- **Python 3.11+** (3.14 verified; tested with `3.14.10`)
- Use an `venv` or a dedicated `conda` env for training/export on the host.

```bash
cd yolo8n-ncnn
python3 -m venv venv
source venv/bin/activate
pip install -r requirements.txt
```

Only the host side needs Python 3 — the Uno Q runs native binaries (C++/ncnn), not Python.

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
- **Newly produced weights** (`runs/detect/runs/detect/yolov8n-train/weights/best.pt`):
  three scripts in `scripts/` reuse the same trained weights on photos,
  video and the webcam. Run them inside the `.venv`:

  ```bash
  # photo
  venv/bin/python3 scripts/test_photo.py --image drone.jpg
  # video
  venv/bin/python3 scripts/test_video.py --video my_video.mp4
  # webcam (press q to quit)
  venv/bin/python3 scripts/test_webcam.py --camera 0
  ```

  All three accept `--weights <path>` (default: `runs/.../weights/best.pt`),
  `--conf <threshold>` and `--out <path>` where applicable. Photo detection
  prints the detections (class, confidence, box) and saves an annotated
  image; video detection writes a box-drawn mp4; webcam shows a live window.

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

## How to create a custom dataset to detect new object categories on video

### Where to store new categories

- Put new category photos/videos in `yolo8n-ncnn/data/{category}/`
  e.g. `yolo8n-ncnn/data/drones/`, `yolo8n-ncnn/data/my-object/`.
- Do NOT dump raw photos/videos into the root `data/images/train` folder —
  category folders keep each object clean and easier to split/annotate.
- Keep the raw videos (`data/{category}/*.mp4`) as reference; the extracted
  frames live in the train/val split.

### Image datasets (photos)

```bash
cd yolo8n-ncnn/data
python collect_dataset.py --src=drones --out=images --val-ratio=0.2
```

- Result: `images/train/drones/*.jpg` + `images/val/drones/*.jpg`
- Labels: `labels/train/drones/*.txt` + `labels/val/drones/*.txt`

### Video datasets (motion / sequence)

1. Store videos in `data/{category}/*.mp4` (one file per take/clip).
2. Extract frames:

```bash
cd yolo8n-ncnn/data
python split_video.py --videos=drones --category=drones --out=images --stride=30 --max=0 --val-ratio=0.15
```

- Result: `images/train/drones/*.jpg` + `images/val/drones/*.jpg`
- `--stride` keeps every Nth frame (30 at 30 fps = 1 frame/sec). Increase it
  for long videos; `--max` caps the total count (0 = unlimited).
- Val split: 15% of frames, seeded 42 — same split across the whole dataset.

### Dataset layout on disk

```
data/
├── {category}/
│   ├── clip1.mp4             # raw videos (source)
│   └── clip2.mp4             # keep raw videos for reference
├── images/train/{category}/*.jpg
├── images/val/{category}/*.jpg
├── labels/train/{category}/*.txt
├── labels/val/{category}/*.txt
└── dataset.yaml
```

### dataset.yaml with new category

```yaml
train: images/train
val: images/val
nc: 3              # your classes only (not 80)
names: ["class1", "class2", "drones"]
```

### Label format (YOLO)

Per `.txt`: `<class_id> <x_center> <y_center> <w> <h>` — 0–1 normalized.
Example (2 objects in one frame):

```
2 0.50 0.40 0.30 0.20
0 0.70 0.60 0.15 0.12
```

### Annotation tool

- **LabelMe** / **CVAT** / **Roboflow**: draw boxes, save as YOLO `.txt`.
- For video, annotate each extracted frame (train/val split already done).
- Make sure no near-duplicate frames end up in both train and val.

### Photos + video together

- Photos: `collect_dataset.py` (see "How to collect a dataset from custom photos" above).
- Video: `split_video.py` (this section).
- Both end in the same `train/val` + `labels/{train,val}/*.txt` layout.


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
