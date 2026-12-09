// Def Jam Vendetta (USA, SLUS-20639) - every fighter at their own size class, in the match and in the scenes (the
// intros, the victories). On by default; settings.toml gameplay.size_accurate_wrestlers = false (VENDETTA_SIZE_ACCURATE=0)
// leaves the game exactly as it is: none of this file's hooks are put in. VENDETTA_SIZELOG=1 prints every size set
// ("[sizes] slot N: X from its caller (ra), Y given"), on or off (off: the hook then only watches).
// Copied into ps2xRuntime/src/runner/ by tools/sync_generated.py; edit this file in the repo's overrides/ folder.
//
// The size classes (0.95 / 1.0 / 1.05 a record, the table at vendetta_store::kSizeClasses) scale the fighter's world
// matrix (the WRS header's +0x08), written by FUN_001b35a8(slot $a0, scale $f12), which only two routines call:
// FUN_001264b0 (once a match, at DEMO:finish) and FUN_00125568 (a scene's fighter set up, from the scene player
// FUN_001252a0). The game uses the classes only with a 1.0 fighter in the match: all one class = all 1.0; only 0.95
// and 1.05 = the 1.05 ones at 1.0; and every scene at 1.0 (but the girl fights' after-fight scenes, 0x22FDE6 bit 2).
// Here FUN_001b35a8 is handed the fighter's own class whatever its caller chose. Two things follow from it in the
// scenes, put right here:
//
// - The floor. In the fight a fighter's anchor (+0xCC) is on the mat (y 10.5) and the clip's heights are measured from
//   it, so the scale keeps the feet on the mat. A scene's anchor is its entry's place, (0, 0, 0), and the scale works
//   from y 0. A clip played in the ring (the intros, the victories) carries the mat's 10.5 in its own heights: scaled
//   from y 0, a 1.05 fighter stood 0.5 above the mat and a 0.95 one 0.5 in it. A clip played on the arena's floor (the
//   story's scenes, e.g. after a girls' fight) is right as it is. So a scene's fighter not at 1.0 is looked at on the
//   scene's second picture (its pose by then the clip's): its lowest body point, unscaled, near the mat's height = a
//   ring clip, and the anchor's height is raised by (1 - scale) x 10.5 so the scale works from the mat; else left.
// - The camera. A scene's camera is a path of fixed eye and target points (FUN_00104278 plays it), made for a fighter
//   at 1.0. With one fighter in the scene the eye is moved away from (or toward) the fighter by the same scale, from
//   the point the fighter is scaled from (the pelvis root's x and z, body point 0 at +0x150, at the floor's height):
//   every picture frames the fighter as at 1.0, the fighter only bigger or smaller than the room. The eye is written
//   to 0x22FD18 just before the path player calls FUN_0012f570 (ra 0x10431C) to normalise the view direction, which
//   the move leaves the same. Scenes with two or more fighters keep the path's camera.
#include "ps2_runtime.h"
#include "ps2_runtime_macros.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iostream>

#include "vendetta_store.h"

namespace vendetta_scene_sizes
{
    constexpr uint32_t kScenePlayer = 0x1252A0u;    // FUN_001252a0(scene): a scene starts
    constexpr uint32_t kSceneFighter = 0x125568u;   // FUN_00125568(fighter, entry): a scene's fighter set up
    constexpr uint32_t kNormalise = 0x12F570u;      // FUN_0012f570(vector)
    constexpr uint32_t kSetScale = 0x1B35A8u;       // FUN_001b35a8(slot, scale): a fighter's model scale
    constexpr uint32_t kPathPlayerCall = 0x10431Cu; // the return address of FUN_00104278's call to it
    constexpr uint32_t kPathNumber = 0x22B50Cu;     // the camera path playing
    constexpr uint32_t kEye = 0x22FD18u;            // the camera's eye, x y z
    constexpr uint32_t kFighters = 0x22FE08u, kFighterSize = 0xCD8u;
    constexpr uint32_t kRecord = 0x34u;             // the fighter's character record (the size table's index)
    constexpr uint32_t kSizeRecords = 512u * 1024u / 4u; // the store's size table: one float a record
    constexpr uint32_t kSlot = 0x30u, kAnchorY = 0xD0u, kPoints = 0x150u, kPointCount = 20u;
    constexpr uint32_t kRigs = 0x1E13980u, kRigSize = 0x34Cu, kRigModel = 0x334u;
    constexpr float kMat = 10.5f;                   // the ring's mat (FUN_001260f8 places the fighters at it)
    constexpr float kRingLow = 7.0f, kRingHigh = 16.0f; // a ring clip's lowest point, unscaled (ankles ~12, lying ~11)

