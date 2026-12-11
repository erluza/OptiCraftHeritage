// Host tests for Ps2FramePacingPolicy, including the accumulator schedule
// that replaced whole-field quantization in Display_ps2. The simulation
// mirrors the display loop exactly: EE work finishes, the mandatory vsync
// rounds up to the next field boundary, then extra fields are waited until
// the schedule's ideal present time is reached.

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>

#include "ps2/tuning/Ps2FramePacingPolicy.h"

static int g_failures = 0;
#define CHECK(cond)                                                     \
    do                                                                  \
    {                                                                   \
        if (!(cond))                                                    \
        {                                                               \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            ++g_failures;                                               \
        }                                                               \
    } while (0)

using namespace Ps2FramePacingPolicy;

static std::uint64_t ceilToField(std::uint64_t t, std::uint64_t fieldUs)
{
    return ((t + fieldUs - 1) / fieldUs) * fieldUs;
}

// Simulates `frames` presents after an initial present at t=0. EE work per
// frame takes workUs; presents must land on field boundaries.
static std::vector<std::uint64_t> simulate(std::uint64_t fieldUs, int targetFps,
                                           std::uint64_t workUs, int frames)
{
    const std::uint64_t periodUs = targetPeriodUs(targetFps);
    std::vector<std::uint64_t> presents;
    std::uint64_t last = 0;
    std::uint64_t next = periodUs > 0 ? initialSchedule(0, periodUs) : 0;
    for (int i = 0; i < frames; ++i)
    {
        std::uint64_t t = ceilToField(last + workUs, fieldUs); // mandatory field
        if (periodUs > 0)
        {
            while (shouldWaitForSchedule(t, next))
                t += fieldUs;
        }
        presents.push_back(t);
        if (periodUs > 0)
            next = advanceSchedule(next, periodUs, t);
        last = t;
    }
    return presents;
}

static double averageIntervalUs(const std::vector<std::uint64_t> &presents, std::size_t skip)
{
    if (presents.size() <= skip + 1)
        return 0.0;
    const double total = static_cast<double>(presents.back() - presents[skip]);
    return total / static_cast<double>(presents.size() - skip - 1);
}

int main()
{
    // Legacy quantizer: PAL "30" really was a steady 25 (2 fields x 20 ms).
    CHECK(fieldsPerFrame(50, 30) == 2);
    CHECK(fieldsPerFrame(60, 30) == 2);
    CHECK(fieldsPerFrame(50, 0) == 1);

    // PAL 50 Hz, target 35 (the menu's middle stop): intervals alternate
    // 40/20 ms but the average over time is the requested 28.57 ms — not the
    // old steady 40 ms (25 fps) whole-field quantization produced for 30.
    {
        const auto p = simulate(20000, 35, 5000, 90);
        const double avg = averageIntervalUs(p, 10);
        CHECK(std::fabs(avg - 28571.0) < 1500.0);
        // Every present is on a field boundary and intervals are 1 or 2 fields.
        for (std::size_t i = 1; i < p.size(); ++i)
        {
            CHECK(p[i] % 20000 == 0);
            const std::uint64_t interval = p[i] - p[i - 1];
            CHECK(interval == 20000 || interval == 40000);
        }
    }

    // NTSC 60 Hz, target 35: alternating 2/1-field presents, exact average.
    {
        const auto p = simulate(16667, 35, 5000, 90);
        const double avg = averageIntervalUs(p, 10);
        CHECK(std::fabs(avg - 28571.0) < 1500.0);
    }

    // PAL target 15: average 66.67 ms (pattern over 3/4-field intervals).
    {
        const auto p = simulate(20000, 15, 5000, 60);
        const double avg = averageIntervalUs(p, 10);
        CHECK(std::fabs(avg - 66666.0) < 2500.0);
    }

    // Uncapped: schedule inactive, presents at the mandatory field only.
    {
        const auto p = simulate(20000, 0, 5000, 12);
        for (std::size_t i = 1; i < p.size(); ++i)
            CHECK(p[i] - p[i - 1] == 20000);
        CHECK(advanceSchedule(12345, 0, 67890) == 67890);
    }

    // Hitch resync: falling more than one period behind drops missed slots
    // instead of bursting to catch up.
    {
        const std::uint64_t period = 33333;
        const std::uint64_t next = advanceSchedule(100000, period, 500000);
        CHECK(next == 500000 + period);
        // Slightly behind (within one period) keeps the schedule.
        CHECK(advanceSchedule(100000, period, 120000) == 100000 + period);
    }

    // Schedule wait predicate.
    CHECK(shouldWaitForSchedule(100, 200));
    CHECK(!shouldWaitForSchedule(200, 200));
    CHECK(!shouldWaitForSchedule(300, 200));

    if (g_failures == 0)
        std::printf("Ps2FramePacingPolicyTests: all checks passed\n");
    return g_failures == 0 ? 0 : 1;
}
