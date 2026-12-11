// Host tests for the pure PS2 tuning profile: defaults == compiled macro
// snapshot, clamp/invariant enforcement, preset bundles, options.txt
// roundtrip and corrupt/future tolerance. No game runtime needed.

#include <cassert>
#include <cmath>
#include <cstdio>
#include <string>

#include "ps2/tuning/Ps2TuningProfile.h"
#include "ps2/tuning/Ps2TuningRuntime.h"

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

static bool feq(float a, float b) { return std::fabs(a - b) < 1e-6f; }

int main()
{
    const Ps2TuningProfile d = ps2TuningCompiledDefaults();

    // --- Defaults are the compiled macros, byte for byte ---
    CHECK(d.targetFps == PS2_TARGET_FPS);
    CHECK(d.chunkBuildBudgetMs == PS2_CHUNK_BUILD_BUDGET_MS);
    CHECK(d.generationBudgetUs == PS2_GENERATION_BUDGET_US);
    CHECK(d.generationFrameBudgetUs == PS2_GENERATION_FRAME_BUDGET_US);
    CHECK(d.populateBudgetUs == PS2_POPULATE_BUDGET_US);
    CHECK(d.lightingBudgetUs == PS2_LIGHTING_BUDGET_US);
    CHECK(d.lightingInteractiveBudgetUs == PS2_LIGHTING_INTERACTIVE_BUDGET_US);
    CHECK(d.lightingUpdatesPerFrame == PS2_LIGHTING_UPDATES_PER_FRAME);
    CHECK(d.streamingFrameBudgetUs == PS2_STREAMING_FRAME_BUDGET_US);
    CHECK(d.generationStepsPerTick == PS2_GENERATION_STEPS_PER_TICK);
    CHECK(d.generationStepsPerFrame == PS2_GENERATION_STEPS_PER_FRAME);
    CHECK(d.generationSourceColumns == PS2_GENERATION_SOURCE_COLUMNS_PER_STEP);
    CHECK(d.structureSourceColumns == PS2_STRUCTURE_SOURCE_COLUMNS_PER_STEP);
    CHECK(d.populateStepsPerTick == PS2_POPULATE_STEPS_PER_TICK);
    CHECK(d.populateChunksPerTick == PS2_POPULATE_CHUNKS_PER_TICK);
    CHECK(d.chunkBuildBlocksPerStep == PS2_CHUNK_BUILD_BLOCKS_PER_STEP);
    CHECK(d.chunkBuildStepUs == PS2_CHUNK_BUILD_STEP_US);
    CHECK(d.maxRendererUpdatesPerFrame == PS2_MAX_RENDERER_UPDATES_PER_FRAME);
    CHECK(d.rendererUpdateCandidates == PS2_RENDERER_UPDATE_CANDIDATES_PER_FRAME);
    CHECK(d.urgentMeshBudgetMs == PS2_URGENT_MESH_BUDGET_MS);
    CHECK(d.meshRamTargetBytes == PS2_MESH_RAM_TARGET_BYTES);
    CHECK(d.meshRamHardBytes == PS2_MESH_RAM_HARD_BYTES);
    CHECK(d.meshRamEmergencyFreeKb == PS2_MESH_RAM_EMERGENCY_FREE_KB);
    CHECK(d.meshTrimSoftPerFrame == PS2_MESH_TRIM_SOFT_MAX_PER_FRAME);
    CHECK(d.meshTrimHardPerFrame == PS2_MESH_TRIM_HARD_MAX_PER_FRAME);
    CHECK(d.greedyMeshEnabled == PS2_ENABLE_GREEDY_MESH);
    CHECK(d.greedyMaxMerge == PS2_GREEDY_MAX_MERGE);
    CHECK(d.greedySlicesPerStep == PS2_GREEDY_SLICES_PER_STEP);
    CHECK(feq(d.faceCullEyeMargin, PS2_FACE_CULL_EYE_MARGIN));
    CHECK(feq(d.underwaterCullDistance, PS2_UNDERWATER_TRANSLUCENT_CULL_DISTANCE));
    CHECK(d.maxChunkUnloadsPerTick == PS2_MAX_CHUNK_UNLOADS_PER_TICK);
    CHECK(d.minUnusedTicksBeforeUnload == PS2_MIN_UNUSED_TICKS_BEFORE_UNLOAD);
    CHECK(d.mpChunkPromotionsPerTick == PS2_MP_CHUNK_PROMOTIONS_PER_TICK);
    CHECK(d.maxParticlesPerLayer == PS2_MAX_PARTICLES_PER_LAYER);
    CHECK(d.randomDisplayProbes == PS2_RANDOM_DISPLAY_PROBES);
    CHECK(d.dynamicTextureIntervalTicks == PS2_DYNAMIC_TEXTURE_INTERVAL_TICKS);
    CHECK(feq(d.entityRenderRadius, PS2_ENTITY_RENDER_RADIUS_BLOCKS));
    CHECK(feq(d.playerRenderRadius, PS2_PLAYER_RENDER_RADIUS_BLOCKS));
    CHECK(d.maxLiveMobs == PS2_MAX_LIVE_MOBS);
    CHECK(d.mobSpawnIntervalTicks == PS2_MOB_SPAWN_INTERVAL_TICKS);
    CHECK(d.mobSpawnYBand == PS2_MOB_SPAWN_Y_BAND);
    CHECK(d.pathfindBudgetPerTick == PS2_PATHFIND_BUDGET_PER_TICK);
    CHECK(d.pathfindMaxNodes == PS2_PATHFIND_MAX_NODES);
    CHECK(d.worldgenAnimalGroupMax == PS2_WORLDGEN_ANIMAL_GROUP_MAX);
    CHECK(d.worldgenAnimalLiveMax == PS2_WORLDGEN_ANIMAL_LIVE_MAX);
    CHECK(feq(d.entityAiNearRadius, PS2_ENTITY_AI_NEAR_RADIUS_BLOCKS));
    CHECK(feq(d.entityAiFarRadius, PS2_ENTITY_AI_FAR_RADIUS_BLOCKS));
    CHECK(d.entityAiMidDivisor == PS2_ENTITY_AI_MID_TICK_DIVISOR);
    CHECK(d.entityAiFarDivisor == PS2_ENTITY_AI_FAR_TICK_DIVISOR);
    CHECK(d.randomBlockTicksPerChunk == PS2_RANDOM_BLOCK_TICKS_PER_CHUNK);
    CHECK(d.randomTickChunksPerTick == PS2_RANDOM_TICK_CHUNKS_PER_TICK);
    CHECK(d.fastWorldgen == PS2_FAST_WORLDGEN);
    CHECK(d.caveSourceRadius == PS2_CAVE_SOURCE_RADIUS);
    CHECK(d.popWaterSprings == PS2_POPULATE_WATER_SPRINGS);
    CHECK(d.popLavaSprings == PS2_POPULATE_LAVA_SPRINGS);
    CHECK(d.popDungeons == PS2_POPULATE_DUNGEONS);
    CHECK(d.popLakes == PS2_POPULATE_LAKES);
    CHECK(d.popTreesMax == PS2_POPULATE_TREES_PER_CHUNK_MAX);
    CHECK(d.popGrassMax == PS2_POPULATE_GRASS_PER_CHUNK_MAX);
    CHECK(d.popJungleHugeTrees == PS2_POPULATE_JUNGLE_HUGE_TREES);
    CHECK(d.popJungleVines == PS2_POPULATE_JUNGLE_VINES);
    CHECK(d.popDirtVeins == PS2_POPULATE_DIRT_VEINS);
    CHECK(d.popGravelVeins == PS2_POPULATE_GRAVEL_VEINS);
    CHECK(d.popSnowPass == PS2_POPULATE_SNOW_PASS);
    CHECK(d.flowerAttempts == PS2_FLOWER_PLACEMENT_ATTEMPTS);
    CHECK(d.tallGrassAttempts == PS2_TALL_GRASS_PLACEMENT_ATTEMPTS);
    CHECK(d.heightmapAmplitude == PS2_HEIGHTMAP_AMPLITUDE);
    CHECK(d.heightmapBaseHeight == PS2_HEIGHTMAP_BASE_HEIGHT);
    CHECK(d.heightmapSeaLevel == PS2_HEIGHTMAP_SEA_LEVEL);
    CHECK(feq(d.heightmapFreezeTemp, PS2_HEIGHTMAP_FREEZE_TEMP));
    CHECK(feq(d.nearPlane, PS2_NEAR_PLANE));
    CHECK(feq(d.depthNearBoost, PS2_DEPTH_NEAR_BOOST));
    CHECK(feq(d.rendererAabbMargin, PS2_RENDERER_AABB_MARGIN));
    CHECK(d.cursorSize == PS2_CURSOR_SIZE);
    CHECK(d.texturePartialUpload == PS2_TEXTURE_PARTIAL_UPLOAD);

    // --- Sanitize: absurd input clamps, invariants hold ---
    {
        Ps2TuningProfile p = d;
        p.meshRamTargetBytes = 8u * 1024u * 1024u;
        p.meshRamHardBytes = 1024u; // below target: must be raised above it
        p.meshTrimSoftPerFrame = 16;
        p.meshTrimHardPerFrame = 0; // below soft: must be raised to soft
        p.entityAiNearRadius = 48.0f;
        p.entityAiFarRadius = 16.0f; // inverted: must exceed near
        p.heightmapSeaLevel = 96;
        p.heightmapBaseHeight = 32; // sea must clamp to base+8
        p.caveSourceRadius = 99;
        p.targetFps = 999;
        p.chunkBuildBudgetMs = -50;
        p.nearPlane = 9.0f;
        p.maxParticlesPerLayer = 100000;
        Ps2TuningProfilePolicy::sanitize(p);
        CHECK(p.meshRamHardBytes >= p.meshRamTargetBytes + 256u * 1024u);
        CHECK(p.meshRamHardBytes <= 10u * 1024u * 1024u);
        CHECK(p.meshTrimHardPerFrame >= p.meshTrimSoftPerFrame);
        CHECK(p.entityAiFarRadius > p.entityAiNearRadius);
        CHECK(p.heightmapSeaLevel <= p.heightmapBaseHeight + 8);
        CHECK(p.caveSourceRadius == 8);
        CHECK(p.targetFps == 60);
        CHECK(p.chunkBuildBudgetMs == 0);
        CHECK(feq(p.nearPlane, 0.30f));
        CHECK(p.maxParticlesPerLayer == 1024);
    }

    // --- Target FPS stops: 15/20/30/60, then Uncapped (0) last ---
    {
        using namespace Ps2TuningProfilePolicy;
        CHECK(snapTargetFps(0) == 0);   // Uncapped is a state, not the bottom
        CHECK(snapTargetFps(10) == 15);
        CHECK(snapTargetFps(15) == 15);
        CHECK(snapTargetFps(30) == 35); // old stop value migrates to the nearest new stop
        CHECK(snapTargetFps(45) == 35);
        CHECK(snapTargetFps(50) == 60);
        CHECK(snapTargetFps(999) == 60);
        Ps2TuningProfile p = d;
        p.targetFps = 35;
        CHECK(effectiveTargetFps(p, false) == 35);
        CHECK(effectiveTargetFps(p, true) == 0); // legacy migration compose
        p.targetFps = 60;
        CHECK(effectiveTargetFps(p, true) == 0);
    }

    // --- Presets ---
    {
        Ps2TuningProfile p;
        Ps2TuningProfilePolicy::applyPreset(p, Ps2TuningProfilePolicy::Ps2TuningPreset::Quality);
        CHECK(p.fastWorldgen == 0);
        CHECK(p.caveSourceRadius == 8);
        CHECK(p.popWaterSprings == 50);
        CHECK(p.popLavaSprings == 20);
        CHECK(p.popDungeons == 8);
        CHECK(p.popLakes == 1);
        CHECK(p.popTreesMax == -1);
        CHECK(p.popGrassMax == -1);
        CHECK(p.popJungleHugeTrees == 1);
        CHECK(p.popJungleVines == 50);
        CHECK(p.popDirtVeins == 20);
        CHECK(p.popGravelVeins == 10);
        CHECK(p.popSnowPass == 1);
        CHECK(p.flowerAttempts == 64);
        CHECK(p.tallGrassAttempts == 128);
        // Non-worldgen fields stay at compiled defaults in Quality.
        CHECK(p.chunkBuildBudgetMs == d.chunkBuildBudgetMs);
        CHECK(p.maxParticlesPerLayer == d.maxParticlesPerLayer);
        CHECK(Ps2TuningProfilePolicy::matchingPreset(p) ==
              static_cast<int>(Ps2TuningProfilePolicy::Ps2TuningPreset::Quality));

        Ps2TuningProfilePolicy::applyPreset(p, Ps2TuningProfilePolicy::Ps2TuningPreset::Default);
        CHECK(p == d);
        CHECK(Ps2TuningProfilePolicy::matchingPreset(p) ==
              static_cast<int>(Ps2TuningProfilePolicy::Ps2TuningPreset::Default));

        p.maxParticlesPerLayer += 1;
        CHECK(Ps2TuningProfilePolicy::matchingPreset(p) == -1);
    }

    // --- Escalating performance tiers ---
    {
        using Preset = Ps2TuningProfilePolicy::Ps2TuningPreset;
        Ps2TuningProfile plus, extreme, limit;
        Ps2TuningProfilePolicy::applyPreset(plus, Preset::PerformancePlus);
        Ps2TuningProfilePolicy::applyPreset(extreme, Preset::PerformanceExtreme);
        Ps2TuningProfilePolicy::applyPreset(limit, Preset::PerformanceLimit);

        // Each tier spends less per frame than the previous one (Limit's
        // streaming floors were raised after hardware feedback: enough slice
        // for the queues to converge instead of starving permanently).
        CHECK(plus.chunkBuildBudgetMs < d.chunkBuildBudgetMs);
        CHECK(extreme.chunkBuildBudgetMs <= plus.chunkBuildBudgetMs);
        CHECK(limit.chunkBuildBudgetMs == 2);
        CHECK(limit.generationBudgetUs == 1500);
        CHECK(limit.streamingFrameBudgetUs == 4000);
        CHECK(limit.maxRendererUpdatesPerFrame == 4);
        CHECK(limit.generationStepsPerFrame == 4);
        CHECK(plus.maxParticlesPerLayer == 64);
        CHECK(extreme.maxParticlesPerLayer == 32);
        CHECK(limit.maxParticlesPerLayer == 16);
        CHECK(limit.dynamicTextureIntervalTicks == 0);
        CHECK(limit.maxLiveMobs == 0);
        CHECK(limit.entityRenderRadius < extreme.entityRenderRadius);
        CHECK(extreme.entityRenderRadius < plus.entityRenderRadius);
        CHECK(plus.entityRenderRadius < d.entityRenderRadius);
        CHECK(limit.streamingFrameBudgetUs > extreme.streamingFrameBudgetUs); // raised floor, see above
        CHECK(extreme.streamingFrameBudgetUs < plus.streamingFrameBudgetUs);
        // Greedy merge is not raised by any tier (depth-bowing guard).
        CHECK(limit.greedyMaxMerge == d.greedyMaxMerge);
        // Invariants survive sanitize at every tier.
        CHECK(limit.meshRamHardBytes >= limit.meshRamTargetBytes + 256u * 1024u);
        CHECK(limit.meshRamTargetBytes >= 2u * 1024u * 1024u);
        CHECK(limit.entityAiFarRadius > limit.entityAiNearRadius);
        // Fast worldgen bundle stays on for the whole performance family.
        CHECK(plus.fastWorldgen == 1 && extreme.fastWorldgen == 1 && limit.fastWorldgen == 1);
        CHECK(Ps2TuningProfilePolicy::matchingPreset(plus) == static_cast<int>(Preset::PerformancePlus));
        CHECK(Ps2TuningProfilePolicy::matchingPreset(extreme) == static_cast<int>(Preset::PerformanceExtreme));
        CHECK(Ps2TuningProfilePolicy::matchingPreset(limit) == static_cast<int>(Preset::PerformanceLimit));
        // The whole performance family runs Uncapped through the profile
        // itself (the retired unlockFps toggle is gone).
        Ps2TuningProfile perf;
        Ps2TuningProfilePolicy::applyPreset(perf, Preset::Performance);
        CHECK(perf.targetFps == 0);
        CHECK(plus.targetFps == 0 && extreme.targetFps == 0 && limit.targetFps == 0);
        CHECK(Ps2TuningProfilePolicy::matchingPreset(perf) == static_cast<int>(Preset::Performance));
    }

    // --- Persistence roundtrip ---
    {
        Ps2TuningProfile p = d;
        p.chunkBuildBudgetMs = 9;
        p.targetFps = 60;
        p.meshRamTargetBytes = 4u * 1024u * 1024u;
        p.nearPlane = 0.25f;
        p.entityRenderRadius = 32.5f;
        p.popTreesMax = -1;
        Ps2TuningProfilePolicy::sanitize(p);
        const auto pairs = ps2TuningToOptionPairs(p);
        Ps2TuningProfile q;
        CHECK(ps2TuningLoadFromOptionPairs(q, pairs));
        CHECK(q == p);
    }

    // --- Corrupt / future tolerance ---
    {
        Ps2TuningProfile p;
        const std::vector<std::pair<std::string, std::string>> bad = {
            {"ps2TuningVersion", "1"},
            {"ps2TuningChunkBuildBudgetMs", "garbage"},
            {"ps2TuningTargetFps", "99999999999999999999"},
            {"ps2TuningNearPlane", "nan"},
            {"ps2TuningMaxParticlesPerLayer", "-5"},
            {"ps2TuningUnknownFutureKnob", "123"},
            {"ps2TuningCaveSourceRadius", "8"}, // the one valid line still applies
        };
        CHECK(ps2TuningLoadFromOptionPairs(p, bad));
        CHECK(p.chunkBuildBudgetMs == d.chunkBuildBudgetMs);
        CHECK(p.targetFps == d.targetFps);
        CHECK(feq(p.nearPlane, d.nearPlane));
        CHECK(p.maxParticlesPerLayer == 0); // parsed, then clamped to range low
        CHECK(p.caveSourceRadius == 8);

        const std::vector<std::pair<std::string, std::string>> future = {
            {"ps2TuningVersion", "99"},
            {"ps2TuningChunkBuildBudgetMs", "16"},
        };
        Ps2TuningProfile before = d;
        CHECK(!ps2TuningLoadFromOptionPairs(before, future));
        CHECK(before.chunkBuildBudgetMs == d.chunkBuildBudgetMs);
    }

    // --- Runtime singleton ---
    Ps2TuningRuntime::resetToDefaults();
    CHECK(Ps2TuningRuntime::profile() == d);
    {
        Ps2TuningProfile p = d;
        p.chunkBuildBudgetMs = 12;
        Ps2TuningRuntime::setProfile(p);
        CHECK(Ps2TuningRuntime::profile().chunkBuildBudgetMs == 12);
    }

    if (g_failures == 0)
        std::printf("Ps2TuningProfileTests: all checks passed\n");
    return g_failures == 0 ? 0 : 1;
}