    struct Seen
    {
        int wait = -1;      // pictures until the floor is looked at; -1 = done (or not in a scene)
        float floor = kMat; // the height the fighter is scaled from: the mat, or 0 (the arena's floor)
    };

    PS2Runtime::RecompiledFunction g_scenePlayer = nullptr, g_sceneFighter = nullptr, g_normalise = nullptr,
                                   g_setScale = nullptr;
    bool g_on = false, g_log = false;
    uint32_t g_scene = 0; // the scene playing (FUN_001252a0's a0), 0 = none
    std::array<Seen, 4> g_seen{};

    float readFloat(uint8_t *rdram, uint32_t a) { return std::bit_cast<float>(Ps2FastRead32(rdram, a)); }
    void writeFloat(uint8_t *rdram, uint32_t a, float f) { Ps2FastWrite32(rdram, a, std::bit_cast<uint32_t>(f)); }
    uint32_t fighterAt(int slot) { return kFighters + kFighterSize * static_cast<uint32_t>(slot); }

    float scaleOf(uint8_t *rdram, int slot)
    {
        const uint32_t model = Ps2FastRead32(rdram, kRigs + kRigSize * static_cast<uint32_t>(slot) + kRigModel);
        const float s = model ? readFloat(rdram, model + 8u) : 1.0f;
        return (s > 0.5f && s < 2.0f) ? s : 1.0f;
    }

    // FUN_001b35a8: the scale its caller chose replaced by the fighter's own class.
    void setScale(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        const uint32_t slot = getRegU32(ctx, 4);
        const float asked = ctx->f[12];
        if (g_on && slot < 4u)
        {
            const int32_t record = static_cast<int32_t>(Ps2FastRead32(rdram, fighterAt(static_cast<int>(slot)) + kRecord));
            if (record >= 0 && static_cast<uint32_t>(record) < kSizeRecords)
            {
                const float size = readFloat(rdram, vendetta_store::kSizeClasses + 4u * static_cast<uint32_t>(record));
                if (size > 0.5f && size < 2.0f)
                    ctx->f[12] = size;
            }
        }
        if (g_log)
            std::fprintf(stderr, "[sizes] slot %u: %.4f from its caller (ra 0x%X), %.4f given\n", slot, asked,
                         getRegU32(ctx, 31), ctx->f[12]);
        g_setScale(rdram, ctx, runtime);
    }

    bool enabled()
    {
        const char *value = std::getenv("VENDETTA_SIZE_ACCURATE");
        return !value || !*value || value[0] != '0'; // on unless switched off
    }

    void scenePlayer(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        g_scene = getRegU32(ctx, 4);
        g_scenePlayer(rdram, ctx, runtime);
    }

    void sceneFighter(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        const int slot = static_cast<int>(Ps2FastRead32(rdram, getRegU32(ctx, 4) + kSlot));
        if (slot >= 0 && slot < 4)
            g_seen[slot] = Seen{2, 0.0f}; // the floor until looked at: the anchor's own
        g_sceneFighter(rdram, ctx, runtime);
    }

