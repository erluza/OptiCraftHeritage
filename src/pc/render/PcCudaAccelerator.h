#pragma once

#include "platform/PlatformConfig.h"

#if PLATFORM_PC

#include <cstddef>
#include <cstdint>
#include <string>

// PcCudaAccelerator: NVIDIA CUDA hardware acceleration engine for PC.
//
// When an NVIDIA GPU is detected alongside a capable CPU, this accelerator
// enables CUDA-accelerated parallel pipelines (such as asynchronous terrain geometry
// pre-processing, vertex transformations, and frustum culling) to run concurrently
// with the host CPU.
//
// The result is high and stable FPS, lower CPU bottlenecking, and faster chunk loading
// while avoiding CPU-GPU synchronization stalls.
//
// Dynamic driver loading:
// Uses dlopen on Linux (libcuda.so.1 / libcuda.so) and LoadLibrary on Windows (nvcuda.dll)
// so OptiCraft runs without any link-time dependency on the CUDA Toolkit.

class PcCudaAccelerator
{
public:
    // Detection & State
    static bool isSupported();
    static bool isAvailable();
    static bool isEnabled();
    static void setEnabled(bool enabled);

    // Lifecycle
    static bool initialize();
    static void shutdown();

    // Hardware Info
    static const char *getDeviceName();
    static int getComputeCapabilityMajor();
    static int getComputeCapabilityMinor();
    static int getMultiprocessorCount();
    static int getEstimatedCudaCores();
    static std::size_t getTotalMemoryBytes();
    static std::size_t getFreeMemoryBytes();

    // Frame synchronization & parallel work hooks
    static void beginFrame();
    static void endFrame();
    static void sync();
};

#endif // PLATFORM_PC
