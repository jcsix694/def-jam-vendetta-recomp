// Def Jam Vendetta (USA, SLUS-20639) - the fight camera's styles (VENDETTA_CAMERA; settings.toml graphics.camera).
// Copied into ps2xRuntime/src/runner/ by tools/sync_generated.py; edit this file in the repo's overrides/ folder.
//
// The match camera FUN_001037a0 runs every match frame. In normal play (no camera mode from a fighter, no scripted
// camera) it calls the default fight camera FUN_001039e0, then the screen shake and the projection FUN_001a1768(the
// field of view 0x22B468). FUN_001039e0 is a side-on camera: it never turns, it looks along -z from the +z side.
//   1. The fighters it follows: every fighter in a 1-on-1 or a 2-on-2 (match kind 0x2361CE & 0xC == 0); in a 3- or
//      4-fighter match the ones still in it (+0x5BB bit 4 clear; with fewer than 3 left, a fighter followed once,
//      +0x5B4 bit 15, stays followed).
//   2. Their box: each fighter's point (+0xCC.. while +0x40 is 0-2, the hips +0x15C.. otherwise; +0x40 = 8 mixes the
//      two) widened 10 up and down.
//   3. The tilt: 12 degrees down, 35 when a fighter in the ring (+0x5AC bit 4) is near the front or back ropes
//      (z < -41 or z > 20.5); eased 5% a frame (0x22B474).
//   4. The aim (0x22B478): the box's middle, moved towards the front by its depth x tilt / 90 x 1.7; eased half way
//      (x, z) and 15% (y) a frame.
//   5. The range (0x22B470): the box's half-size, between 20 (14 with two fighters) and 75; eased 20% a frame when it
//      moves 0.25 or more. The camera stands range / tan(fov / 2) back from the aim, tilted.
//   6. The arena: the bottom of the view meets the floor at most at z 100, the sides at most x +-75 (aspect 1.333),
//      the camera at most 140 high; the aim and the camera move together to keep them.
//   7. The camera (0x22FD18 position, 0x22FD24 direction): eased 75% (x, z) and 50% (y) a frame, or straight there
//      when the direction's height hasn't changed; straight there after a cut (0x22B484 bits 0-2, then cleared).
// Controls: the game's directions belong to the arena, not the camera (up = away from its front view): the pad read
// FUN_00132a50 turns the left stick into direction bits (fighter +0x668: 0x1 up, 0x2 right, 0x4 down, 0x8 left) by its
// angle alone, and 0x258084 (the camera's angle) is only used for drawing. So with a camera from a corner the pad read
// is followed by a turn of those bits and the left stick (+0x674 X, +0x678 Y up) by the camera's angle, while the fight
// camera is the one in use: up on the pad is up on the screen. Fighters the computer plays skip the pad read (+0x5BC bit
// 0), so they are never turned.
//
// "vendetta" (the default) keeps the game's own function, except in a cage match while a team member who has gone over
// the top waits outside (out of play), the arena's outside walls are moved, or a cell match's fighters are on different
// levels: then this file's port with the game's own settings, which leaves that one out of the fighters followed (every
// style does). VENDETTA_CAMERA_VERIFY=1 runs the port with the game's own settings next to the original and reports the
// largest difference (the game keeps the original's result).
// "nomercy" and "wk2" are WWF No Mercy's own wide camera (its Camera Off; the section "WWF No Mercy's camera" below),
// "nomercy" from the front, "wk2" from a corner of the ring (the ring a diamond on screen), the work done in a frame
// turned to that direction (the fighters turned in, the result turned back). Neither goes round the fighters: the
// scripted close-ups of moves stay the game's, and every scripted camera (intros, DEMO scenes, camera modes 1-5 and 99).
//
// The style can change while the game runs: the pause menu's CAMERA row (vendetta_pause.cpp) chooses one when the pause
// closes, and writes it into settings.toml's [graphics] camera line (only that line's value changes), the line the
// settings program reads and writes; a change of that line while the game runs (the settings program) is used within a
// second, from the next picture. VENDETTA_CAMERA set to something else than the file says (a test) keeps the file as it
// is: a style chosen in the pause menu then lasts for that run only.
//
// Hell in a Cell with the fighters followed on different levels (one on the cell's roof or high on its wall, another
// below: their points kSplitHeight or more apart in height): the game's style runs the port, the tilt is the style's level
// one (the game's 12 degrees: from higher up the roof hides the strip behind the cell, from this low one there is seen
// through the ring's ropes), the aim lower in the box (kSplitAim) and the range from its
// farther corner with room (kSplitRoom): the camera looks across at both and frames them whole, the one up high not
// squeezed at the top of the picture, the one below not under the HUD. Everyone on the roof is the game's own (the user: "keep
// games").
#include "ps2_runtime.h"
#include "ps2_runtime_macros.h"
#include "vendetta_cage.h"
#include "vendetta_camera.h"
#include "vendetta_cell.h"
#include "vendetta_walls.h"
#include "runtime/ps2_host_settings.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

namespace vendetta_camera
{
    constexpr uint32_t kFightCamera = 0x1039E0u;
    constexpr uint32_t kFighters = 0x22FE08u;
    constexpr uint32_t kFighterStride = 0xCD8u;
    constexpr uint32_t kMatchKind = 0x2361CEu;  // byte: & 1 two fighters, & 0xC three or four
    constexpr uint32_t kFov = 0x22B468u;        // degrees
    constexpr uint32_t kRoll = 0x22B46Cu;
    constexpr uint32_t kRange = 0x22B470u;
    constexpr uint32_t kTilt = 0x22B474u;
    constexpr uint32_t kAim = 0x22B478u;        // x, y, z
    constexpr uint32_t kFlags = 0x22B484u;      // u16: bits 0-2 = a cut (no easing this frame)
    constexpr uint32_t kCamera = 0x22FD18u;     // position x, y, z; direction x, y, z
    constexpr uint32_t kCameraRoll = 0x22FD50u;
    constexpr uint32_t kEasedPos = 0x22FD30u;   // x, y, z
    constexpr uint32_t kEasedDir = 0x22FD3Cu;   // x, y, z
    constexpr float kPi = 3.14159274f;

    /// A camera style: the game's numbers by default.
    struct Rig
    {
        const char *name = "vendetta";
        float tilt = -12.0f;          // degrees, negative = looking down
        float tiltRopes = -35.0f;     // a fighter near the front or back ropes
        float ropesBack = -41.0f;
        float ropesFront = 20.5f;
        float tiltEase = 0.05f;
        float aimForward = 1.7f;      // how far the aim moves to the front with the tilt
        float aimEaseXZ = 0.5f;
        float aimEaseY = 0.15f;
        float rangeMin = 20.0f;
        float rangeMinTwo = 14.0f;    // with two fighters
        float rangeMax = 75.0f;
        float rangeEase = 0.2f;
        float rangeDeadband = 0.25f;
        float distance = 1.0f;        // x the framing distance
        float floorZ = 100.0f;        // the bottom of the view meets the floor at most here
        float sideX = 75.0f;          // the view's sides at most here
        float aspect = 1.333f;
        float maxY = 140.0f;
        float cameraEaseXZ = 0.75f;
        float cameraEaseY = 0.5f;
        float facing = 0.0f;          // degrees round the ring from the game's own front view (45 = from a corner)
    };

