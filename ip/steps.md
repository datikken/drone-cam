# How the camera stream was found and configured

Goal: play the IP camera at `192.168.66.49` over RTSP.

Result:

```
rtsp://192.168.66.49:8554/cam   # MJPEG 640x480 @ 25 fps, yuvj422p
```

Every step below shows the command that was run, why it was run, and what it returned.

---

## Step 1 — Check if the camera serves anything over plain HTTP

```sh
curl -s --max-time 5 -I http://192.168.66.49/
curl -s --max-time 5 http://192.168.66.49/
```

- **Why:** most IP cameras have a web UI on port 80 that reveals the brand and stream paths.
- **Result:** empty / no response. HTTP port 80 was not serving.

---

## Step 2 — Inspect the local network setup

```sh
ip addr show | grep -E "inet |^[0-9]"
ip route
```

- **Why:** understand how this machine reaches the camera. The camera is on `192.168.66.x` while this machine is on `192.168.55.x`.
- **Result:**
  - Local IP: `192.168.55.56/24` on `wlp3s0`
  - Default route: `via 192.168.55.1` (the camera is on a different subnet, reached through the gateway)

This mattered later: because the two devices are on different subnets, the default UDP transport for RTSP is unreliable — TCP transport is needed.

---

## Step 3 — Confirm the camera is reachable

```sh
ping -c 3 -W 2 192.168.66.49
ping -c 3 -W 2 192.168.55.1
```

- **Why:** verify basic IP reachability before scanning ports.
- **Result:** camera replies (RTT ~80 ms). Gateway replies (~1 ms). So the camera is up and reachable via the gateway.

---

## Step 4 — Check which video tools are installed

```sh
command -v ffmpeg ffplay mpv vlc omxplayer
which ffprobe
```

- **Why:** know which player/probe tools are available before testing streams.
- **Result:** `ffmpeg`, `ffplay`, `mpv`, `ffprobe` present. `vlc`, `omxplayer` not installed.

---

## Step 5 — Probe common camera ports (first pass)

```sh
for p in 80 554 8000 8080 8554 8899 34567 9000; do
  (echo > /dev/tcp/192.168.66.49/$p) >/dev/null 2>&1 && echo "OPEN $p" || echo "closed $p"
done
```

- **Why:** quick TCP-connect check of the usual camera ports (80 http, 554 rtsp, 8000/8080 http-alt, 8554 rtsp-alt, 8899/34567/9000 vendor-specific).
- **Result:** only `8554` was OPEN. (`80` refused, confirming Step 1.)

Also verified 80 refused explicitly:

```sh
curl -sv --max-time 6 http://192.168.66.49/
# -> connect to 192.168.66.49 port 80 failed: Connection refused
```

---

## Step 6 — Try common RTSP paths on port 8554 (first attempt)

```sh
for path in stream1 stream live main ch1 1 h264 0 / /cam/realmonitor video main_stream; do
  timeout 8 ffprobe -v error -rtsp_transport tcp \
    -i "rtsp://192.168.66.49:8554/$path" \
    -show_entries stream=codec_name,width,height -of csv=p=0
done
```

- **Why:** 8554 is an RTSP port, but RTSP streams are addressed by a *path* (`/stream`, `/live`, `/cam`, …). This guesses common path names.
- **Result:** every path returned `404 (Not Found)` or `400 Bad Request`. So the server is RTSP, but the path name was not in that list.

---

## Step 7 — Full port scan to identify the server

```sh
nmap -Pn -p 1-10000 --open -T4 192.168.66.49
```

- **Why:** discover all open ports, not just the guessed ones.
- **Result:**
  ```
  22/tcp   open  ssh
  1935/tcp open  rtmp
  8554/tcp open  rtsp-alt
  8888/tcp open  sun-answerbook
  8889/tcp open  ddi-tcp-2
  8892/tcp open  seosload
  ```

---

## Step 8 — Identify the server software (MediaMTX)

```sh
curl -s --max-time 6 -D - http://192.168.66.49:8888/
```

- **Why:** the port combination `8554 + 1935 + 8888 + 8889` is the **default layout of MediaMTX** (RTSP + RTMP + HLS + WebRTC). Confirming the HTTP `Server` header proves it.
- **Result:**
  ```
  HTTP/1.1 404 Not Found
  Server: mediamtx
  ```

