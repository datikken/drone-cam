#include <jni.h>
#include <android/log.h>
#include <gpu.h>
#include <net.h>

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace {

constexpr int kInputWidth = 640;
constexpr int kInputHeight = 640;
constexpr int kInputChannels = 3;
constexpr int kAnchorCount = 8400;
constexpr float kNmsIouThreshold = 0.45f;
constexpr std::size_t kMaxNmsCandidates = 1000;
constexpr std::size_t kMaxDetections = 100;
constexpr char kLogTag[] = "DroneCamNCNN";

struct DetectionCandidate {
    float x1;
    float y1;
    float x2;
    float y2;
    float score;
    int classId;
};

void releaseGpuInstance();

struct Detector {
    ncnn::Net net;
    std::string paramPath;
    std::string modelPath;
    std::atomic<bool> usingVulkan{false};
    bool ownsGpuInstance = false;
    std::mutex inferenceMutex;

    ~Detector() {
        net.clear();
        if (ownsGpuInstance) {
            releaseGpuInstance();
        }
    }
};

std::mutex gGpuMutex;
int gGpuUsers = 0;

std::string stringFromJava(JNIEnv* env, jstring value) {
    if (value == nullptr) {
        return {};
    }

    const char* chars = env->GetStringUTFChars(value, nullptr);
    if (chars == nullptr) {
        return {};
    }

    std::string result(chars);
    env->ReleaseStringUTFChars(value, chars);
    return result;
}

void acquireGpuInstance() {
    std::lock_guard<std::mutex> lock(gGpuMutex);
    if (gGpuUsers == 0) {
        ncnn::create_gpu_instance();
    }
    ++gGpuUsers;
}

void releaseGpuInstance() {
    std::lock_guard<std::mutex> lock(gGpuMutex);
    if (gGpuUsers > 0 && --gGpuUsers == 0) {
        ncnn::destroy_gpu_instance();
    }
}

bool loadModel(Detector* detector, const std::string& paramPath, const std::string& modelPath) {
    const int paramStatus = detector->net.load_param(paramPath.c_str());
    if (paramStatus != 0) {
        __android_log_print(ANDROID_LOG_ERROR, kLogTag, "load_param failed: %d", paramStatus);
        return false;
    }

    const int modelStatus = detector->net.load_model(modelPath.c_str());
    if (modelStatus != 0) {
        __android_log_print(ANDROID_LOG_ERROR, kLogTag, "load_model failed: %d", modelStatus);
        return false;
    }

    return true;
}

bool fallBackToCpu(Detector* detector) {
    if (!detector->usingVulkan.load()) {
        return false;
    }

    detector->net.clear();
    detector->net.opt = ncnn::Option();
    detector->net.opt.num_threads = 2;
    detector->usingVulkan.store(false);
    __android_log_print(ANDROID_LOG_WARN, kLogTag, "Vulkan inference failed; retrying on CPU");
    return loadModel(detector, detector->paramPath, detector->modelPath);
}

float intersectionOverUnion(const DetectionCandidate& first, const DetectionCandidate& second) {
    const float intersectionWidth =
        std::max(0.f, std::min(first.x2, second.x2) - std::max(first.x1, second.x1));
    const float intersectionHeight =
        std::max(0.f, std::min(first.y2, second.y2) - std::max(first.y1, second.y1));
    const float intersectionArea = intersectionWidth * intersectionHeight;
    const float firstArea = std::max(0.f, first.x2 - first.x1) *
        std::max(0.f, first.y2 - first.y1);
    const float secondArea = std::max(0.f, second.x2 - second.x1) *
        std::max(0.f, second.y2 - second.y1);
    const float unionArea = firstArea + secondArea - intersectionArea;
    return unionArea > 0.f ? intersectionArea / unionArea : 0.f;
}

std::vector<DetectionCandidate> suppressOverlappingDetections(
    std::vector<DetectionCandidate> candidates
) {
    const auto higherScore = [](const DetectionCandidate& first, const DetectionCandidate& second) {
        return first.score > second.score;
    };
    if (candidates.size() > kMaxNmsCandidates) {
        std::partial_sort(
            candidates.begin(),
            candidates.begin() + kMaxNmsCandidates,
            candidates.end(),
            higherScore
        );
        candidates.resize(kMaxNmsCandidates);
    } else {
        std::sort(candidates.begin(), candidates.end(), higherScore);
    }

    std::vector<DetectionCandidate> kept;
    kept.reserve(std::min(candidates.size(), kMaxDetections));
    for (const DetectionCandidate& candidate : candidates) {
        if (kept.size() >= kMaxDetections) {
            break;
        }

        const bool overlapsKeptDetection = std::any_of(
            kept.begin(),
            kept.end(),
            [&candidate](const DetectionCandidate& keptCandidate) {
                return candidate.classId == keptCandidate.classId &&
                    intersectionOverUnion(candidate, keptCandidate) > kNmsIouThreshold;
            }
        );
        if (!overlapsKeptDetection) {
            kept.push_back(candidate);
        }
    }
    return kept;
}

std::vector<float> runInference(
    Detector* detector,
    const float* inputData,
    float threshold
) {
    std::vector<float> values;
    ncnn::Mat input(
        kInputWidth,
        kInputHeight,
        kInputChannels,
        const_cast<float*>(inputData),
        sizeof(float)
    );
    ncnn::Mat output;
    int status = 0;
    {
        ncnn::Extractor extractor = detector->net.create_extractor();
        status = extractor.input("in0", input);
        if (status == 0) {
            status = extractor.extract("out0", output);
        }
    }
    if (status != 0) {
        if (fallBackToCpu(detector)) {
            return runInference(detector, inputData, threshold);
        }
        __android_log_print(ANDROID_LOG_ERROR, kLogTag, "NCNN inference failed: %d", status);
        return values;
    }
    if (output.dims != 2 || output.w != kAnchorCount || output.h < 5 ||
        output.elemsize != sizeof(float)) {
        if (fallBackToCpu(detector)) {
            return runInference(detector, inputData, threshold);
        }
        __android_log_print(
            ANDROID_LOG_ERROR,
            kLogTag,
            "Unexpected NCNN output: dims=%d w=%d h=%d elemsize=%zu",
            output.dims,
            output.w,
            output.h,
            output.elemsize
        );
        return values;
    }

    const float* rows[5];
    for (int row = 0; row < 5; ++row) {
        rows[row] = output.row(row);
    }

    std::vector<DetectionCandidate> candidates;
    candidates.reserve(96);
    for (int anchor = 0; anchor < output.w; ++anchor) {
        float score = 0.f;
        int classId = 0;
        for (int classIndex = 0; classIndex < output.h - 4; ++classIndex) {
            const float candidate = output.row(4 + classIndex)[anchor];
            if (candidate > score) {
                score = candidate;
                classId = classIndex;
            }
        }
        if (score < threshold) {
            continue;
        }

        const float centerX = rows[0][anchor];
        const float centerY = rows[1][anchor];
        const float halfWidth = rows[2][anchor] * 0.5f;
        const float halfHeight = rows[3][anchor] * 0.5f;
        candidates.push_back({
            centerX - halfWidth,
            centerY - halfHeight,
            centerX + halfWidth,
            centerY + halfHeight,
            score,
            classId,
        });
    }

    const std::vector<DetectionCandidate> detections =
        suppressOverlappingDetections(std::move(candidates));
    values.reserve(detections.size() * 6);
    for (const DetectionCandidate& detection : detections) {
        values.insert(values.end(), {
            detection.x1,
            detection.y1,
            detection.x2,
            detection.y2,
            detection.score,
            static_cast<float>(detection.classId),
        });
    }
    return values;
}

jfloatArray floatArrayFromVector(JNIEnv* env, const std::vector<float>& values) {
    const jsize length = static_cast<jsize>(values.size());
    jfloatArray result = env->NewFloatArray(length);
    if (result != nullptr && length > 0) {
        env->SetFloatArrayRegion(result, 0, length, values.data());
    }
    return result;
}

}  // namespace

