# drone-cam-viewer

A GTK3 + GStreamer desktop GUI for the MediaMTX / MS2106E IP camera stream.

It wraps the exact same pipeline that `start_ms2106e_windows.cmd` runs, exposes
every tunable in that command as a GUI control (pre-filled with the `.cmd`
defaults), and lets you switch the video sink to something else — embedded
GtkSink, embedded GtkGLSink, autovideosink, Xv, X11, OpenGL, Wayland,
Direct3D11 (Windows only), or a fake sink for testing.

---

## 1. Prerequisites

> **Automatic:** `./run.sh` (or `make run`) checks for all of these before the
> app launches and installs anything missing via your package manager
> (`pacman`, `apt`, or `dnf`), using `sudo`/`pkexec`. The lists below are for
> manual installation.

Arch Linux:

```sh
sudo pacman -S gtk3 gstreamer gst-plugins-base gst-plugins-good gst-plugins-bad
```

Debian/Ubuntu:

```sh
sudo apt install libgtk-3-dev \
  libgstreamer1.0-dev gstreamer1.0-plugins-base gstreamer1.0-plugins-good \
  gstreamer1.0-plugins-bad gstreamer1.0-tools
```

Windows (native build not covered here — this GUI targets Linux; on Windows the
`.cmd` file still uses `gst-launch-1.0` with `d3d11videosink`).

---

## 2. Build

```sh
cd app
make
```

This produces the `drone-cam-viewer` binary in the same directory.

Clean rebuild:

```sh
make clean && make
```

---

## 3. Start

```sh
cd app
./run.sh
```

