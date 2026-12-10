#!/usr/bin/env bash
# Play the drone IP camera stream (RTSP preferred).
# Stream: rtsp://192.168.66.49:8554/cam  (MJPEG 640x480 @ 25fps)
set -euo pipefail

HOST="${CAM_HOST:-192.168.66.49}"
PORT="${CAM_RTSP_PORT:-8554}"
PATH_NAME="${CAM_PATH:-cam}"

URL="rtsp://${HOST}:${PORT}/${PATH_NAME}"

# TCP transport is more reliable than UDP across subnets/gateways.
if command -v mpv >/dev/null 2>&1; then
  exec mpv --rtsp-transport=tcp --really-quiet "$URL"
elif command -v ffplay >/dev/null 2>&1; then
  exec ffplay -rtsp_transport tcp -fflags nobuffer -flags low_delay -framedrop "$URL"
else
  echo "No player found (need mpv or ffplay)" >&2
  exit 1
fi
