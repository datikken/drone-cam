cmake_minimum_required(VERSION 3.22.1)
project(drone_ncnn)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(NCNN_ROOT
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/ncnn/ncnn-20261020-android-vulkan-shared/arm64-v8a")

add_library(ncnn SHARED IMPORTED)
set_target_properties(ncnn PROPERTIES
    IMPORTED_LOCATION "${NCNN_ROOT}/lib/libncnn.so")
target_include_directories(ncnn INTERFACE "${NCNN_ROOT}/include/ncnn")

add_library(drone_ncnn SHARED ncnn_jni.cpp)
target_compile_definitions(drone_ncnn PRIVATE NCNN_VULKAN=1)
target_link_libraries(drone_ncnn PRIVATE ncnn android log)
