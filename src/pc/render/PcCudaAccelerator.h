#pragma once

#include "platform/PlatformConfig.h"

#if PLATFORM_PC

#include <cstddef>
#include <cstdint>
#include <string>

#include "java/Type.h"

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
    // CUDA acceleration is always enabled when an NVIDIA GPU is present,
    // independent of the Focus On mode. Call this at startup to ensure it.
    static bool isCudaAlwaysEnabled();
    static void ensureCudaEnabled();

    // Lifecycle
    static bool initialize();
    static void shutdown();

    // Tensor cores (RTX / Turing compute 7.5 and newer).
    static bool supportsTensorCores();
    static void setUtilizeTensorCores(bool utilize);
    static bool isUtilizingTensorCores();

    // CUDA core utilization: 0.0 = low, 0.5 = medium (default), 1.0 = maximum.
    static void setCudaUtilization(float_t utilization);
    static float_t getCudaUtilization();

    // Hardware Info
    static const char *getDeviceName();
    static int getComputeCapabilityMajor();
    static int getComputeCapabilityMinor();
    static int getMultiprocessorCount();
    static int getEstimatedCudaCores();
    // Driver version uses CUDA's integer encoding (major * 1000 + minor * 10).
    static int getDriverVersion();
    static bool supportsUnifiedMemory();
    static std::size_t getTotalMemoryBytes();
    static std::size_t getFreeMemoryBytes();
    // CUDA 6+ managed allocations are CPU-accessible and GPU-accessible. The
    // returned pointer must be released with freeUnifiedMemory().
    static void *allocateUnifiedMemory(std::size_t bytes);
    static bool freeUnifiedMemory(void *memory);

    // Frame synchronization & parallel work hooks
    static void beginFrame();
    static void endFrame();
    static void sync();
};

#endif // PLATFORM_PC
