# IP camera stream

Camera / relay at `192.168.66.49` runs **MediaMTX**.

## Streams

| Protocol | URL |
|----------|-----|
| RTSP (preferred) | `rtsp://192.168.66.49:8554/cam` |
| RTMP            | `rtmp://192.168.66.49:1935/cam` |
| HLS (browser)   | `http://192.168.66.49:8888/cam/index.m3u8` |

- Codec: MJPEG
- Resolution: 640x480
- Frame rate: 25 fps
- Pixel format: yuvj422p

## Play

```sh
./play.sh
```

or directly:

```sh
# mpv
mpv --rtsp-transport=tcp rtsp://192.168.66.49:8554/cam

# ffplay
ffplay -rtsp_transport tcp rtsp://192.168.66.49:8554/cam
```

> Use TCP transport (`--rtsp-transport=tcp` / `-rtsp_transport tcp`).
> The camera is on a different subnet (host is 192.168.55.x), so the default
> UDP RTP transport can drop/lose packets through the gateway.

## OpenCV (for the detection pipeline)

```python
import cv2
cap = cv2.VideoCapture("rtsp://192.168.66.49:8554/cam", cv2.CAP_FFMPEG)
cap.set(cv2.CAP_PROP_BUFFERSIZE, 1)
while True:
    ok, frame = cap.read()
    if not ok:
        break
    # ... run YOLO inference ...
```

## Verify / debug

```sh
ffprobe -rtsp_transport tcp rtsp://192.168.66.49:8554/cam
```
