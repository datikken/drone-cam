# DroneCam YOLO8n — Android

Runs a YOLOv8n NCNN model on Android with Vulkan acceleration when available, shows a
CameraX live preview with detection boxes drawn over it.

## Layout

- `app/build.gradle.kts` — Android Gradle Plugin (AGP) + Kotlin.
  Dependencies: `androidx.camera` (camera2/view/lifecycle), Android NDK and
  CMake for the JNI bridge.
- `app/src/main/java/com/dronecam/yolo8/engine/YoloModels.kt` —
  `YoloInference`: preprocesses the camera frame and runs the NCNN model.
- `app/src/main/cpp/ncnn_jni.cpp` — JNI inference bridge; uses Vulkan when a
  Vulkan GPU is available and retries on CPU if Vulkan model loading/inference
  fails.
- `app/src/main/cpp/third_party/ncnn/` — arm64 NCNN Vulkan runtime and its
  BSD-3-Clause license.
- `app/src/main/java/com/dronecam/yolo8/ui/MainActivity.kt` —
  binds CameraX (`PreviewView` + `ImageAnalysis`) and runs inference on a
  background thread.

## Building

The project includes a Gradle wrapper. You need:

1. An Android SDK (`ANDROID_HOME` / `sdk.dir` in a `local.properties`).
2. Android NDK `27.2.12479018` and CMake `3.22.1`.
3. Then build:

```bash
./gradlew :app:assembleDebug
```

Release builds use `keys/release.jks` and the local, untracked
`signing.properties` file. It must define `storeFile`, `storePassword`,
`keyAlias`, and `keyPassword`. Keep both files private and back them up
securely: losing the keystore or its passwords prevents future updates signed
with this key. Do not generate a new key if you need to update an app already
published with a different signing key.

## Using

1. Install the APK and launch.
2. Grant camera permission. The preview starts and boxes are drawn in green;
   the status shows FPS, box count, and whether Vulkan or CPU is selected.
3. Tap **Photo** to choose an image from the Android photo picker. Detections
   are drawn over the selected image; use **Live camera** to return to preview.

## Notes

- Confidence threshold is 0.35 by default (change in `MainActivity`).
- The bundled NCNN model is converted from the app's one-class 640×640 ONNX
  model. Its input/output blob names are `in0` / `out0`.
- CameraX provides RGBA frames; `FramePreprocessor` letterboxes and normalizes
  them to planar RGB floats before NCNN inference.
- The app bundles the matching NCNN `.param` and `.bin` model files.

## Known limitations / to-do

- Vulkan speed varies by device/GPU driver. The current model runs at a fixed
  640×640 input size.
- The APK currently targets arm64 devices.
- The bundled model uses a fixed 640×640 input, so reducing the camera stream
  alone does not reduce the model's inference workload.
