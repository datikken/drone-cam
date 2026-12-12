@echo off
setlocal DisableDelayedExpansion
rem Usage: start_ms2106e_windows.cmd [PI_IP]
set "PI_IP=%~1"
if "%PI_IP%"=="" set "PI_IP=192.168.66.49"
set "GST=C:\Program Files\gstreamer\1.0\msvc_x86_64\bin\gst-launch-1.0.exe"
if not exist "%GST%" set "GST=%LOCALAPPDATA%\Programs\gstreamer\1.0\msvc_x86_64\bin\gst-launch-1.0.exe"
if not exist "%GST%" (
    echo Could not find gst-launch-1.0.exe
    echo Install GStreamer Windows MSVC x86_64 from https://gstreamer.freedesktop.org/download/
    pause
 
    exit /b 1
)
echo MS2106E low latency stream from %PI_IP%
echo Close this window or press Ctrl+C to exit.
"%GST%" -q rtspsrc location=rtsp://%PI_IP%:8554/cam protocols=udp latency=100 drop-on-latency=true buffer-mode=auto ! rtpjpegdepay ! queue max-size-buffers=1 max-size-bytes=0 max-size-time=0 leaky=downstream ! jpegdec ! videoconvert ! d3d11videosink sync=false
if errorlevel 1 (
  echo.
  echo Playback failed. Verify the IP address, network, ports and d3d11videosink plugin.
  pause
)