    // The fighters of the playing scene (bit n = slot n), 0 when the path playing isn't the scene's.
    uint32_t sceneSlots(uint8_t *rdram)
    {
        if (!g_scene || Ps2FastRead32(rdram, g_scene + 0x80u) != Ps2FastRead32(rdram, kPathNumber))
            return 0;
        uint32_t slots = 0;
        for (uint32_t e = 0; e < 4u; ++e)
        {
            const int s = static_cast<int>(Ps2FastRead32(rdram, g_scene + 0x20u * e));
            if (s >= 0 && s < 4)
                slots |= 1u << s;
        }
        return slots;
    }

    // On the scene's second picture: a ring clip's fighter not at 1.0 put on the mat.
    void lookAtFloor(uint8_t *rdram, int slot)
    {
        Seen &seen = g_seen[slot];
        if (seen.wait < 0 || --seen.wait > 0)
            return;
        seen.wait = -1;
        const float scale = scaleOf(rdram, slot);
        if (std::fabs(scale - 1.0f) < 1e-4f)
            return;
        const uint32_t f = fighterAt(slot);
        const float anchor = readFloat(rdram, f + kAnchorY);
        float lowest = 1e9f;
        for (uint32_t k = 0; k < kPointCount; ++k)
            lowest = std::min(lowest, readFloat(rdram, f + kPoints + 12u * k + 4u));
        const float unscaled = (lowest - anchor) / scale;
        if (unscaled < kRingLow || unscaled > kRingHigh)
            return;
        writeFloat(rdram, f + kAnchorY, anchor + (1.0f - scale) * kMat);
        seen.floor = kMat;
    }

    void normalise(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        if (getRegU32(ctx, 31) == kPathPlayerCall)
        {
            const uint32_t slots = sceneSlots(rdram);
            for (int s = 0; s < 4; ++s)
                if (slots & (1u << s))
                    lookAtFloor(rdram, s);
            if (std::popcount(slots) == 1)
            {
                const int slot = std::countr_zero(slots);
                const float scale = scaleOf(rdram, slot);
                if (std::fabs(scale - 1.0f) > 1e-4f)
                {
                    const uint32_t f = fighterAt(slot);
                    const float px = readFloat(rdram, f + kPoints), pz = readFloat(rdram, f + kPoints + 8u);
                    const float py = g_seen[slot].wait < 0 ? g_seen[slot].floor : kMat;
                    writeFloat(rdram, kEye, px + scale * (readFloat(rdram, kEye) - px));
                    writeFloat(rdram, kEye + 4u, py + scale * (readFloat(rdram, kEye + 4u) - py));
                    writeFloat(rdram, kEye + 8u, pz + scale * (readFloat(rdram, kEye + 8u) - pz));
                }
            }
        }
        g_normalise(rdram, ctx, runtime);
    }
}

void installVendettaSceneSizes(PS2Runtime &runtime)
{
    using namespace vendetta_scene_sizes;
    g_on = enabled();
    g_log = std::getenv("VENDETTA_SIZELOG") != nullptr;
    if (!g_on)
        std::cerr << "[sizes] off: the game's own sizes (gameplay.size_accurate_wrestlers = false)" << std::endl;
    if (!g_on && !g_log)
        return;
    g_scenePlayer = runtime.lookupFunction(kScenePlayer);
    g_sceneFighter = runtime.lookupFunction(kSceneFighter);
    g_normalise = runtime.lookupFunction(kNormalise);
    g_setScale = runtime.lookupFunction(kSetScale);
    if (!g_scenePlayer || !g_sceneFighter || !g_normalise || !g_setScale)
    {
        std::cerr << "[sizes] the game's size routines were not found: the game's own sizes" << std::endl;
        return;
    }
    runtime.replaceFunction(kSetScale, setScale);
    if (!g_on)
        return;
    runtime.replaceFunction(kScenePlayer, scenePlayer);
    runtime.replaceFunction(kSceneFighter, sceneFighter);
    runtime.replaceFunction(kNormalise, normalise);
    std::cerr << "[sizes] on: every fighter at their own size class, in the match and the scenes" << std::endl;
}
