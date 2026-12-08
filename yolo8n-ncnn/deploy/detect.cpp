// Minimal YOLOv8n inference wrapper using ncnn.
// Build: see deploy/README.md (ncnn requires ncnn.h; link with ncnn)
#include <ncnn.h>
#include <iostream>
#include <vector>

// For YOLOv8 the typical input is (1,3,640,640), fp16, 0-1 normalized.
// Tune input size + normalisation to match the exact ONNX/ncnn graph.

int main(int argc, char** argv) {
    if (argc < 3) {
        std::cerr << "Usage: detect model.param model.bin [input.jpg]" << std::endl;
        return 1;
    }
    const std::string param_file = argv[1];
    const std::string bin_file = argv[2];

    ncnn::get_model(param_file.c_str(), bin_file.c_str());
    // ... preprocess image, run net, postprocess detections,
    // then print bounding boxes. See ncnn/scripts examples for patterns.
    std::cout << "Model loaded:" << param_file << " + " << bin_file << std::endl;
    return 0;
}