    Rig g_rig;
    constexpr float kSplitHeight = 30.0f; // a cell match's followed points this far apart in height: on different levels
    constexpr float kSplitAim = 0.36f;    // on different levels: the aim this far up the box (the game's half way), the
                                          // one below clear of the HUD at the picture's bottom
    constexpr float kSplitRoom = 1.3f;    // on different levels: the range the box's farther corner from the aim times
                                          // this (the game's nearer corner), both well inside the picture
    constexpr uint32_t kPadRead = 0x132A50u;       // FUN_00132a50(fighter): the fighter's pad, once a frame
    constexpr uint32_t kMatchPadFlags = 0x22FDE4u; // u16: bit 6 = no pad reading
    PS2Runtime::RecompiledFunction g_originalPadRead = nullptr;
    // each fighter's directions as the pad gave them (before the turn below), and the picture's held word after it
    uint32_t g_padDirections[4] = {}, g_turnedHeld[4] = {};
    bool g_turned[4] = {};
    std::atomic<int64_t> g_fightCameraAt{0};       // when the fight camera last ran (steady clock, ms)
    std::atomic<bool> g_ranSince{false};           // it ran since fightCameraRan was last asked
    bool g_verify = false;
    bool g_ownCamera = false; // the default style: the game's own routine, except while a cage's team member waits outside
    PS2Runtime::RecompiledFunction g_original = nullptr;

    float readF(const uint8_t *rdram, uint32_t address)
    {
        const uint32_t bits = Ps2FastRead32(rdram, address);
        float value;
        std::memcpy(&value, &bits, sizeof(value));
        return value;
    }

    void writeF(uint8_t *rdram, uint32_t address, float value)
    {
        uint32_t bits;
        std::memcpy(&bits, &value, sizeof(bits));
        Ps2FastWrite32(rdram, address, bits);
    }

    float degTan(float degrees) { return std::tan(degrees / 180.0f * kPi); }

    struct V3
    {
        float x, y, z;
    };

    float length(V3 v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }

    /// A point turned about the vertical by an angle (sin, cos): into the camera's frame with -angle, back with +angle.
    V3 turned(V3 v, float sinA, float cosA) { return {v.x * cosA + v.z * sinA, v.y, -v.x * sinA + v.z * cosA}; }

    /// The fighters the fight camera follows (FUN_001039e0's step 1; a cage match's team member waiting outside, out of
    /// play, never). As the game's: a fighter followed once in a 3- or 4-fighter match is marked (+0x5B4 bit 15).
    void followedFighters(uint8_t *rdram, bool followed[4])
    {
        const uint8_t kind = Ps2FastRead8(rdram, kMatchKind);
        int stillIn = 0;
        for (uint32_t i = 0; i < 4u; ++i)
        {
            const uint32_t f = kFighters + i * kFighterStride;
            if (static_cast<int32_t>(Ps2FastRead32(rdram, f + 0x30u)) != -1 && (Ps2FastRead8(rdram, f + 0x5BBu) & 0x10u) == 0u &&
                !vendetta_cage::waitingOutside(rdram, f))
                ++stillIn;
        }
        for (uint32_t i = 0; i < 4u; ++i)
        {
            const uint32_t f = kFighters + i * kFighterStride;
            if (static_cast<int32_t>(Ps2FastRead32(rdram, f + 0x30u)) == -1 || vendetta_cage::waitingOutside(rdram, f))
                continue;
            const bool out = (Ps2FastRead8(rdram, f + 0x5BBu) & 0x10u) != 0u;
            if ((kind & 0xCu) == 0u)
                followed[i] = true;
            else if (stillIn < 3)
            {
                const uint16_t marks = Ps2FastRead16(rdram, f + 0x5B4u);
                if (!out)
                {
                    followed[i] = true;
                    Ps2FastWrite16(rdram, f + 0x5B4u, static_cast<uint16_t>(marks | 0x8000u));
                }
                else if ((marks & 0x8000u) != 0u)
                    followed[i] = true;
            }
            else if (!out)
                followed[i] = true;
        }
    }

    /// The port of FUN_001039e0 with a rig's numbers (the comment at the top, step by step).
    void fightCamera(uint8_t *rdram, const Rig &rig)
    {
        const float facing = rig.facing / 180.0f * kPi;
        const float faceSin = std::sin(facing), faceCos = std::cos(facing);
        const auto toFrame = [&](V3 v) { return rig.facing == 0.0f ? v : turned(v, -faceSin, faceCos); };
        const auto toWorld = [&](V3 v) { return rig.facing == 0.0f ? v : turned(v, faceSin, faceCos); };
        const uint16_t flags = Ps2FastRead16(rdram, kFlags);
        const bool eased = (flags & 7u) == 0u;
        const uint8_t kind = Ps2FastRead8(rdram, kMatchKind);

        // 1. the fighters followed
        bool followed[4] = {};
        followedFighters(rdram, followed);

        // 2. their box (and 3. who is near the ropes)
        V3 lo{1000.0f, 1000.0f, 1000.0f};
        V3 hi{-1000.0f, -1000.0f, -1000.0f};
        bool nearRopes = false;
        V3 points[4] = {};
        int count = 0;
        for (uint32_t i = 0; i < 4u; ++i)
        {
            if (!followed[i])
                continue;
            const uint32_t f = kFighters + i * kFighterStride;
            const float z0 = readF(rdram, f + 0xD4u);
            if ((Ps2FastRead16(rdram, f + 0x5ACu) & 0x10u) != 0u && (z0 < rig.ropesBack || z0 > rig.ropesFront))
                nearRopes = true;
            const int32_t state = static_cast<int32_t>(Ps2FastRead32(rdram, f + 0x40u));
            V3 p;
            if (state >= 0 && state < 3)
                p = {readF(rdram, f + 0xCCu), readF(rdram, f + 0xD0u) + 10.0f, z0};
            else if (state == 8)
                p = {readF(rdram, f + 0x15Cu), readF(rdram, f + 0xD0u) + 10.0f, readF(rdram, f + 0x164u)};
            else
                p = {readF(rdram, f + 0x15Cu), readF(rdram, f + 0x160u), readF(rdram, f + 0x164u)};
            p = toFrame(p);
            lo = {std::min(lo.x, p.x), std::min(lo.y, p.y - 10.0f), std::min(lo.z, p.z)};
            hi = {std::max(hi.x, p.x), std::max(hi.y, p.y + 10.0f), std::max(hi.z, p.z)};
            if (count < 4)
                points[count++] = p;
        }

        // 3. the tilt (a cell match with the fighters on different levels: the level one)
        bool split = false;
        if (count >= 2 && vendetta_cell::cellMatch(rdram))
        {
            float low = points[0].y, high = points[0].y;
            for (int i = 1; i < count; ++i)
            {
                low = std::min(low, points[i].y);
                high = std::max(high, points[i].y);
            }
            split = high - low >= kSplitHeight;
        }
        float tilt = nearRopes && !split ? rig.tiltRopes : rig.tilt;
        if (eased)
        {
            const float before = readF(rdram, kTilt);
            tilt = before + (tilt - before) * rig.tiltEase;
        }
        writeF(rdram, kTilt, tilt);
        const float tiltAbs = std::fabs(tilt);

        // 4. the aim
        V3 aim{(lo.x + hi.x) * 0.5f, split ? lo.y + (hi.y - lo.y) * kSplitAim : (lo.y + hi.y) * 0.5f,
               hi.z - (hi.z - lo.z) * 0.5f * (tiltAbs / 90.0f) * rig.aimForward};
        if (eased)
        {
            const V3 before = toFrame({readF(rdram, kAim), readF(rdram, kAim + 4u), readF(rdram, kAim + 8u)});
            aim = {before.x + (aim.x - before.x) * rig.aimEaseXZ, before.y + (aim.y - before.y) * rig.aimEaseY,
                   before.z + (aim.z - before.z) * rig.aimEaseXZ};
        }

        // 5. the range and the distance
        const float reachHi = length({hi.x - aim.x, hi.y - aim.y, hi.z - aim.z});
        const float reachLo = length({lo.x - aim.x, lo.y - aim.y, lo.z - aim.z});
        float reach = split ? std::max(reachHi, reachLo) * kSplitRoom : std::min(reachHi, reachLo);
        reach = std::min(reach, split ? rig.rangeMax * kSplitRoom : rig.rangeMax);
        reach = std::max(reach, (kind & 1u) != 0u ? rig.rangeMinTwo : rig.rangeMin);
        float range = readF(rdram, kRange);
        if (std::fabs(reach - range) >= rig.rangeDeadband)
            range += (reach - range) * rig.rangeEase;
        writeF(rdram, kRange, range);
        const float fov = readF(rdram, kFov);
        const float distance = range / degTan(fov * 0.5f) * rig.distance;
        // the offset (0, 0, distance) tilted
        V3 pos{aim.x, aim.y - distance * std::sin(tilt / 180.0f * kPi), aim.z + distance * std::cos(tilt / 180.0f * kPi)};

        // 6. the arena (an arena's own outside walls moved: their limits, vendetta_walls.cpp)
        float sideLeft = -rig.sideX, sideRight = rig.sideX, frontZ = rig.floorZ;
        vendetta_walls::cameraLimits(sideLeft, sideRight, frontZ);
        const float groundAhead = (pos.y - lo.y) / degTan(tiltAbs + fov * 0.5f);
        float floorZ = pos.z - groundAhead;
        if (floorZ > frontZ)
        {
            const float shift = floorZ - frontZ;
            aim.z -= shift;
            pos.z -= shift;
            floorZ = frontZ;
        }
        const float halfWidth = (pos.z - floorZ) * degTan(fov * 0.5f) * rig.aspect;
        if (pos.x + halfWidth > sideRight)
        {
            const float shift = sideRight - (pos.x + halfWidth);
            aim.x += shift;
            pos.x += shift;
        }
        if (pos.x - halfWidth < sideLeft)
        {
            const float shift = sideLeft - (pos.x - halfWidth);
            aim.x += shift;
            pos.x += shift;
        }
        // back from the camera's frame
        aim = toWorld(aim);
        pos = toWorld(pos);
        writeF(rdram, kAim, aim.x);
        writeF(rdram, kAim + 4u, aim.y);
        writeF(rdram, kAim + 8u, aim.z);
        pos.y = std::min(pos.y, rig.maxY);

        // 7. the camera
        V3 cam = pos;
        if (eased)
        {
            V3 dir{aim.x - pos.x, aim.y - pos.y, aim.z - pos.z};
            const float n = length(dir);
            dir = {dir.x / n, dir.y / n, dir.z / n};
            if (std::fabs(readF(rdram, kEasedDir + 4u) - dir.y) >= 1e-5f)
            {
                const V3 before{readF(rdram, kEasedPos), readF(rdram, kEasedPos + 4u), readF(rdram, kEasedPos + 8u)};
                cam = {before.x + (pos.x - before.x) * rig.cameraEaseXZ, before.y + (pos.y - before.y) * rig.cameraEaseY,
                       before.z + (pos.z - before.z) * rig.cameraEaseXZ};
            }
        }
        writeF(rdram, kEasedPos, cam.x);
        writeF(rdram, kEasedPos + 4u, cam.y);
        writeF(rdram, kEasedPos + 8u, cam.z);
        V3 dir{aim.x - cam.x, aim.y - cam.y, aim.z - cam.z};
        const float n = length(dir);
        dir = {dir.x / n, dir.y / n, dir.z / n};
        writeF(rdram, kEasedDir, dir.x);
        writeF(rdram, kEasedDir + 4u, dir.y);
        writeF(rdram, kEasedDir + 8u, dir.z);
        writeF(rdram, kCamera, cam.x);
        writeF(rdram, kCamera + 4u, cam.y);
        writeF(rdram, kCamera + 8u, cam.z);
        writeF(rdram, kCamera + 12u, dir.x);
        writeF(rdram, kCamera + 16u, dir.y);
        writeF(rdram, kCamera + 20u, dir.z);
        Ps2FastWrite32(rdram, kCameraRoll, Ps2FastRead32(rdram, kRoll));
        Ps2FastWrite16(rdram, kFlags, static_cast<uint16_t>(flags & 0xFFF8u));
    }

