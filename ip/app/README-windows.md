# Building drone-cam-viewer on Windows (10 / 11)

The app is portable C++ (GTK3 + GStreamer 1.0). On Windows it builds with
**MSYS2** and the **mingw-w64** toolchain. Two ways to get going:

1. **Automatic (recommended):** run `run.cmd` — it locates MSYS2, installs any
   missing packages, builds if needed, and launches `drone-cam-viewer.exe`.
2. **Manual:** build in the MSYS2 shell (steps below).

> **Note about the existing GStreamer install:** `start_ms2106e_windows.cmd`
> uses the *official MSVC* GStreamer runtime
> (`C:\Program Files\gstreamer\1.0\msvc_x86_64\...`). That build is not
> ABI-compatible with a mingw-w64-compiled GTK app. This app uses the
> GStreamer libraries installed via MSYS2 instead. They can coexist on the same
> machine; they just use different plugin/library directories.

---

## 1. Install MSYS2 (one-time)

Download and install MSYS2 from <https://www.msys2.org/>.

After installing, open the **MSYS2 UCRT64** shell once from the Start menu so
the mingw environment is created. (You can also use the older **MINGW64**
shell; both are detected automatically.)

`run.cmd` / `deps.cmd` search these locations for MSYS2:

```
C:\msys64   D:\msys64   %ProgramFiles%\msys64   %LOCALAPPDATA%\msys64
```

If yours is somewhere else, set the `MSYS2_ROOT` environment variable to its
install folder first.

## 2. Automatic setup + run

From `cmd` (or double-click):

```bat
cd app
run.cmd
```

`run.cmd` runs `deps.cmd`, which installs (via MSYS2 `pacman`, idempotently):

- `mingw-w64-…-toolchain` (gcc/g++), `mingw-w64-…-pkgconf` (pkg-config), `make`
- `mingw-w64-…-gtk3`
- `mingw-w64-…-gstreamer`
- `mingw-w64-…-gst-plugins-base`, `-gst-plugins-good`, `-gst-plugins-bad`

…then builds `drone-cam-viewer.exe` if missing and launches it with the MSYS2
DLL directories on `PATH`.

## 3. Manual setup

In the **MSYS2 UCRT64** shell:

```sh
pacman -Syu
pacman -S --needed \
  $MINGW_PACKAGE_PREFIX-toolchain \
  $MINGW_PACKAGE_PREFIX-pkgconf \
  make \
  $MINGW_PACKAGE_PREFIX-gtk3 \
  $MINGW_PACKAGE_PREFIX-gstreamer \
  $MINGW_PACKAGE_PREFIX-gst-plugins-base \
  $MINGW_PACKAGE_PREFIX-gst-plugins-good \
  $MINGW_PACKAGE_PREFIX-gst-plugins-bad
```

- `toolchain` — gcc/g++ compiler.
- `pkgconf` — provides `pkg-config` (used by the `Makefile`).
- `make` — build driver.
- `gtk3` — the GUI toolkit.
- `gstreamer` — core library.
- `gst-plugins-base` — `videoconvert`, `jpegdec`, etc.
- `gst-plugins-good` — `rtspsrc`, `rtpjpegdepay`, `autovideosink`, etc.
- `gst-plugins-bad` — `d3d11videosink` (the sink the `.cmd` uses on Windows).

Build:

```sh
cd app
make
```

This produces `drone-cam-viewer.exe` (the `Makefile` appends `.exe` and links
with `-mwindows` on Windows, so it launches as a normal GUI app with no console
window).

Force a clean rebuild:

```sh
make clean && make
```

## 4. Run

From the MSYS2 UCRT64 shell (so the GTK/GStreamer DLLs are on `PATH`):

```sh
./drone-cam-viewer.exe
```

From Windows `cmd`/PowerShell:

```bat
run.cmd
```

The app auto-detects installed video sinks at startup. On Windows you should see
`d3d11videosink`, `gtksink`, `gtkglsink`, `autovideosink`, etc. in the **Video
sink** drop-down. Select `d3d11videosink` to match the original `.cmd` pipeline,
or use `gtksink`/`gtkglsink` to render inside the window.

## 5. Test it works

Same checks as on Linux, using the MSYS2 tools:

```sh
ping -c 3 192.168.66.49
```

Decode a few seconds headlessly (replaces the sink with `fakesink`):

```sh
gst-launch-1.0 rtspsrc location=rtsp://192.168.66.49:8554/cam \
  protocols=tcp latency=100 drop-on-latency=true buffer-mode=auto \
  ! rtpjpegdepay \
  ! queue max-size-buffers=1 max-size-bytes=0 max-size-time=0 leaky=downstream \
  ! jpegdec ! videoconvert ! fakesink sync=false
```

Then run the GUI and click **Start**.

## 6. Distributing a standalone .exe (optional)

The `.exe` depends on many mingw/GTK/GStreamer DLLs, so it won't run on a
machine without MSYS2 unless you bundle them. Two common options:

- **Run inside MSYS2** (simplest for your own use).
- **Bundle the DLLs.** List them with `ldd drone-cam-viewer.exe`, copy the
  referenced DLLs next to the `.exe`, and set `GST_PLUGIN_PATH` to the GStreamer
  plugin directory (e.g. `C:\msys64\ucrt64\lib\gstreamer-1.0`). Tools like
  `mingw-w64-…-ntldd` can help enumerate the full closure.

---

## Files

| File                | Purpose                                          |
|---------------------|--------------------------------------------------|
| `run.cmd`           | Windows launcher (install deps + build + launch) |
| `deps.cmd`          | Install dependencies via MSYS2 pacman            |
| `README-windows.md` | This Windows build guide                         |
| `src/*.cpp`, `src/*.h` | Portable C++ sources                           |
| `Makefile`          | Cross-platform `pkg-config` build (adds `.exe`/`-mwindows` on Windows) |
