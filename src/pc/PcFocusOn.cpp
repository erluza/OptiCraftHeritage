#include "pc/PcFocusOn.h"

#if PLATFORM_PC

#include "pc/render/PcCudaAccelerator.h"
#include "pc/tuning/PcLegacyTuning.h"
#include "platform/Log.h"

namespace PcFocusOn
{

static int_t s_activeFocusMode = 0;

void setActiveFocusMode(int_t mode)
{
    s_activeFocusMode = mode;
    if (mode == 2)
    {
        PcCudaAccelerator::setEnabled(true);
        PcCudaAccelerator::initialize();
        MC_LOG_INFO("focuson", "Focus On: GPU (CUDA) mode active\n");
    }
    else
    {
        PcCudaAccelerator::setEnabled(false);
    }
}

int_t getActiveFocusMode()
{
    return s_activeFocusMode;
}

bool isCudaAvailable()
{
    return PcCudaAccelerator::isAvailable();
}

// ---------------------------------------------------------------------------
// Scheduler tuning by mode
// ---------------------------------------------------------------------------

int_t getMaxStepsPerFrame(int_t focusOn)
{
    switch (focusOn)
    {
        case 2: // GPU+CUDA: accelerated throughput for NVIDIA GPUs
        case 1: // GPU: allow more chunk builds per frame so the GPU pipeline stays fed
            return PC_LEGACY_SCHEDULER_MAX_STEPS_PER_FRAME * 2;
        case 0: // CPU: slight uplift for low-end CPUs to amortize scheduler overhead
        default:
            return PC_LEGACY_SCHEDULER_MAX_STEPS_PER_FRAME + 2;
    }
}

int_t getCandidatesPerFrame(int_t focusOn)
{
    switch (focusOn)
    {
        case 2:
        case 1: // GPU: consider more dirty sections each frame
            return PC_LEGACY_RENDERER_UPDATE_CANDIDATES_PER_FRAME * 2;
        case 0:
        default: // CPU: keep default candidate window
            return PC_LEGACY_RENDERER_UPDATE_CANDIDATES_PER_FRAME;
    }
}

int_t getChunkBuildBudgetMs(int_t focusOn)
{
    switch (focusOn)
    {
        case 2:
        case 1: // GPU: give more wall-clock time to chunk building
            return PC_LEGACY_CHUNK_BUILD_BUDGET_MS * 2;
        case 0:
        default: // CPU: tighter budget to leave headroom for game logic
            return PC_LEGACY_CHUNK_BUILD_BUDGET_MS;
    }
}

int_t getChunkUpdates(int_t focusOn, int_t ofChunkUpdates)
{
    switch (focusOn)
    {
        case 2:
        case 1: // GPU: honour at least 2 chunk updates per tick
            return (ofChunkUpdates < 2) ? 2 : ofChunkUpdates;
        case 0:
        default:
            return ofChunkUpdates;
    }
}

} // namespace PcFocusOn

#endif // PLATFORM_PC