    // --- VENDETTA_CAMERA_VERIFY: the port with the game's numbers next to the original ---

    struct Snapshot
    {
        uint8_t low[0x70];                 // 0x22B468 .. 0x22B4D7 (the camera's state)
        uint8_t high[0x40];                // 0x22FD18 .. 0x22FD57 (the camera)
        uint16_t marks[4];                 // each fighter's +0x5B4
    };

    void take(const uint8_t *rdram, Snapshot &s)
    {
        std::memcpy(s.low, rdram + 0x22B468u, sizeof(s.low));
        std::memcpy(s.high, rdram + 0x22FD18u, sizeof(s.high));
        for (uint32_t i = 0; i < 4u; ++i)
            s.marks[i] = Ps2FastRead16(rdram, kFighters + i * kFighterStride + 0x5B4u);
    }

    void put(uint8_t *rdram, const Snapshot &s)
    {
        std::memcpy(rdram + 0x22B468u, s.low, sizeof(s.low));
        std::memcpy(rdram + 0x22FD18u, s.high, sizeof(s.high));
        for (uint32_t i = 0; i < 4u; ++i)
            Ps2FastWrite16(rdram, kFighters + i * kFighterStride + 0x5B4u, s.marks[i]);
    }

    float largestDifference(const Snapshot &a, const Snapshot &b)
    {
        float worst = 0.0f;
        const auto floats = [&](const uint8_t *x, const uint8_t *y, size_t bytes) {
            for (size_t i = 0; i + 4 <= bytes; i += 4)
            {
                float fx, fy;
                std::memcpy(&fx, x + i, 4);
                std::memcpy(&fy, y + i, 4);
                if (std::isfinite(fx) && std::isfinite(fy))
                    worst = std::max(worst, std::fabs(fx - fy));
            }
        };
        floats(a.low, b.low, sizeof(a.low));
        floats(a.high, b.high, sizeof(a.high));
        for (int i = 0; i < 4; ++i)
            if (a.marks[i] != b.marks[i])
                worst = std::max(worst, 1000.0f);
        return worst;
    }

    int64_t nowMs()
    {
        return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    }

    /// The pad read, then (camera from a corner, the fight camera in use, a fighter read from a pad) its directions turned
    /// to the screen: a direction on the pad (right, up) becomes the arena's (right, up) seen from the camera's angle.
    void padRead(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        const uint32_t fighter = getRegU32(ctx, 4);
        const bool reads = (Ps2FastRead16(rdram, kMatchPadFlags) & 0x40u) == 0u && (Ps2FastRead8(rdram, fighter + 0x5BCu) & 1u) == 0u;
        g_originalPadRead(rdram, ctx, runtime);
        const uint32_t index = (fighter - 0x22FE08u) / 0xCD8u;
        if (index < 4u)
        {
            g_padDirections[index] = Ps2FastRead32(rdram, fighter + 0x668u) & 0xFu;
            g_turned[index] = false;
        }
        if (g_rig.facing == 0.0f || !reads || nowMs() - g_fightCameraAt.load() > 150)
            return;
        const float angle = g_rig.facing / 180.0f * kPi;
        const float c = std::cos(angle), sn = std::sin(angle);
        // the direction bits
        uint32_t held = Ps2FastRead32(rdram, fighter + 0x668u);
        const uint32_t dirs = held & 0xFu;
        if (dirs != 0u)
        {
            const float right = ((dirs & 0x2u) ? 1.0f : 0.0f) - ((dirs & 0x8u) ? 1.0f : 0.0f);
            const float up = ((dirs & 0x1u) ? 1.0f : 0.0f) - ((dirs & 0x4u) ? 1.0f : 0.0f);
            const float r = right * c - up * sn;
            const float u = right * sn + up * c;
            const float n = std::sqrt(r * r + u * u);
            uint32_t turned = 0u;
            if (n > 0.0f)
            {
                if (r > 0.38f * n) turned |= 0x2u;
                if (r < -0.38f * n) turned |= 0x8u;
                if (u > 0.38f * n) turned |= 0x1u;
                if (u < -0.38f * n) turned |= 0x4u;
            }
            held = (held & ~0xFu) | turned;
            Ps2FastWrite32(rdram, fighter + 0x668u, held);
            if (index < 4u)
            {
                g_turned[index] = true;
                g_turnedHeld[index] = held;
            }
            Ps2FastWrite32(rdram, fighter + 0x66Cu, (held ^ Ps2FastRead32(rdram, fighter + 0x670u)) & held);
        }
        // the left stick
        const float x = readF(rdram, fighter + 0x674u);
        const float y = readF(rdram, fighter + 0x678u);
        writeF(rdram, fighter + 0x674u, x * c - y * sn);
        writeF(rdram, fighter + 0x678u, x * sn + y * c);
    }