extern "C" JNIEXPORT jlong JNICALL
Java_com_dronecam_yolo8_engine_NcnnBindings_nativeCreate(
    JNIEnv* env,
    jobject,
    jstring paramPathValue,
    jstring modelPathValue
) {
    const std::string paramPath = stringFromJava(env, paramPathValue);
    const std::string modelPath = stringFromJava(env, modelPathValue);
    if (paramPath.empty() || modelPath.empty()) {
        return 0;
    }

    std::unique_ptr<Detector> detector(new Detector());
    acquireGpuInstance();
    detector->ownsGpuInstance = true;
    detector->paramPath = paramPath;
    detector->modelPath = modelPath;

    const bool hasGpu = ncnn::get_gpu_count() > 0;
    detector->usingVulkan.store(hasGpu);
    detector->net.opt.num_threads = 2;
    detector->net.opt.use_vulkan_compute = hasGpu;
    if (hasGpu) {
        const ncnn::VulkanDevice* device = ncnn::get_gpu_device(0);
        if (device != nullptr) {
            detector->net.opt.use_fp16_packed = device->info.support_fp16_packed();
            detector->net.opt.use_fp16_storage = device->info.support_fp16_storage();
        }
    }

    if (!loadModel(detector.get(), detector->paramPath, detector->modelPath)) {
        if (!hasGpu) {
            return 0;
        }

        detector->net.clear();
        detector->net.opt = ncnn::Option();
        detector->net.opt.num_threads = 2;
        detector->usingVulkan.store(false);
        __android_log_print(ANDROID_LOG_WARN, kLogTag, "Vulkan model load failed; trying CPU");
        if (!loadModel(detector.get(), detector->paramPath, detector->modelPath)) {
            return 0;
        }
    }

    __android_log_print(
        ANDROID_LOG_INFO,
        kLogTag,
        "NCNN model ready; Vulkan=%s",
        detector->usingVulkan.load() ? "true" : "false"
    );
    return reinterpret_cast<jlong>(detector.release());
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_dronecam_yolo8_engine_NcnnBindings_nativeUsesVulkan(JNIEnv*, jobject, jlong handle) {
    const auto* detector = reinterpret_cast<const Detector*>(handle);
    return detector != nullptr && detector->usingVulkan.load() ? JNI_TRUE : JNI_FALSE;
}

extern "C" JNIEXPORT jfloatArray JNICALL
Java_com_dronecam_yolo8_engine_NcnnBindings_nativeRun(
    JNIEnv* env,
    jobject,
    jlong handle,
    jfloatArray inputArray,
    jfloat threshold
) {
    auto* detector = reinterpret_cast<Detector*>(handle);
    if (detector == nullptr) {
        __android_log_print(ANDROID_LOG_ERROR, kLogTag, "Inference called with an invalid detector");
        return env->NewFloatArray(0);
    }
    if (inputArray == nullptr) {
        __android_log_print(ANDROID_LOG_ERROR, kLogTag, "Inference called with a null input");
        return env->NewFloatArray(0);
    }

    const jsize inputLength = env->GetArrayLength(inputArray);
    if (inputLength != kInputWidth * kInputHeight * kInputChannels) {
        __android_log_print(
            ANDROID_LOG_ERROR,
            kLogTag,
            "Invalid input size: expected %d, received %d",
            kInputWidth * kInputHeight * kInputChannels,
            inputLength
        );
        return env->NewFloatArray(0);
    }

    jfloat* inputData = env->GetFloatArrayElements(inputArray, nullptr);
    if (inputData == nullptr) {
        return nullptr;
    }

    std::vector<float> values;
    {
        std::lock_guard<std::mutex> lock(detector->inferenceMutex);
        values = runInference(detector, inputData, threshold);
    }
    env->ReleaseFloatArrayElements(inputArray, inputData, JNI_ABORT);
    return floatArrayFromVector(env, values);
}

extern "C" JNIEXPORT void JNICALL
Java_com_dronecam_yolo8_engine_NcnnBindings_nativeDestroy(JNIEnv*, jobject, jlong handle) {
    delete reinterpret_cast<Detector*>(handle);
}
