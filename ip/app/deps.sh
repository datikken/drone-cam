#!/usr/bin/env bash
# ---------------------------------------------------------------------------
# deps.sh — verify and (optionally) install drone-cam-viewer dependencies.
#
# Usage:
#   ./deps.sh              check only; exit 0 = all present, 1 = missing
#   ./deps.sh --install    install anything missing (requires sudo/pkexec)
#   ./deps.sh --verbose    print what is being checked
# ---------------------------------------------------------------------------
set -uo pipefail

VERBOSE=0
INSTALL=0
for arg in "$@"; do
    case "$arg" in
        --install) INSTALL=1 ;;
        --verbose|-v) VERBOSE=1 ;;
    esac
done

info() { [ "$VERBOSE" -eq 1 ] && echo "deps: $*" >&2; }

# GStreamer elements required for the live view and the recorder.
REQUIRED_ELEMENTS="rtpjpegdepay jpegdec videoconvert avimux filesink autovideosink"

# Package names, keyed by package manager.
PKG_MANAGER=""
GTK_PKG=""
GST_PKG=""
PLUGINS_PKG=""

detect_pkg_manager() {
    if command -v pacman >/dev/null 2>&1; then
        PKG_MANAGER="pacman"
        GTK_PKG="gtk3"
        GST_PKG="gstreamer"
        PLUGINS_PKG="gst-plugins-base gst-plugins-good gst-plugins-bad gst-plugin-gtk"
    elif command -v apt-get >/dev/null 2>&1; then
        PKG_MANAGER="apt"
        GTK_PKG="libgtk-3-0"
        GST_PKG="gstreamer1.0-tools"
        PLUGINS_PKG="gstreamer1.0-plugins-base gstreamer1.0-plugins-good gstreamer1.0-plugins-bad gstreamer1.0-gtk3"
    elif command -v dnf >/dev/null 2>&1; then
        PKG_MANAGER="dnf"
        GTK_PKG="gtk3"
        GST_PKG="gstreamer1"
        PLUGINS_PKG="gstreamer1-plugins-base gstreamer1-plugins-good gstreamer1-plugins-bad-free"
    fi
}

have_gtk() {
    if command -v ldconfig >/dev/null 2>&1 && ldconfig -p 2>/dev/null | grep -q 'libgtk-3\.so'; then
        return 0
    fi
    for lib in /usr/lib/libgtk-3.so.0 /usr/lib64/libgtk-3.so.0 /usr/lib/x86_64-linux-gnu/libgtk-3.so.0; do
        [ -e "$lib" ] && return 0
    done
    return 1
}

have_gst_tools() { command -v gst-inspect-1.0 >/dev/null 2>&1; }

element_ok() { gst-inspect-1.0 "$1" >/dev/null 2>&1; }

collect_missing() {
    MISSING_PKGS=""

    if ! have_gtk; then
        info "missing: GTK3 runtime"
        MISSING_PKGS="$MISSING_PKGS $GTK_PKG"
    fi

    if ! have_gst_tools; then
        info "missing: GStreamer tools"
        MISSING_PKGS="$MISSING_PKGS $GST_PKG"
    fi

    local need_plugins=0
    if have_gst_tools; then
        for el in $REQUIRED_ELEMENTS; do
            if ! element_ok "$el"; then
                info "missing GStreamer element: $el"
                need_plugins=1
            fi
        done
    else
        need_plugins=1
    fi

    if [ "$need_plugins" -eq 1 ]; then
        MISSING_PKGS="$MISSING_PKGS $PLUGINS_PKG"
    fi

    # shellcheck disable=SC2086
    MISSING_PKGS="$(echo $MISSING_PKGS | xargs)"
}

install_packages() {
    local pkgs="$1"
    [ -z "$pkgs" ] && return 0

    echo "Installing missing dependencies: $pkgs" >&2

    local rc=1
    case "$PKG_MANAGER" in
        pacman)
            if sudo -n true 2>/dev/null; then
                sudo pacman -S --needed --noconfirm $pkgs >/dev/null 2>&1; rc=$?
            elif command -v pkexec >/dev/null 2>&1; then
                pkexec pacman -S --needed --noconfirm $pkgs; rc=$?
            fi
            ;;
        apt)
            if sudo -n true 2>/dev/null; then
                sudo apt-get install -y $pkgs >/dev/null 2>&1; rc=$?
            elif command -v pkexec >/dev/null 2>&1; then
                pkexec apt-get install -y $pkgs; rc=$?
            fi
            ;;
        dnf)
            if sudo -n true 2>/dev/null; then
                sudo dnf install -y $pkgs >/dev/null 2>&1; rc=$?
            elif command -v pkexec >/dev/null 2>&1; then
                pkexec dnf install -y $pkgs; rc=$?
            fi
            ;;
    esac

    if [ "$rc" -ne 0 ]; then
        echo "Failed to install: $pkgs" >&2
        echo "Please install them manually — see README.md for the package list." >&2
    fi
    return $rc
}

main() {
    detect_pkg_manager
    if [ -z "$PKG_MANAGER" ]; then
        echo "deps: no supported package manager found (pacman/apt/dnf)." >&2
        exit 1
    fi

    collect_missing

    if [ -z "$MISSING_PKGS" ]; then
        info "all dependencies present"
        exit 0
    fi

    if [ "$INSTALL" -eq 1 ]; then
        install_packages "$MISSING_PKGS" || exit 1

        # Re-check now that the install has completed.
        collect_missing
        if [ -n "$MISSING_PKGS" ]; then
            echo "deps: still missing after install: $MISSING_PKGS" >&2
            exit 1
        fi
        info "dependencies installed successfully"
        exit 0
    fi

    echo "deps: missing packages: $MISSING_PKGS" >&2
    exit 1
}

main "$@"