    void followFile(uint8_t *rdram);

    // --- WWF No Mercy's camera (the styles "nomercy" and "wk2") ---
    //
    // A port of WWF No Mercy's (N64, USA v1.0) wide camera FUN_800e3df0, read from its code: the camera of its Options
    // and pause menus' Camera Off (and of its matches of 3 or more). The game's own close-ups of moves play as they
    // always do. The work is done in No Mercy's own units, in a frame with z towards the camera (Vendetta's +z), turned
    // to the style's direction for "wk2" (from a corner). The sizes: No Mercy's mat is 90 high and a standing pelvis 98
    // above the feet, Vendetta's 10.5 and 11.71 (x 0.117), but its ring's posts are at +-230 where Vendetta's mat ends
    // at +-40.25 (x 0.175): Vendetta's ring is about 1.5 times wider for its wrestlers. So the camera's heights and
    // distances and the gaps between the wrestlers are sized by the wrestlers (kUnit: the wrestlers framed as No Mercy
    // frames them), and its test of where they are in the ring (its back part: -280) by the ring (place(): at the same
    // place of Vendetta's ring). No Mercy runs 30 pictures a second and Vendetta 60: each of its 10% steps is
    // 1 - 0.9^0.5 here.
    //   The point followed: each wrestler's pelvis (Vendetta's hips, fighter +0x15C). The box round every followed
    //   pelvis (x, z), their average height; the zoom max(width x 1.4, depth) x 0.01, eased 10%; 9 or more with the box
    //   not in the ring's back part: the whole ring (zoom 14, the target (0, 150, 0)). The eye: x the box's, height
    //   300 + zoom x 40 (from the floor), z the box's + 400 + zoom x 100. The goal held while the eye moves under 80 and
    //   the target under 40; the target's height the average - zoom x 10, held while within 40. Each of the six numbers
    //   eased 10% a picture, straight there once that step is under 0.1 (FUN_800e3cf0).
    // Vendetta's own: the camera cut straight to its goal on the game's cut (bits 0-2 of 0x22B484); after the game's
    // own cameras (a move's close-up) it carries on from where that one left the camera; the view 33 degrees tall (No
    // Mercy's guPerspective; the game's is 30, put back before each match picture, so its own cameras keep theirs).
    // A cage or Hell in a Cell (No Mercy's cage is climbed, never stood on): the eye lifted by how far the lowest
    // followed wrestler stands above the mat (the whole ring's target with it), and the height between them counts as
    // the box's width, so the camera rises with a match on the cell's roof.
    // Wrestlers on different levels there (one climbing or on top, another below: climbing(), onRoof(), or a body still
    // high in the air off it; a lift or the turnbuckle isn't): the wide camera would cut off the one up high and, the two
    // far apart, turn to the whole ring's floor. So from the first step up (levelsGoal): never the whole ring; the camera
    // as near as keeps everyone whole in the picture, the one below clear of the HUD; its look down eased to the level
    // one (12 degrees, the game's: from higher up the cell's roof hides who is under it) with the height between them.
    // Everyone on one level is the wide camera alone.
    namespace nomercy
    {
        constexpr float kUnit = 90.0f / 10.5f;           // No Mercy's units in one of Vendetta's, by the wrestlers' size
        constexpr float kRingUnit = 230.0f / 40.25f;     // the same by the ring's size
        /// A place in No Mercy's ring (280, 400 ...) at the same place of Vendetta's, in this frame's units
        constexpr float place(float v) { return v * kUnit / kRingUnit; }
        constexpr float kEase = 0.0513167f;              // 1 - 0.9^0.5: its 10% a picture at 30 a second, at 60
        constexpr float kViewTall = 33.0f;               // No Mercy's view, degrees tall
        constexpr float kGameView = 30.0f;               // the game's
        constexpr float kMat = 10.5f;                    // Vendetta: the mat
        constexpr float kMatPelvis = kMat + 11.71f;      // a standing pelvis on it
        constexpr uint32_t kMatchCamera = 0x1037A0u;     // FUN_001037a0: the match camera, every match picture

        struct State
        {
            bool live = false;
            float zoom = 16.0f;
            float view = kViewTall; // degrees tall (wider only on different levels, short of room)
            float cur[6] = {};  // eye x, y, z, target x, y, z (No Mercy's units, the frame)
            float goal[6] = {};
            int64_t at = 0;     // when it last ran (ms)
        } g_state;
        PS2Runtime::RecompiledFunction g_originalMatchCamera = nullptr;
        bool g_viewChanged = false; // this file's view (33) left in 0x22B468: the game's put back before the next picture
        bool g_log = false;         // VENDETTA_CAMERALOG=1: a line a second (the zoom, the eye and target)
        int64_t g_loggedAt = 0;

        // on different levels (Vendetta's units; of the picture's half height: 1 = its edge)
        constexpr float kLevelsAll = 10.0f;    // the height between them where everyone is kept in the picture, all of it
        constexpr float kLevelsFlat = 36.0f;   // the height between them where the look down is the level one
        constexpr float kLevelsTilt = 12.0f;   // the level look down, degrees
        constexpr float kLevelsTop = 0.90f;    // the highest head at most this far up the picture
        constexpr float kLevelsBottom = 0.66f; // the lowest feet at most this far down it (the HUD starts about 0.6 down)
        constexpr float kLevelsWider = 1.8f;   // short of room: the view at most this many times wider
        constexpr float kLevelsSide = 0.92f;   // of the picture's half width (4:3: the match's narrowest picture)
        constexpr float kLevelsUnder = 6.0f;   // the look down with the one below behind the cell: seen under its roof
        constexpr float kLevelsRoof = 48.0f;   // a cell's wall climbed: the eye at most this high, under the roof's trusses
        constexpr float kInTheAir = 45.0f;     // hips above this are off the cage or the roof still (no lift gets there)

        /// The corner camera's room in an arena: how far out along its +x and +z it can stand before a wall (9 short of
        /// it), the level look down, degrees, and the farthest from its target: higher and nearer where that corner has a
        /// balcony to look over (The Dragon House, The Bounty Club under its low ceiling) and pillars (Sanctuary). The
        /// game's twelve, measured from their models; any other (a mod's) the nearest walls of most of them.
        struct Room
        {
            float x, z, tilt = kLevelsTilt, farthest = 1000.0f;
        };
        Room roomFor(uint8_t *rdram)
        {
            constexpr uint32_t kVenue = 0x296600u; // the renderer's venue
            constexpr float kOpen = 320.0f;
            static constexpr Room kRooms[12] = {
                {127.0f, kOpen, 16.0f, 105.0f},  // The Bounty Club
                {kOpen, kOpen},                  // The Junkyard
                {kOpen, 184.0f},                 // The Warehouse
                {kOpen, kOpen},                  // Grimeyville
                {166.0f, kOpen, 30.0f, 185.0f},  // The Dragon House
                {kOpen, kOpen},                  // Da Bridge
                {163.0f, kOpen},                 // Club Luda
                {163.0f, kOpen},                 // The Face Club
                {163.0f, kOpen},                 // The Face Club After Hours
                {190.0f, 178.0f, 26.0f, 135.0f}, // Sanctuary
                {197.0f, kOpen},                 // Def Jam
                {287.0f, kOpen},                 // Def Jam Vendetta
            };
            const uint32_t venue = Ps2FastRead32(rdram, kVenue);
            return venue < 12u ? kRooms[venue] : Room{163.0f, 178.0f};
        }