So `192.168.66.49` runs **MediaMTX**:
- `8554` = RTSP
- `1935` = RTMP
- `8888` = HLS / web player
- `8889` = WebRTC
- `8892` = HTTPS

---

## Step 9 — Try to list streams via the MediaMTX API (failed, so brute-force instead)

```sh
curl -s --max-time 6 -D - http://192.168.66.49:8888/v3/paths/list/
curl -s --max-time 6 http://192.168.66.49:8888/v3/paths/list/
curl -s --max-time 6 http://192.168.66.49:8888/v3/config/paths/list/
```

- **Why:** MediaMTX normally exposes a management API on port 9997 (`/v3/paths/list/`) that lists every published stream path. That would avoid guessing.
- **Result:** the API (port 9997) is closed, and the `/v3/...` URLs on 8888 just returned the web player HTML page — meaning the API is disabled on this instance.

So the path had to be discovered by guessing.

---

## Step 10 — Brute-force the RTSP path name with a wordlist

Created a wordlist of common camera / drone / FPV path names:

```sh
cat > paths.txt <<'EOF'
cam
camera
cam0
cam1
cam2
cam1/stream
video
video0
video1
stream
stream0
stream1
live
main
mainstream
sub
substream
ch0
ch1
channel0
channel1
input
feed
webcam
fpv
fpv1
drone
drone1
dronecam
drone_cam
drone-cam
dji
gopro
test
demo
mystream
mystream1
cam/main
cam/sub
cam/live
cam/test
h264
h265
av
av0
EOF
```

Then probed each over RTSP:

```sh
while read -r p; do
  timeout 5 ffprobe -v error -rtsp_transport tcp \
    -i "rtsp://192.168.66.49:8554/$p" \
    -show_entries stream=codec_name,width,height -of csv=p=0
done < paths.txt
```

- **Result:** the path **`cam`** returned a real stream:

  ```
  mjpeg,640,480
  ```

---

## Step 11 — Get full stream details

```sh
timeout 12 ffprobe -v error -rtsp_transport tcp \
  -i "rtsp://192.168.66.49:8554/cam" \
  -show_entries stream=codec_name,codec_type,width,height,r_frame_rate,avg_frame_rate,pix_fmt \
  -of default=noprint_wrappers=1
```

- **Result:**
  ```
  codec_name=mjpeg
  codec_type=video
  width=640
  height=480
  pix_fmt=yuvj422p
  r_frame_rate=25/1
  avg_frame_rate=25/1
  ```

---

## Step 12 — Verify the stream actually decodes (not just DESCRIBE-able)

```sh
timeout 10 ffmpeg -y -rtsp_transport tcp \
  -i "rtsp://192.168.66.49:8554/cam" -t 4 -an -f null -
```

- **Why:** RTSP `DESCRIBE` succeeding is not the same as a working stream. This actually pulls and decodes frames.
- **Result:** decoded `100 frames` in 4 seconds (~25 fps), no errors. Stream confirmed live.

---

## Step 13 — Write playback config and docs

Created `play.sh` (one-command player, TCP transport, env-overridable):

```sh
#!/usr/bin/env bash
set -euo pipefail
HOST="${CAM_HOST:-192.168.66.49}"
PORT="${CAM_RTSP_PORT:-8554}"
PATH_NAME="${CAM_PATH:-cam}"
URL="rtsp://${HOST}:${PORT}/${PATH_NAME}"
if command -v mpv >/dev/null 2>&1; then
  exec mpv --rtsp-transport=tcp --really-quiet "$URL"
elif command -v ffplay >/dev/null 2>&1; then
  exec ffplay -rtsp_transport tcp -fflags nobuffer -flags low_delay -framedrop "$URL"
else
  echo "No player found (need mpv or ffplay)" >&2
  exit 1
fi
```

```sh
chmod +x play.sh
```

Created `README.md` with the stream table and OpenCV / debug examples.

---

## Final working URL

```
rtsp://192.168.66.49:8554/cam
```

Play:

```sh
mpv --rtsp-transport=tcp rtsp://192.168.66.49:8554/cam
# or
ffplay -rtsp_transport tcp rtsp://192.168.66.49:8554/cam
```

### Key takeaway

Use **TCP transport** (`--rtsp-transport=tcp` / `-rtsp_transport tcp`). The camera and this machine are on different subnets (`192.168.66.x` vs `192.168.55.x`), so the default UDP RTP transport tends to drop packets through the gateway.
