#!/bin/bash
# End-to-end YOLOv8n + ncnn pipeline for the Arduino Uno Q.
#
# Steps: collect photos / extract video frames -> train -> export ONNX
#        -> convert ncnn -> deploy (copy model to the board).
#
# Usage:
#   ./scripts/pipeline.sh --category my-object --src data/my-object --video-src data/my-object/videos \
#                         --epochs 50 --batch 16 --imgsz 640 --host <Uno Q> --deploy
#
# Skip steps with --step collect|videos|train|export|convert|deploy (run only one).
# All steps skip gracefully if their inputs are missing (with warnings).
set -euo pipefail

# ------------ defaults ------------
CATEGORY=""
SRC=""
VIDEO_SRC=""
OUT_DIR="data/images"
EPOCHS=100
BATCH=16
IMG_SZ=640
VAL_RATIO=0.2
STRIDE=30
HOST=""
DO_DEPLOY=0
STEP="all"

while [[ $# -gt 0 ]]; do
    case "$1" in
        --category)     CATEGORY="$2"; shift 2 ;;
        --src)          SRC="$2"; shift 2 ;;
        --video-src)    VIDEO_SRC="$2"; shift 2 ;;
        --out-dir)      OUT_DIR="$2"; shift 2 ;;
        --epochs)       EPOCHS="$2"; shift 2 ;;
        --batch)        BATCH="$2"; shift 2 ;;
        --imgsz)        IMG_SZ="$2"; shift 2 ;;
        --val-ratio)    VAL_RATIO="$2"; shift 2 ;;
        --stride)       STRIDE="$2"; shift 2 ;;
        --host)         HOST="$2"; shift 2 ;;
        --deploy)       DO_DEPLOY=1; shift 1 ;;
        --step)         STEP="$2"; shift 2 ;;
        -h|--help)      grep -E '^#' "$0" | cut -c2-; exit 0 ;;
        *)              echo "Unknown arg: $1"; exit 1 ;;
    esac
done

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
log() { echo "[$(date +%H:%M:%S)] $*"; }
warn() { echo "[WARN] $*" >&2; }
fail() { echo "[FAIL] $*" >&2; exit 1; }

if [[ -z "$CATEGORY" ]]; then
    fail "--category is required (e.g. --category drones)"
fi

step_run() { [[ "$STEP" == "all" || "$STEP" == "$1" ]]; }

# ------------ 1. collect photos ------------
step_collect() {
    step_run collect || return 0
    [[ -n "$SRC" && -d "$SRC" ]] || { warn "collect: --src not set/folder missing, skipping"; return 0; }
    log "Collecting photos from $SRC (category: $CATEGORY)"
    cd "$ROOT/data"
    python3 collect_dataset.py --src="$SRC" --out="$OUT_DIR" --val-ratio="$VAL_RATIO"
}

# ------------ 2. extract video frames ------------
step_videos() {
    step_run videos || return 0
    [[ -n "$VIDEO_SRC" && -d "$VIDEO_SRC" ]] || { warn "videos: --video-src not set/folder missing, skipping"; return 0; }
    log "Extracting frames from videos in $VIDEO_SRC (category: $CATEGORY)"
    cd "$ROOT/data"
    python3 split_video.py --videos="$VIDEO_SRC" --category="$CATEGORY" --out="$OUT_DIR" \
        --stride="$STRIDE" --max=0 --val-ratio="$VAL_RATIO"
}

# ------------ 3. annotation sanity check ------------
step_annotate() {
    step_run annotate || return 0
    log "Annotation: labels are NOT auto-generated."
    log "  Annotate frames in $OUT_DIR/{train,val}/$CATEGORY/ with a YOLO-style tool."
    log "  Output: $OUT_DIR/labels/{train,val}/$CATEGORY/*.txt"
    log "  Line format: <class_id> <xc> <yc> <w> <h>  (0-1 normalized)"
    log "  class_id must match the order in dataset.yaml (nc + names)."
    read -r -p "  Annotations done? (y/N): " ans
    [[ "$ans" == "y" || "$ans" == "Y" ]] || fail "Annotation not confirmed; aborting"
}

# ------------ 4. train ------------
step_train() {
    step_run train || return 0
    log "Training YOLOv8n (category: $CATEGORY)"
    cd "$ROOT/training"
    python3 train_yolo.py --data="$ROOT/data/dataset.yaml" \
        --epochs="$EPOCHS" --batch="$BATCH" --imgsz="$IMG_SZ"
}

# ------------ 5. export ONNX ------------
step_export() {
    step_run export || return 0
    MODEL="$ROOT/training/runs/detect/yolov8n-train/weights/best.pt"
    [[ -f "$MODEL" ]] || fail "export: best.pt missing (train first)"
    log "Exporting ONNX (imgsz $IMG_SZ)"
    cd "$ROOT/export"
    python3 export_onnx.py --weights="$MODEL" --imgsz="$IMG_SZ"
}

# ------------ 6. convert ONNX -> ncnn ------------
step_convert() {
    step_run convert || return 0
    ONNX="$ROOT/export/yolov8n.onnx"
    [[ -f "$ONNX" ]] || fail "convert: ONNX missing (export step first)"
    log "Converting ONNX -> ncnn .param/.bin"
    cd "$ROOT/ncnn"
    python3 convert_ncnn.py --onnx="$ONNX" --param="yolov8n.param" --bin="yolov8n.bin"
}

# ------------ 7. deploy / copy to board ------------
step_deploy() {
    step_run deploy || return 0
    [[ "$DO_DEPLOY" -eq 1 && -n "$HOST" ]] || { warn "deploy: --deploy/--host not set, skipping (model stays local)"; return 0; }
    log "Deploying yolov8n.param/.bin to $HOST"
    scp "$ROOT/ncnn/yolov8n.param" "$ROOT/ncnn/yolov8n.bin" "$HOST:~/models/" && log "Copied model to $HOST:~/models/"
    log "Board steps (see deploy/README.md):"
    log "  1. Build/run deploy/detect.cpp with the ncnn runtime on the board"
    log "  2. Run ./detect model.param model.bin input.jpg"
}

# ------------ orchestrator ------------
step_collect
step_videos
step_annotate
step_train
step_export
step_convert
step_deploy

log "Done.  Model: $ROOT/ncnn/yolov8n.param + $ROOT/ncnn/yolov8n.bin"
log "To deploy on the Uno Q: see $ROOT/deploy/README.md"