        float smooth(float v, float from, float to)
        {
            const float s = std::clamp((v - from) / (to - from), 0.0f, 1.0f);
            return s * s * (3.0f - 2.0f * s);
        }

        void ease(float &cur, float goal)
        {
            if (std::fabs(cur - goal) * 0.1f >= 0.1f)
                cur -= (cur - goal) * kEase;
            else
                cur = goal;
        }

        // The wide camera's goal (FUN_800e3df0, the rings' numbers). On different levels never the whole ring, and no
        // holds (levelsGoal has its own)
        void wideGoal(const V3 *p, int count, bool tall, bool cut, float lift, bool levels, float out[6])
        {
            V3 lo = p[0], hi = p[0];
            float sumY = 0.0f;
            for (int i = 0; i < count; ++i)
            {
                lo = {std::min(lo.x, p[i].x), std::min(lo.y, p[i].y), std::min(lo.z, p[i].z)};
                hi = {std::max(hi.x, p[i].x), std::max(hi.y, p[i].y), std::max(hi.z, p[i].z)};
                sumY += p[i].y;
            }
            float avgY = sumY / float(count);
            float x = (lo.x + hi.x) * 0.5f, z = (lo.z + hi.z) * 0.5f;
            float size = std::max((hi.x - lo.x) * 1.4f, hi.z - lo.z);
            if (tall)
                size = std::max(size, hi.y - lo.y);
            float zoom = size * 0.01f;
            if (zoom >= 9.0f && z >= place(-280.0f) && !levels)
            {
                avgY = 150.0f + lift;
                zoom = 14.0f;
                x = z = 0.0f;
            }
            g_state.zoom = cut ? zoom : g_state.zoom - (g_state.zoom - zoom) * kEase;
            const float eyeZ = z + 400.0f + g_state.zoom * 100.0f, eyeY = g_state.zoom * 40.0f + 300.0f + lift;
            const float *cur = g_state.cur;
            float *goal = g_state.goal;
            // the holds: the goal kept while the eye moves under 80 and the target under 40
            const bool eyeStill = std::sqrt((cur[0] - x) * (cur[0] - x) + (cur[2] - eyeZ) * (cur[2] - eyeZ)) < 80.0f;
            const bool aimStill = std::sqrt((cur[3] - x) * (cur[3] - x) + (cur[5] - z) * (cur[5] - z)) < 40.0f;
            if (cut || levels || !(eyeStill && aimStill))
                out[0] = x, out[1] = eyeY, out[2] = eyeZ, out[3] = x, out[5] = z;
            else
                out[0] = goal[0], out[1] = goal[1], out[2] = goal[2], out[3] = goal[3], out[5] = goal[5];
            const float aimY = avgY - g_state.zoom * 10.0f;
            out[4] = !cut && !levels && std::fabs(cur[4] - aimY) < 40.0f ? goal[4] : aimY;
        }

        /// Wrestlers on different levels: the wide camera's goal (No Mercy's units, the frame) made to keep every one of
        /// them in the picture. hips: theirs, the frame, Vendetta's units; high: who is up; rise: the height between them;
        /// cell: a cell match; facing: the style's direction, degrees.
        void levelsGoal(uint8_t *rdram, const V3 *hips, const bool *high, int count, float rise, bool cell, float facing, bool cut,
                        float out[6], float &view)
        {
            const float all = smooth(rise, 0.0f, kLevelsAll), flat = smooth(rise, kLevelsAll, kLevelsFlat);
            V3 eye{out[0] / kUnit, out[1] / kUnit, out[2] / kUnit}, aim{out[3] / kUnit, out[4] / kUnit, out[5] / kUnit};
            const V3 back{eye.x - aim.x, eye.y - aim.y, eye.z - aim.z};
            const float wideDistance = length(back);
            const float wideTilt = std::atan2(back.y, std::sqrt(back.x * back.x + back.z * back.z));
            float farthest = 0.0f; // the one below farthest behind the ring's middle
            for (int i = 0; i < count; ++i)
                if (!high[i])
                    farthest = std::max(farthest, -hips[i].z);
            const Room room = facing == 0.0f ? Room{0.0f, 0.0f} : roomFor(rdram);
            float level = room.tilt;
            if (cell && level > kLevelsUnder && level <= kLevelsTilt)
                level += (kLevelsUnder - level) * smooth(farthest, 40.0f, 65.0f);
            float tilt = wideTilt + (level / 180.0f * kPi - wideTilt) * flat;
            const float highest = cell ? kLevelsRoof + 8.0f * flat + 200.0f * smooth(flat, 0.7f, 1.0f) : 1e9f; // (off as the climber gets to the roof)
            float s = std::sin(tilt), c = std::cos(tilt);

            // every body's corners from the wide camera's target: across, up the picture and away from the camera
            struct Corner
            {
                float across, up, away;
            } top[4], bottom[4];
            const auto seenAt = [&](float down) {
                s = std::sin(down), c = std::cos(down);
                for (int i = 0; i < count; ++i)
                {
                    const float x = hips[i].x - aim.x, z = hips[i].z - aim.z;
                    const float head = hips[i].y + (high[i] ? 13.0f : 11.0f) - aim.y; // (a climber's arms are up)
                    const float feet = std::max(0.0f, hips[i].y - 12.0f) - aim.y;
                    top[i] = {x, head * c - z * s, -head * s - z * c};
                    bottom[i] = {x, feet * c - z * s, -feet * s - z * c};
                }
            };
            seenAt(tilt);
            const float half = degTan(kViewTall * 0.5f);
            constexpr float kBody = 6.0f; // half a body's width

            // the nearest that holds them all (for a head and a pair of feet, for a left and a right side), the view
            // `wider` times No Mercy's
            const auto nearestAt = [&](float wider) {
                const float up = half * wider * kLevelsTop, down = half * wider * kLevelsBottom;
                const float side = half * wider * 4.0f / 3.0f * kLevelsSide;
                float nearest = 1.0f;
                for (int i = 0; i < count; ++i)
                    for (int k = 0; k < count; ++k)
                    {
                        nearest = std::max(nearest, (top[i].up - bottom[k].up - up * top[i].away - down * bottom[k].away) / (up + down));
                        for (const Corner &a : {top[i], bottom[i]})
                            for (const Corner &b : {top[k], bottom[k]})
                                nearest = std::max(nearest, (a.across - b.across + 2.0f * kBody - side * (a.away + b.away)) / (2.0f * side));
                    }
                return nearest;
            };
            float nearest = nearestAt(1.0f);
            float distance = nearest + std::max(0.0f, wideDistance - nearest) * (1.0f - flat);
            distance = std::min(distance, room.farthest);

            // where the picture's middle may be at that distance, and there the nearest to the wide camera's; from a corner
            // nearer where a wall of the arena's is in the way, and the view then as much wider as holds them all
            const float faceSin = std::sin(facing / 180.0f * kPi), faceCos = std::cos(facing / 180.0f * kPi);
            float wider = 1.0f;
            V3 newAim{}, newEye{};
            for (int pass = 0; pass < 12; ++pass)
            {
                wider = 1.0f;
                if (distance < nearest)
                {
                    float enough = kLevelsWider;
                    for (int step = 0; step < 12; ++step)
                    {
                        const float middle = (wider + enough) * 0.5f;
                        (nearestAt(middle) <= distance ? enough : wider) = middle;
                    }
                    wider = enough;
                }
                const float up = half * wider * kLevelsTop, down = half * wider * kLevelsBottom;
                const float side = half * wider * 4.0f / 3.0f * kLevelsSide;
                float upFrom = -1e9f, upTo = 1e9f, acrossFrom = -1e9f, acrossTo = 1e9f;
                for (int i = 0; i < count; ++i)
                {
                    upFrom = std::max(upFrom, top[i].up - up * (distance + top[i].away));
                    upTo = std::min(upTo, bottom[i].up + down * (distance + bottom[i].away));
                    for (const Corner &a : {top[i], bottom[i]})
                    {
                        acrossFrom = std::max(acrossFrom, a.across + kBody - side * (distance + a.away));
                        acrossTo = std::min(acrossTo, a.across - kBody + side * (distance + a.away));
                    }
                }
                const float v = upFrom >= upTo ? upFrom : std::clamp(0.0f, upFrom, upTo);
                const float u = acrossFrom >= acrossTo ? (acrossFrom + acrossTo) * 0.5f : std::clamp(0.0f, acrossFrom, acrossTo);
                newAim = {aim.x + u, aim.y + v * c, aim.z - v * s};
                newEye = {newAim.x, newAim.y + distance * s, newAim.z + distance * c};
                if (newEye.y > highest + 0.5f && tilt > 0.0f)
                {
                    tilt = std::max(0.0f, tilt - (newEye.y - highest) / distance);
                    seenAt(tilt);
                    nearest = nearestAt(1.0f);
                    distance = std::min(std::max(distance, nearest), room.farthest);
                    continue;
                }
                if (facing == 0.0f)
                    break;
                const V3 world = turned(newEye, faceSin, faceCos);
                const float over = std::max(world.x - room.x, world.z - room.z);
                if (over <= 0.1f || distance <= 60.0f)
                    break;
                distance = std::max(60.0f, distance - over / (c * std::max(faceSin, faceCos)));
            }
            const float made[6] = {newEye.x * kUnit, newEye.y * kUnit, newEye.z * kUnit,
                                   newAim.x * kUnit, newAim.y * kUnit, newAim.z * kUnit};
            for (int k = 0; k < 6; ++k)
                out[k] += (made[k] - out[k]) * all;
            view = kViewTall + (std::atan(half * wider) * 360.0f / kPi - kViewTall) * all;

            // small moves (a stance's sway) leave the camera still
            const float *goal = g_state.goal;
            const auto apart = [&](int k) {
                return length({out[k] - goal[k], out[k + 1] - goal[k + 1], out[k + 2] - goal[k + 2]}) / kUnit;
            };
            if (!cut && apart(0) < 2.5f && apart(3) < 1.5f)
                std::copy(goal, goal + 6, out);
        }

