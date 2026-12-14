# Building drone-cam-viewer on Windows

The app is written in portable C (GTK3 + GStreamer 1.0) and builds unchanged on
Windows using **MSYS2** with the **mingw-w64** toolchain. The existing
`Makefile` already uses `pkg-config`, so it works in the MSYS2 shell as-is.

> **Note about the existing GStreamer install:** the `start_ms2106e_windows.cmd`
> script uses the *official MSVC* GStreamer runtime
> (`C:\Program Files\gstreamer\1.0\msvc_x86_64\...`). That build is not
> ABI-compatible with a mingw-w64-compiled GTK app. The app built below uses the
> GStreamer libraries installed via MSYS2 instead. They can coexist on the same
> machine; they just use different plugin/library directories.

---

## 1. Install MSYS2

Download and install MSYS2 from <https://www.msys2.org/>.

After installing, open the **MSYS2 UCRT64** shell (recommended) from the Start
menu. `$MINGW_PACKAGE_PREFIX` will already point to `mingw-w64-ucrt-x86_64`.

(You can also use the older **MINGW64** shell; the instructions are the same
because everything uses `$MINGW_PACKAGE_PREFIX`.)

## 2. Update MSYS2 and install dependencies

```sh
pacman -Syu
```

Close and reopen the shell if it tells you to, then:

```sh
pacman -S --needed $MINGW_PACKAGE_PREFIX-toolchain
pacman -S --needed \
  $MINGW_PACKAGE_PREFIX-gtk3 \
  $MINGW_PACKAGE_PREFIX-gstreamer \
  $MINGW_PACKAGE_PREFIX-gst-plugins-base \
  $MINGW_PACKAGE_PREFIX-gst-plugins-good \
  $MINGW_PACKAGE_PREFIX-gst-plugins-bad
```

- `gtk3` — the GUI toolkit.
- `gstreamer` — core library + `pkg-config` files.
- `gst-plugins-base` — `videoconvert`, `jpegdec`, etc.
- `gst-plugins-good` — `rtspsrc`, `rtpjpegdepay`, `gtksink`, `gtkglsink`.
- `gst-plugins-bad` — `d3d11videosink` (the sink the `.cmd` uses on Windows).

## 3. Build

```sh
cd app
make
```

This produces the executable. The MinGW `gcc` driver appends `.exe`
automatically, so the result is:

```
drone-cam-viewer.exe
```

(If your build produced `drone-cam-viewer` without an extension, just run
`./drone-cam-viewer` from the MSYS2 shell, or rename it to
`drone-cam-viewer.exe` to launch it from `cmd`/PowerShell.)

Force a clean rebuild:

```sh
make clean && make
```

## 4. Run

From the MSYS2 UCRT64 shell (so the GTK/GStreamer DLLs are on `PATH`):

```sh
./drone-cam-viewer.exe
```

From Windows `cmd`/PowerShell (outside MSYS2) you must add the MSYS2 bin
directory to `PATH` first, e.g.:

```bat
set PATH=C:\msys64\ucrt64\bin;%PATH%
drone-cam-viewer.exe
```

The app auto-detects installed video sinks at startup. On Windows you should see
`d3d11videosink`, `gtksink`, `gtkglsink`, `autovideosink`, etc. in the **Video
sink** drop-down. Select `d3d11videosink` to match the original `.cmd`
pipeline, or use `gtksink`/`gtkglsink` to render inside the window.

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
  `mingw-w64-...-ntldd` can help enumerate the full closure.

---

## File

| File                | Purpose                              |
|---------------------|--------------------------------------|
| `README-windows.md` | This Windows build guide            |
| `README.md`         | Linux build/run/test guide          |
| `main.c`            | Portable GTK3 + GStreamer source    |
| `Makefile`          | Cross-platform `pkg-config` build   |
