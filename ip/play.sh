#!/usr/bin/env bash
# MS2106E low latency stream from PI
# Usage: play.sh [PI_IP]
set -euo pipefail

PI_IP="${1:-192.168.66.49}"

# Check for gst-launch-1.0
if ! command -v gst-launch-1.0 >/dev/null 2>&1; then
  echo "Could not find gst-launch-1.0"
  echo "Install GStreamer from your package manager (gstreamer1.0-tools)"
  exit 1
fi

echo "MS2106E low latency stream from $PI_IP"
echo "Close this window or press Ctrl+C to exit."

gst-launch-1.0 \
  rtspsrc location="rtsp://$PI_IP:8554/cam" protocols=udp latency=100 drop-on-latency=true buffer-mode=auto \
  ! rtpjpegdepay \
  ! queue max-size-buffers=1 max-size-bytes=0 max-size-time=0 leaky=downstream \
  ! jpegdec \
  ! videoconvert \
  ! autovideosink sync=false

EXIT_CODE=$?
if [ $EXIT_CODE -ne 0 ]; then
  echo ""
  echo "Playback failed. Verify the IP address, network, ports and autovideosink plugin."
  exit $EXIT_CODE
fi