        /// No Mercy's camera for this picture, from the style's direction (facing, degrees round the ring).
        void camera(uint8_t *rdram, float facing)
        {
            const float angle = facing / 180.0f * kPi;
            const float faceSin = std::sin(angle), faceCos = std::cos(angle);
            const auto toFrame = [&](V3 v) { return facing == 0.0f ? v : turned(v, -faceSin, faceCos); };
            const auto toWorld = [&](V3 v) { return facing == 0.0f ? v : turned(v, faceSin, faceCos); };
            const uint16_t flags = Ps2FastRead16(rdram, kFlags);
            const int64_t now = nowMs();
            const bool fresh = g_state.live && now - g_state.at <= 100;
            bool cut = (flags & 7u) != 0u || !g_state.live || now - g_state.at > 3000;

            bool followed[4] = {};
            followedFighters(rdram, followed);
            const bool cage = vendetta_cage::cageMatch(rdram) || vendetta_cell::cellMatch(rdram);
            V3 points[4] = {}, hipsAt[4] = {};
            bool high[4] = {};
            int count = 0;
            float lowest = 1e9f, levelLow = 1e9f, levelHigh = 0.0f; // (the levels: above a standing one on the mat)
            // someone on the cell's roof: a climber still counts as below (its level the floor's) until it is up there too,
            // so the camera keeps everyone whole and level until the last is on the roof (near the top a climber counted
            // as nearly up: the camera went to the roof's, close round them, the climber seen through the mesh and the
            // trusses below the roof's edge; the user, 2026-12-13: "the camera should only go like in-ring once all are
            // on the roof")
            bool someoneOnRoof = false;
            for (uint32_t i = 0; i < 4u && cage; ++i)
                someoneOnRoof = someoneOnRoof || (followed[i] && vendetta_cell::onRoof(rdram, kFighters + i * kFighterStride));
            for (uint32_t i = 0; i < 4u; ++i)
            {
                if (!followed[i])
                    continue;
                const uint32_t f = kFighters + i * kFighterStride;
                const V3 hips{readF(rdram, f + 0x15Cu), readF(rdram, f + 0x160u), readF(rdram, f + 0x164u)};
                lowest = std::min(lowest, hips.y);
                const V3 p = toFrame(hips);
                points[count] = {p.x * kUnit, p.y * kUnit, p.z * kUnit};
                hipsAt[count] = p;
                const bool roof = cage && vendetta_cell::onRoof(rdram, f); // (all there on one level, whatever their pose)
                high[count] = roof || (cage && (vendetta_cage::climbing(rdram, f) || hips.y > kInTheAir));
                const float level = roof ? vendetta_cell::roofHeight() - kMat
                                    : high[count] && !someoneOnRoof ? std::max(0.0f, hips.y - kMatPelvis) : 0.0f;
                if (someoneOnRoof && !roof)
                    lowest = std::min(lowest, kMatPelvis); // (the camera's lift from the floor's, as for one below)
                levelLow = std::min(levelLow, level);
                levelHigh = std::max(levelHigh, level);
                ++count;
            }
            if (count == 0)
                return;
            const float rise = levelHigh - levelLow;
            const bool levels = rise > 0.0f;
            const float lift = cage ? std::max(0.0f, lowest - kMatPelvis) * kUnit : 0.0f;

            // the game's own camera since the last picture (a move's close-up): carry on from where it left the camera
            if (g_state.live && !fresh && !cut)
            {
                const V3 eye = toFrame({readF(rdram, kCamera), readF(rdram, kCamera + 4u), readF(rdram, kCamera + 8u)});
                const V3 dir = toFrame({readF(rdram, kCamera + 12u), readF(rdram, kCamera + 16u), readF(rdram, kCamera + 20u)});
                const float *goal = g_state.goal;
                const float reach = std::sqrt((goal[0] - goal[3]) * (goal[0] - goal[3]) + (goal[1] - goal[4]) * (goal[1] - goal[4]) +
                                              (goal[2] - goal[5]) * (goal[2] - goal[5]));
                const V3 e{eye.x * kUnit, eye.y * kUnit, eye.z * kUnit};
                const float values[6] = {e.x, e.y, e.z, e.x + dir.x * reach, e.y + dir.y * reach, e.z + dir.z * reach};
                std::copy(values, values + 6, g_state.cur);
            }

            float next[6], view = kViewTall;
            wideGoal(points, count, cage, cut, lift, levels, next);
            if (levels)
                levelsGoal(rdram, hipsAt, high, count, rise, vendetta_cell::cellMatch(rdram), facing, cut, next, view);
            g_state.view = cut ? view : g_state.view + (view - g_state.view) * kEase;
            std::copy(next, next + 6, g_state.goal);
            for (int k = 0; k < 6; ++k)
            {
                if (cut)
                    g_state.cur[k] = g_state.goal[k];
                else
                    ease(g_state.cur[k], g_state.goal[k]);
            }
            g_state.live = true;
            g_state.at = now;
            if (g_log && now - g_loggedAt >= 1000)
            {
                g_loggedAt = now;
                const float *e = g_state.cur;
                std::cerr << "[camera] nomercy followed " << count << " zoom " << g_state.zoom
                          << " eye " << e[0] / kUnit << "," << e[1] / kUnit << "," << e[2] / kUnit << " target " << e[3] / kUnit
                          << "," << e[4] / kUnit << "," << e[5] / kUnit << (cut ? " cut" : "") << (lift > 0.0f ? " lifted" : "");
                if (levels)
                    std::cerr << " levels " << rise << " view " << g_state.view;
                std::cerr << std::endl;
            }

            // into the game's camera
            const float *c = g_state.cur;
            const V3 eye = toWorld({c[0] / kUnit, c[1] / kUnit, c[2] / kUnit});
            const V3 aim = toWorld({c[3] / kUnit, c[4] / kUnit, c[5] / kUnit});
            V3 dir{aim.x - eye.x, aim.y - eye.y, aim.z - eye.z};
            const float n = length(dir);
            if (n <= 0.0f)
                return;
            dir = {dir.x / n, dir.y / n, dir.z / n};
            writeF(rdram, kAim, aim.x);
            writeF(rdram, kAim + 4u, aim.y);
            writeF(rdram, kAim + 8u, aim.z);
            writeF(rdram, kEasedPos, eye.x);
            writeF(rdram, kEasedPos + 4u, eye.y);
            writeF(rdram, kEasedPos + 8u, eye.z);
            writeF(rdram, kEasedDir, dir.x);
            writeF(rdram, kEasedDir + 4u, dir.y);
            writeF(rdram, kEasedDir + 8u, dir.z);
            writeF(rdram, kCamera, eye.x);
            writeF(rdram, kCamera + 4u, eye.y);
            writeF(rdram, kCamera + 8u, eye.z);
            writeF(rdram, kCamera + 12u, dir.x);
            writeF(rdram, kCamera + 16u, dir.y);
            writeF(rdram, kCamera + 20u, dir.z);
            Ps2FastWrite32(rdram, kCameraRoll, Ps2FastRead32(rdram, kRoll));
            writeF(rdram, kFov, g_state.view);
            g_viewChanged = true;
            Ps2FastWrite16(rdram, kFlags, static_cast<uint16_t>(flags & 0xFFF8u));
        }

