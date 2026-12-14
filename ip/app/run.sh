#!/usr/bin/env bash
# ---------------------------------------------------------------------------
# run.sh — launcher for drone-cam-viewer.
#
#   ./run.sh [args...]
#
# 1. Builds the binary if it is missing.
# 2. Verifies GTK3 + GStreamer + required GStreamer elements, installing any
#    missing packages (silently when possible) before the app first launches.
# 3. Launches the application, forwarding any extra arguments.
# ---------------------------------------------------------------------------
set -uo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BINARY="$SCRIPT_DIR/drone-cam-viewer"
DEPS="$SCRIPT_DIR/deps.sh"

# 1. Build if the binary has not been produced yet.
if [ ! -x "$BINARY" ]; then
    echo "drone-cam-viewer binary not found — building..."
    if ! make -C "$SCRIPT_DIR"; then
        echo "Build failed." >&2
        exit 1
    fi
fi

# 2. Ensure dependencies are present (installs silently if anything is missing).
if ! "$DEPS" --install; then
    echo ""
    echo "Could not verify/install the required dependencies."
    echo "See $SCRIPT_DIR/README.md for the package list and manual install steps."
    exit 1
fi

# 3. Launch the application.
exec "$BINARY" "$@"
