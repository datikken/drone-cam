# DroneCam YOLO8n — Android

Runs a YO LOv8n ONNX model on Android via ONNX Runtime (Android), shows a
CameraX live preview with detection boxes drawn over it.

## Layout

- `app/build.gradle.kts` — Android Gradle Plugin (AGP) + Kotlin.
  Dependencies: `androidx.camera` (camera2/view/lifecycle) +
  `com.microsoft.onnxruntime:onnxruntime-android:1.19.2`.
- `app/src/main/java/com/dronecam/yolo8/engine/YoloModels.kt` —
  `YoloInference`: loads `.onnx` (input `images`, shape 1×3×H×W float, RGB,
  0–1), reads the output shape from the tensor, runs anchors-major decode
  and returns boxes in 640×640 input coordinates (filtered by confidence).
  It tries Android NNAPI acceleration and falls back to CPU if the NNAPI
  session cannot be created; the input tensor is reused between frames. The
  live status shows which provider was selected.
- `app/src/main/java/com/dronecam/yolo8/ui/OverlayView.kt` — View that draws
  detection boxes (frame coordinates) over the `PreviewView` area with a
  letterbox transform to match `PreviewView.Scale.FIT_CENTER`.
- `app/src/main/java/com/dronecam/yolo8/ui/MainActivity.kt` —
  UI: title/status/weights-picker button → `OpenDocument` → loads weights →
  requests camera permission → binds CameraX (`PreviewView` + `ImageAnalysis`)
  and runs inference on a background thread; boxes are drawn on overlay.

## Building

No Gradle wrapper is bundled here (this machine has no Android SDK / Gradle
installed). You need:

1. An Android SDK (`ANDROID_HOME` / `sdk.dir` in a `local.properties`).
2. Android Gradle Plugin 8.7.2, Kotlin 2.0.0, compileSdk 35.
3. `gradle wrapper` (or the Android Studio-generated `gradlew`) to bootstrap
   Gradle, then:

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

1. Install the APK and launch. Pick a `.onnx` weights file (e.g.
   `yolo8n-ncnn/runs/detect/runs/detect/yolov8n-train-2/weights/best.onnx`).
2. Camera permission is requested; the preview starts and boxes are drawn
   in green with a `%.2f cN` label and a running FPS / box count.

## Notes

- Confidence threshold is 0.35 by default (change in `MainActivity`).
- The ONNX input name (`images`) and letterbox size (640×640) match the
  `yolo8n-ncnn` export. If you train with a different size/input name,
  adjust `inputName` and `inputW/inputH` in `YoloInference`.
- YUV420 → RGB conversion is a standard BT.601 approximation; if the model
  expects a different normalization, change the conversion in `MainActivity`.
- The `.onnx` weights live in the `yolo8n-ncnn` repo; this app does not ship
  them — pick them at runtime.

## Known limitations / to-do

- No Gradle wrapper bundled — generate with `gradle wrapper` or Android Studio.
- No automated test harness in this machine — build with a real Android SDK.
- The analyzer loop runs inference on one background thread; at 640×640 this
  is usable on most mid-range phones.
- Inference speed depends on the device and its NNAPI drivers. The bundled
  model uses a fixed 640×640 input, so reducing the camera stream alone does
  not reduce the model's inference workload.