        /// FUN_001037a0, the match camera: the game's own view (30) put back first, so its own cameras (a move's
        /// close-up, the scripted ones) keep theirs; the fight camera's part sets No Mercy's again. Not while the pause
        /// menu is open (0x22FDE4 & 6 == 2): the fight camera isn't run then and the picture stays as it was, its view
        /// and the camera's place kept (fresh, so it carries on gliding after the pause, no cut)
        void matchCamera(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            constexpr uint32_t kMatchFlags = 0x22FDE4u;
            const bool paused = (Ps2FastRead16(rdram, kMatchFlags) & 6u) == 2u;
            if (paused && g_state.live)
                g_state.at = nowMs();
            if (g_viewChanged && !paused)
            {
                writeF(rdram, kFov, kGameView);
                g_viewChanged = false;
            }
            g_originalMatchCamera(rdram, ctx, runtime);
        }
    }

    extern int g_style; // the style in use (below)

    bool noMercyStyle(int style) { return style == kNoMercy || style == kWk2; }

    /// A cell match with fighters on different levels (the port's own test, step 3, on every fighter still in it): the
    /// default style runs the port then
    bool cellLevelsSplit(uint8_t *rdram)
    {
        if (!vendetta_cell::cellMatch(rdram))
            return false;
        float low = 1e9f, high = -1e9f;
        int count = 0;
        for (uint32_t i = 0; i < 4u; ++i)
        {
            const uint32_t f = kFighters + i * kFighterStride;
            if (static_cast<int32_t>(Ps2FastRead32(rdram, f + 0x30u)) == -1 || (Ps2FastRead8(rdram, f + 0x5BBu) & 0x10u) != 0u ||
                vendetta_cage::waitingOutside(rdram, f))
                continue;
            const int32_t state = static_cast<int32_t>(Ps2FastRead32(rdram, f + 0x40u));
            const float y = (state >= 0 && state < 3) || state == 8 ? readF(rdram, f + 0xD0u) + 10.0f : readF(rdram, f + 0x160u);
            low = std::min(low, y);
            high = std::max(high, y);
            ++count;
        }
        return count >= 2 && high - low >= kSplitHeight;
    }

    void replacement(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        g_fightCameraAt.store(nowMs());
        g_ranSince.store(true);
        followFile(rdram);
        if (g_verify)
        {
            static uint64_t frames = 0;
            static float worst = 0.0f;
            Snapshot before, original, port;
            take(rdram, before);
            g_original(rdram, ctx, runtime);
            take(rdram, original);
            put(rdram, before);
            fightCamera(rdram, Rig{});
            take(rdram, port);
            put(rdram, original); // the game goes on with the original's camera
            worst = std::max(worst, largestDifference(original, port));
            if (++frames % 600u == 0u)
            {
                std::cerr << "[camera] verify: " << frames << " frames, the largest difference " << worst << std::endl;
                worst = 0.0f;
            }
            return;
        }
        // the default style: the game's own camera (its routine as the last call: it returns to the caller itself),
        // unless a cage match's team member waits outside, the arena's outside walls are moved (its limits) or a cell
        // match's fighters are on different levels
        if (g_ownCamera && !vendetta_cage::anyoneWaiting(rdram) && !vendetta_walls::moved() && !cellLevelsSplit(rdram))
        {
            g_original(rdram, ctx, runtime);
            return;
        }
        // No Mercy's wide camera, from the front ("nomercy") or from a corner ("wk2")
        if (noMercyStyle(g_style))
            nomercy::camera(rdram, g_rig.facing);
        else
            fightCamera(rdram, g_rig);
        ctx->pc = getRegU32(ctx, 31);
    }

    Rig rigFor(const std::string &style)
    {
        Rig rig;
        if (style == "nomercy")
            rig.name = "nomercy"; // (No Mercy's own camera, not a rig: nomercy::camera)
        else if (style == "wk2")
        {
            // In the style of Wrestle Kingdom 2: No Mercy's wide camera from a corner of the ring all match (the ring a
            // diamond on screen), with the controls turned to match.
            rig.name = "wk2";
            rig.facing = 45.0f;
        }
        return rig;
    }

    // --- the style chosen while the game runs (the pause menu's CAMERA row, vendetta_pause.cpp), kept in settings.toml ---

    const char *const kStyleNames[kStyles] = {"vendetta", "nomercy", "wk2"};
    int g_style = kVendetta;
    bool g_followFile = false;                    // settings.toml's camera line is the style's home (no switch pinned it)
    std::filesystem::path g_file;                 // settings.toml
    std::filesystem::file_time_type g_fileTime{}; // when it was last read or written
    int64_t g_fileCheckedAt = 0;

    int styleOf(const std::string &name)
    {
        for (int i = 0; i < kStyles; ++i)
            if (name == kStyleNames[i])
                return i;
        return -1;
    }

    std::string trimmed(const std::string &text)
    {
        const size_t first = text.find_first_not_of(" \t\r");
        if (first == std::string::npos)
            return {};
        return text.substr(first, text.find_last_not_of(" \t\r") - first + 1);
    }

    std::string lowered(std::string text)
    {
        for (char &c : text)
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return text;
    }

    bool readText(const std::filesystem::path &file, std::string &text)
    {
        std::ifstream in(file, std::ios::binary);
        if (!in)
            return false;
        std::ostringstream content;
        content << in.rdbuf();
        text = content.str();
        return true;
    }

    // The [graphics] camera line in a settings file's text: where its value starts and ends (the quotes included), the
    // section's end (where a missing line goes), or npos.
    struct CameraLine
    {
        size_t valueBegin = std::string::npos, valueEnd = std::string::npos;
        size_t sectionEnd = std::string::npos; // after the [graphics] section's last line that isn't empty
        std::string value;                     // unquoted
    };