`run.sh` verifies and auto-installs any missing dependencies on first launch,
builds the binary if needed, then starts the app. (You can still run
`./drone-cam-viewer` directly if you've already installed the prerequisites.)

The window opens with the `.cmd` defaults already filled in:

- Host: `192.168.66.49`
- Port: `8554`
- Stream path: `cam`
- Transport: `UDP` (the `.cmd` default)
- Latency: `100 ms`
- Drop-on-latency: on
- Buffer mode: `auto`
- Queue: `max-size-buffers=1`, `max-size-bytes=0`, `max-size-time=0`,
  `leaky=downstream`
- Video sink: `GtkSink` (embedded) on Linux
- Sync to clock: off (low-latency)

Click **Start** to connect, **Stop** to disconnect.

**Record** starts recording the stream to a temporary file (an independent
`rtspsrc -> rtpjpegdepay -> queue -> avimux -> filesink` pipeline that writes
MJPEG straight to AVI, no re-encoding). Click it again (or **Save...**) to
stop. **Save...** opens a file dialog, prompts for a filename, and copies the
recording there. Recording uses the same host/port/path/transport settings as
the live view.

> The default is `UDP` to match `start_ms2106e_windows.cmd`. If the camera is
> on a different subnet and the stream stutters or drops packets, switch to
> **TCP** — that is what `../play.sh` and `../README.md` recommend.

---

## 4. Test it works

### 4.1 Quick sanity check — is the camera reachable?

```sh
ping -c 3 192.168.66.49
```

### 4.2 Verify the stream describes and decodes (no GUI)

```sh
ffprobe -rtsp_transport tcp rtsp://192.168.66.49:8554/cam
```

Expect: `mjpeg`, `640x480`, `25 fps`.

Decode a few seconds headlessly:

```sh
timeout 10 ffmpeg -rtsp_transport tcp \
  -i rtsp://192.168.66.49:8554/cam -t 4 -an -f null -
```

### 4.3 Test the exact GStreamer pipeline the GUI builds

Replace the sink with `fakesink` so it runs headlessly. The GUI builds this same
chain (with your chosen sink on the end):

```sh
gst-launch-1.0 rtspsrc location=rtsp://192.168.66.49:8554/cam \
  protocols=udp latency=100 drop-on-latency=true buffer-mode=auto \
  ! rtpjpegdepay \
  ! queue max-size-buffers=1 max-size-bytes=0 max-size-time=0 leaky=downstream \
  ! jpegdec ! videoconvert ! fakesink sync=false
```

If it keeps running with no errors, the pipeline is valid and the stream is
live. (Press Ctrl+C to stop.)

To confirm frames are actually being rendered, swap in a reporting sink:

```sh
gst-launch-1.0 rtspsrc location=rtsp://192.168.66.49:8554/cam \
  protocols=tcp latency=100 drop-on-latency=true buffer-mode=auto \
  ! rtpjpegdepay \
  ! queue max-size-buffers=1 leaky=downstream \
  ! jpegdec ! videoconvert \
  ! fpsdisplaysink text-overlay=false video-sink=fakesink sync=false
```

### 4.4 Test with the GUI

1. `./drone-cam-viewer`
2. Leave defaults, click **Start**.
3. The video should appear in the left pane (embedded `GtkSink`).
4. Change the **Video sink** dropdown to `GtkGLSink`, `Auto`, `Xv`, `Wayland`,
   etc., then **Start** again to compare.
5. Click **Copy gst-launch command** and paste it into a terminal to confirm it
   matches what the GUI is running.

### 4.5 Test the GUI connects without clicking (auto-start hook)

For scripts/CI, set `DCV_AUTOSTART=1` and the app connects ~1 second after
launch:

```sh
DCV_AUTOSTART=1 ./drone-cam-viewer
```

Combine with a timeout and a headless-friendly backend if you only want to
verify the connection is made:

```sh
DCV_AUTOSTART=1 GDK_BACKEND=x11 timeout 10 ./drone-cam-viewer
# exit 124 (killed by timeout) means it connected and kept playing without error
```

### 4.6 Test without a display (pipeline logic only)

The GUI itself needs a display, but the pipeline can be validated headlessly
using the `fakesink` command in section 4.3.

---

## 5. Defaults (mirror the `.cmd` file)

| Control             | `.cmd` value          | GStreamer property            |
|---------------------|-----------------------|-------------------------------|
| Host (PI_IP)        | `192.168.66.49`       | `rtspsrc location` host       |
| Port                | `8554`                | `rtspsrc location` port       |
| Stream path         | `cam`                 | `rtspsrc location` path       |
| RTSP transport      | `udp`                 | `rtspsrc protocols`           |
| Latency             | `100`                 | `rtspsrc latency`             |
| Drop on latency     | `true`                | `rtspsrc drop-on-latency`     |
| Buffer mode         | `auto`                | `rtspsrc buffer-mode`         |
| max-size-buffers    | `1`                   | `queue max-size-buffers`      |
| max-size-bytes      | `0`                   | `queue max-size-bytes`        |
| max-size-time       | `0`                   | `queue max-size-time`         |
| leaky               | `downstream`          | `queue leaky`                 |
| Video sink          | `d3d11videosink`*     | sink element                  |
| Sync to clock       | `false`               | sink `sync`                   |

\* `d3d11videosink` only exists on Windows, so on Linux the app defaults to the
embedded **GtkSink** and lists whatever other sinks are installed.

\*\* Matches the Windows `.cmd` (`protocols=udp`). `tcp` is also selectable in
the drop-down and is recommended when the camera is on another subnet.

---

## 6. How the GUI maps to the command

For example, with the defaults selected, the GUI runs the equivalent of:

```
gst-launch-1.0 -q rtspsrc location=rtsp://192.168.66.49:8554/cam \
  protocols=udp latency=100 drop-on-latency=true buffer-mode=auto \
  ! rtpjpegdepay \
  ! queue max-size-buffers=1 max-size-bytes=0 max-size-time=0 leaky=downstream \
  ! jpegdec ! videoconvert \
  ! capsfilter caps=video/x-raw,format=BGRx \
  ! gtksink sync=false
```

(`capsfilter` is added only for the software `GtkSink`; `GtkGLSink` gets
`glupload ! glcolorconvert` instead; external sinks link `videoconvert`
straight to the sink.)

---

## 7. Files

Source files live in `src/`; the build files and binary stay in `app/`.

| File                  | Purpose                                       |
|-----------------------|-----------------------------------------------|
| `src/main.cpp`        | Entry point                                   |
| `src/App.h`/`.cpp`    | Controller wiring UI, view pipeline, recorder |
| `src/MainWindow.*`    | GTK UI (settings panel, video area, status)   |
| `src/VideoPipeline.*` | Live-view GStreamer pipeline                  |
| `src/GstRecorder.*`   | Recording pipeline + save-to-file             |
| `src/Settings.*`      | Settings model and defaults                   |
| `src/gst_helpers.h`   | Shared GStreamer helpers                      |
| `Makefile`            | Build script                                  |
| `drone-cam-viewer`    | Built binary (after `make`)                   |
| `README.md`           | This file                                     |
