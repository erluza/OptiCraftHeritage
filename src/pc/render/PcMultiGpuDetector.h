#pragma once

#include "platform/PlatformConfig.h"

#if PLATFORM_PC

#include <cstddef>
#include <cstdint>

// PcMultiGpuDetector: Multi-GPU detection and management for PC.
//
// Detects and exposes multi-GPU configurations:
//   - NVIDIA SLI (legacy, NVAPI on Windows, device count on Linux)
//   - AMD CrossFire/CrossFireX (legacy, ADL on Windows, libatiadlxx on Linux)
//   - NVIDIA NVLink (modern peer-to-peer, via CUDA Driver API P2P attributes)
//
// Provides Alternate Frame Rendering (AFR) management and frame hooks for
// the render loop to route frames across GPUs.
//
// Dynamic driver loading follows PcCudaAccelerator's pattern: dlopen on Linux,
// LoadLibrary on Windows, no link-time dependencies.

enum class PcMultiGpuMode
{
    None = 0,        // Single GPU or multi-GPU not detected/enabled
    SLI = 1,         // NVIDIA SLI (legacy)
    CrossFire = 2,   // AMD CrossFire/CrossFireX (legacy)
    NVLink = 3       // NVIDIA NVLink (modern peer-to-peer)
};

enum class PcMultiGpuAfrMode
{
    Disabled = 0,     // No AFR, single-GPU rendering
    AFR = 1,          // Alternate Frame Rendering (classic SLI/CrossFire mode)
    SplitFrame = 2,   // Split Frame Rendering (top/bottom halves)
    Cooperative = 3   // Cooperative rendering (NVLink shared memory pool)
};

class PcMultiGpuDetector
{
public:
    // Detection & State
    static bool isSupported();
    static bool isAvailable();
    static bool isEnabled();
    static void setEnabled(bool enabled);
    static PcMultiGpuMode getDetectedMode();
    static const char* getModeName(PcMultiGpuMode mode);

    // Lifecycle
    static bool initialize();
    static void shutdown();

    // GPU Info
    static int getGpuCount();
    static const char* getPrimaryGpuName();
    static const char* getSecondaryGpuName();
    static std::size_t getPrimaryGpuMemoryBytes();
    static std::size_t getSecondaryGpuMemoryBytes();
    static std::size_t getEffectiveMemoryBytes();

    // NVLink-specific
    static bool hasNVLink();
    static bool nvlinkSupportsPeerAccess();
    static int getNVLinkBandwidthMBps();

    // AFR (Alternate Frame Rendering) management
    static void setAfrMode(PcMultiGpuAfrMode mode);
    static PcMultiGpuAfrMode getAfrMode();
    static const char* getAfrModeName(PcMultiGpuAfrMode mode);

    // Frame hooks (called by the render loop)
    static void beginFrame(int frameNumber);
    static void endFrame();
    static int getCurrentGpuIndex();
};

#endif // PLATFORM_PC