    CameraLine findCameraLine(const std::string &text)
    {
        CameraLine found;
        std::string section;
        for (size_t begin = 0; begin < text.size();)
        {
            size_t end = text.find('\n', begin);
            if (end == std::string::npos)
                end = text.size();
            const std::string line = text.substr(begin, end - begin);
            const size_t hash = line.find('#');
            const std::string body = line.substr(0, hash);
            const std::string bare = trimmed(body);
            if (!bare.empty() && bare.front() == '[' && bare.back() == ']')
                section = lowered(trimmed(bare.substr(1, bare.size() - 2)));
            else if (section == "graphics")
            {
                if (!bare.empty())
                    found.sectionEnd = std::min(end + 1, text.size());
                const size_t equals = body.find('=');
                if (equals != std::string::npos && lowered(trimmed(body.substr(0, equals))) == "camera")
                {
                    const size_t first = body.find_first_not_of(" \t", equals + 1);
                    const size_t last = body.find_last_not_of(" \t\r");
                    if (first != std::string::npos && last != std::string::npos && last >= first)
                    {
                        found.valueBegin = begin + first;
                        found.valueEnd = begin + last + 1;
                        std::string value = body.substr(first, last - first + 1);
                        if (value.size() >= 2 && value.front() == '"' && value.back() == '"')
                            value = value.substr(1, value.size() - 2);
                        found.value = lowered(trimmed(value));
                    }
                }
            }
            begin = end + 1;
        }
        return found;
    }

    // the camera line's style in the file, or -1 (no file, no line, not a style)
    int styleInFile(const std::filesystem::path &file)
    {
        std::string text;
        if (file.empty() || !readText(file, text))
            return -1;
        return styleOf(findCameraLine(text).value);
    }

    // The camera line given a style: only its value changed (spacing, its comment and every other line as they were);
    // a missing line added at the end of [graphics], a missing [graphics] at the end. Written beside it and moved over
    // it, as the settings program writes the file.
    bool writeStyle(const std::filesystem::path &file, int style)
    {
        std::string text;
        if (!readText(file, text))
            return false;
        const std::string quoted = std::string("\"") + kStyleNames[style] + "\"";
        const CameraLine line = findCameraLine(text);
        const std::string newline = text.find("\r\n") != std::string::npos ? "\r\n" : "\n";
        if (line.valueBegin != std::string::npos)
        {
            if (text.compare(line.valueBegin, line.valueEnd - line.valueBegin, quoted) == 0)
                return true;
            text.replace(line.valueBegin, line.valueEnd - line.valueBegin, quoted);
        }
        else if (line.sectionEnd != std::string::npos)
            text.insert(line.sectionEnd, "camera = " + quoted + newline);
        else
        {
            if (!text.empty() && text.back() != '\n')
                text += newline;
            text += newline + "[graphics]" + newline + "camera = " + quoted + newline;
        }
        std::filesystem::path temp = file;
        temp += ".new";
        {
            std::ofstream out(temp, std::ios::binary);
            if (!out || !(out << text) || !out.flush())
                return false;
        }
        std::error_code error;
        std::filesystem::rename(temp, file, error);
        if (error)
            std::filesystem::remove(temp, error);
        return !error;
    }

    void useStyle(uint8_t *rdram, int style)
    {
        g_style = style;
        g_rig = rigFor(kStyleNames[style]);
        g_ownCamera = style == kVendetta && !g_verify;
        if (rdram) // the camera cut straight to the new style (no easing from the old one's place)
            Ps2FastWrite16(rdram, kFlags, static_cast<uint16_t>(Ps2FastRead16(rdram, kFlags) | 0x1u));
    }

    // Once a second while matches run: a change of settings.toml's camera line (the settings program, or a hand edit)
    // used from the next picture. Not while the pause menu is open (its CAMERA row has the say then).
    void followFile(uint8_t *rdram)
    {
        if (!g_followFile || g_verify)
            return;
        const int64_t now = nowMs();
        if (now - g_fileCheckedAt < 1000)
            return;
        g_fileCheckedAt = now;
        constexpr uint32_t kMatchFlags = 0x22FDE4u; // bit 1: the pause menu is open
        if (Ps2FastRead32(rdram, kMatchFlags) & 0x2u)
            return;
        std::error_code error;
        const auto time = std::filesystem::last_write_time(g_file, error);
        if (error || time == g_fileTime)
            return;
        g_fileTime = time;
        const int style = styleInFile(g_file);
        const int wanted = style < 0 ? kVendetta : style;
        if (wanted == g_style)
            return;
        useStyle(rdram, wanted);
        std::cerr << "[camera] settings.toml changed: style " << kStyleNames[wanted] << std::endl;
    }

    void install(PS2Runtime &runtime)
    {
        const char *style = std::getenv("VENDETTA_CAMERA");
        const char *verify = std::getenv("VENDETTA_CAMERA_VERIFY");
        g_verify = verify && *verify && verify[0] != '0';
        const std::string chosen = style && *style ? style : "vendetta";
        g_original = runtime.lookupFunction(kFightCamera);
        if (!g_original)
        {
            std::cerr << "[camera] the fight camera 0x1039E0 isn't recompiled: the game's own camera" << std::endl;
            return;
        }
        // the switch (settings.toml's line fills it in when it isn't set) gives the style at start; the file stays its
        // home unless the switch says something else than the file (a test's own camera)
        const int start = styleOf(chosen);
        useStyle(nullptr, start < 0 ? kVendetta : start);
        g_style = start < 0 ? kVendetta : start;
        if (start < 0)
            g_rig = rigFor(chosen); // (an unknown name: the game's numbers, as before)
        g_file = ps2_host_settings::get().file;
        if (!g_file.empty())
        {
            const int inFile = styleInFile(g_file);
            g_followFile = (inFile < 0 ? kVendetta : inFile) == g_style;
            std::error_code error;
            g_fileTime = std::filesystem::last_write_time(g_file, error);
        }
        runtime.replaceFunction(kFightCamera, replacement);
        nomercy::g_log = std::getenv("VENDETTA_CAMERALOG") && std::getenv("VENDETTA_CAMERALOG")[0] == '1';
        if (!g_verify)
        {
            nomercy::g_originalMatchCamera = runtime.lookupFunction(nomercy::kMatchCamera);
            if (nomercy::g_originalMatchCamera)
                runtime.replaceFunction(nomercy::kMatchCamera, nomercy::matchCamera);
        }
        if (!g_verify)
        {
            g_originalPadRead = runtime.lookupFunction(kPadRead);
            if (g_originalPadRead)
                runtime.replaceFunction(kPadRead, padRead);
        }
        if (!g_followFile)
            std::cerr << "[camera] " << (g_file.empty() ? "no settings file" : "VENDETTA_CAMERA set")
                      << ": a style chosen in the pause menu is kept for this run only" << std::endl;
        if (g_ownCamera)
            return; // (nothing to say: the game's own)
        std::cerr << "[camera] " << (g_verify ? "verify: the port against the game's own camera" : "style: ")
                  << (g_verify ? "" : g_rig.name) << std::endl;
    }
}

int vendetta_camera::style() { return g_style; }

bool vendetta_camera::fightCameraRan() { return g_ranSince.exchange(false); }

void vendetta_camera::chooseStyle(uint8_t *rdram, int style, bool save)
{
    if (style < 0 || style >= kStyles || !g_original)
        return;
    if (style != g_style)
    {
        useStyle(rdram, style);
        std::cerr << "[camera] style: " << kStyleNames[style] << " (the pause menu)" << std::endl;
    }
    if (!save || !g_followFile || styleInFile(g_file) == style)
        return;
    if (writeStyle(g_file, style))
    {
        std::error_code error;
        g_fileTime = std::filesystem::last_write_time(g_file, error);
        std::cerr << "[camera] settings.toml: camera = \"" << kStyleNames[style] << "\"" << std::endl;
    }
    else
        std::cerr << "[camera] settings.toml couldn't be written: the style is kept for this run only" << std::endl;
}

void installVendettaCamera(PS2Runtime &runtime) { vendetta_camera::install(runtime); }

uint32_t vendetta_camera::padDirections(uint8_t *rdram, uint32_t fighter)
{
    const uint32_t index = (fighter - 0x22FE08u) / 0xCD8u, held = Ps2FastRead32(rdram, fighter + 0x668u);
    // the turn's own word still there (this picture's pad read turned it): the pad's directions before it
    if (index < 4u && g_turned[index] && held == g_turnedHeld[index])
        return g_padDirections[index];
    return held & 0xFu;
}
