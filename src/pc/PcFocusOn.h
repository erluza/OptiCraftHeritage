#pragma once

#include "platform/PlatformConfig.h"

#if PLATFORM_PC

#include "java/Type.h"

// PC-only "Focus On" performance mode.
//
// Mode 0 (CPU, default): Baseline settings with minor CPU optimizations
//   for low-end processors (e.g. i3-2120).
// Mode 1 (GPU): GPU-biased workload -- increased chunk mesh throughput
//   and budget, pushing more geometry work to the GPU driver/pipeline.
// Mode 2 (GPU+CUDA): Like mode 1, plus CUDA-based async compute offload
//   for NVIDIA cards via PcCudaAccelerator. Only selectable when isCudaAvailable() returns true.
//
// The settings this module exports are consumed by:
//   - PcLegacyMeshScheduler (chunk build counts/budget)
//   - GameSettings (UI cycling, persistence)
namespace PcFocusOn
{
    // Queries whether CUDA acceleration is available on this system via PcCudaAccelerator.
    bool isCudaAvailable();

    // Active focus mode accessor -- updated by setActiveFocusMode().
    void setActiveFocusMode(int_t mode);
    int_t getActiveFocusMode();

    // Chunk mesh scheduler overrides for the current focus mode.
    // These are queried each frame by pcLegacyRunMeshScheduler.
    int_t getMaxStepsPerFrame(int_t baseFocusOn);      // replaces PC_LEGACY_SCHEDULER_MAX_STEPS_PER_FRAME
    int_t getCandidatesPerFrame(int_t baseFocusOn);    // replaces PC_LEGACY_RENDERER_UPDATE_CANDIDATES_PER_FRAME
    int_t getChunkBuildBudgetMs(int_t baseFocusOn);    // replaces PC_LEGACY_CHUNK_BUILD_BUDGET_MS
    int_t getChunkUpdates(int_t baseFocusOn, int_t ofChunkUpdates); // effective ofChunkUpdates

} // namespace PcFocusOn

#endif // PLATFORM_PC
