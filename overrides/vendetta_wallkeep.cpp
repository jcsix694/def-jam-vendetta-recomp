// Def Jam Vendetta (USA, SLUS-20639) - bodies kept off the walls of ours when a move carries them: the hips and the limbs.
// Copied into ps2xRuntime/src/runner/ by tools/sync_generated.py; edit this file in the repo's overrides/ folder.
//
// The game's walls hold a body only through its wall push, which each state asks for every picture (the edge request
// +0x764, cleared at 0x11AC24 for every fighter, set by the states that want it): walking, running, standing, the box
// round the hips (+-4.5) is held. A move that carries a body (grapples and throws after their f4 frame, falls out of the
// ring, dives) asks for no push, so it can take a body, or a part of it, through a wall: a whole body through an extra
// wall of an arena or the cell, an arm or a leg through the cell's or the cage's mesh.
// The picture (FUN_0011a038): the wrestlers drawn first (FUN_001b1b20: the bones' world matrices from the locals +0x90
// and the world matrix W as the last fight step left them), then the fight step FUN_0011aa70 (the body points
// +0x150 + 12k, k 0-19, copied from those matrices first, then the states, then the clip step FUN_00131528: a new pose,
// the head turn FUN_00118428, the replay recorder FUN_00134a40). So the points the step starts from are the pose being
// drawn, and the pose the coming picture draws is made at the step's end. Here, right before the recorder (the clip
// step and the head turn done), the coming picture's body points are worked out from the new pose as the draw will
// (W scaled by the model's +0x08, each bone's local times its parent's world, the 20 point bones of 0x236A48), so a move
// that puts an arm through the wall is put right before that picture is ever drawn. The walls are named at the
// picture's start (before FUN_0011a600, the match's logic): each wall source names, for each fighter, the walls it is
// kept off (vendetta_cell.cpp: the cell's pieces on its side, the doorway open once broken; vendetta_cage.cpp: a cage's
// sides, everyone in the ring inside; vendetta_walls.cpp: an arena's own walls, inside the outside walls, outside a
// closed shape, on its own side of a line); a fighter whose state changed in between is left to the next picture.
// A fighter is moved back (the anchor +0xCC / +0xD4, points 1-19 as FUN_0013e130 moves them, the place +0x138 / +0x140
// and W's place, which the draw uses) when
// - its hips (point 1) are within the wall's keep (4; a cage's 0) of a wall, or past it, within the wall's stretch (any
//   fighter: a walker is held by the push at 4.5, so it is never moved by this), and
// - any of its points 2-19 below the wall's top is more than kTouch past the wall (a hand flat on the mesh is let touch
//   it; kTouchHeld for a body the walls' push holds this picture: walking, standing, striking, a whipped runner crashing
//   into the wall, state 66), by at most kLimbStep a picture;
// a wall holds a place within its stretch; a closed shape (a cage, an arena's outside walls kept inside; a pillar kept
// outside) is judged as a whole, a place wrong only on its wrong side, put right through its nearest side; the one it
// holds or is held by (both carried by a move, hips within kTogether, nothing between them) is moved the same, so a
// pair's clips stay lined up. Several walls (a corner): the most needed first, up to three.
// VENDETTA_WALLKEEP=0: nothing moved (still measured, with the log); =hips: the hips only (the limbs let through).
// VENDETTA_WALLKEEPVERIFY=1: the points worked out here checked against the game's own at the next step's start.
// VENDETTA_WALLKEEPLOG=1: every move, and every 600 pictures the deepest a fighter's hips and any of its points went past
// a wall before being moved back, and how many pictures still drew a point through. Hips found past a wall is always a
// line: nothing should be.
#include "ps2_runtime.h"
#include "ps2_runtime_macros.h"
#include "vendetta_wallkeep.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string>

// the wall sources (each fills the fighters it keeps this picture; nothing when it has no walls this match)
void vendetta_cell_keepWalls(uint8_t *rdram, std::vector<vendetta_wallkeep::Fighter> &out);
void vendetta_cage_keepWalls(uint8_t *rdram, std::vector<vendetta_wallkeep::Fighter> &out);
void vendetta_walls_keepWalls(uint8_t *rdram, std::vector<vendetta_wallkeep::Fighter> &out);

namespace vendetta_wallkeep
{
    constexpr uint32_t kMatchLogic = 0x11A600u; // FUN_0011a600: the match's logic, once a picture
    constexpr uint32_t kRecorder = 0x134A40u, kRecorderFromStep = 0x11AE84u; // FUN_00134a40, the fight step's last call
    constexpr uint32_t kPointsStep = 0x131438u, kPointsFromStep = 0x11AAE4u; // FUN_00131438, the points at the step's start
    constexpr uint32_t kReplayFlags = 0x295628u;                            // gp - 0x6F48 (u16): bit 1 the instant replay
    constexpr uint32_t kPlayer = 0x30u, kDrawn = 0x3Cu, kState = 0x40u, kClip = 0xFCu, kFrame = 0x110u, kX = 0xCCu,
                       kZ = 0xD4u, kPoints = 0x150u, kHips = 0x15Cu, kEdgeRequest = 0x764u,
                       kWorld = 0x138u; // +0x138 / +0x140: the anchor + the clip's root motion, W's place
    // the rigs: 0x1E13980 + 0x34C x slot; +0x320 W, +0x334 the model (a WRS: +0x08 the draw scale, +0x10 + 4 x part the
    // parts' self-relative offsets, the body list part 1 when +0x344 bit 0 (High Poly) is set, else part 2), a bone
    // record 0x190 bytes from the list + 0x10 (+0x0 first child, +0x4 next sibling, -1 none; +0x90 its local)
    constexpr uint32_t kRigs = 0x1E13980u, kRigSize = 0x34Cu, kRigW = 0x320u, kRigModel = 0x334u, kRigFlags = 0x344u,
                       kBoneBytes = 0x190u, kBoneLocal = 0x90u, kPointBones = 0x236A48u, kMaxBones = 64u;
    constexpr uint32_t kMovedPoints = 19u;  // FUN_0013e130 moves points 1-19
    constexpr float kTouch = 1.0f;          // a body point let this far past a wall (touching the mesh), a body a move carries
    constexpr float kTouchHeld = 2.0f;      // and one the walls' push holds (a walker's punch reaches about 1; a runner
                                            // whipped into a wall, state 66, is held and its hands went 3.9 through)
    constexpr float kLimbStep = 3.0f;       // the limbs' move at most this a picture (a deep crash put right in one picture)
    constexpr float kBand = 20.0f;          // a wall holds a body only within this of it
    constexpr float kTogether = 15.0f;      // a fighter this near (hips to hips, no wall between) moved with it
    PS2Runtime::RecompiledFunction g_next = nullptr, g_nextRecorder = nullptr, g_nextPoints = nullptr;
    int g_mode = 2;                         // 0 measured only, 1 the hips, 2 the hips and the limbs
    bool g_log = false, g_verify = false;

    using Mat = std::array<float, 16>;      // the game's: row vectors, the place in row 3
    using Points = std::array<float, 60>;   // the 20 body points, x y z each

    float readFloat(uint8_t *rdram, uint32_t a) { return std::bit_cast<float>(Ps2FastRead32(rdram, a)); }
    void writeFloat(uint8_t *rdram, uint32_t a, float v) { Ps2FastWrite32(rdram, a, std::bit_cast<uint32_t>(v)); }

    void moveBy(uint8_t *rdram, uint32_t fighter, float vx, float vz)
    {
        writeFloat(rdram, fighter + kX, readFloat(rdram, fighter + kX) + vx);
        writeFloat(rdram, fighter + kZ, readFloat(rdram, fighter + kZ) + vz);
        writeFloat(rdram, fighter + kWorld, readFloat(rdram, fighter + kWorld) + vx);
        writeFloat(rdram, fighter + kWorld + 8u, readFloat(rdram, fighter + kWorld + 8u) + vz);
        for (uint32_t i = 0; i < kMovedPoints; ++i)
        {
            const uint32_t p = fighter + kHips + 12u * i;
            writeFloat(rdram, p, readFloat(rdram, p) + vx);
            writeFloat(rdram, p + 8u, readFloat(rdram, p + 8u) + vz);
        }
        // W's place: the coming picture draws the body from it
        if (const uint32_t slot = Ps2FastRead32(rdram, fighter + kPlayer); slot < 4u)
            if (const uint32_t w = Ps2FastRead32(rdram, kRigs + kRigSize * slot + kRigW); w && w < 0x2000000u && !(w & 3u))
            {
                writeFloat(rdram, w + 0x30u, readFloat(rdram, w + 0x30u) + vx);
                writeFloat(rdram, w + 0x38u, readFloat(rdram, w + 0x38u) + vz);
            }
    }

    Mat readMat(uint8_t *rdram, uint32_t a)
    {
        Mat m;
        for (uint32_t i = 0; i < 16u; ++i)
            m[i] = readFloat(rdram, a + 4u * i);
        return m;
    }

    // a x b, the VU0 product's order (each row of a by b's rows)
    Mat mul(const Mat &a, const Mat &b)
    {
        Mat o;
        for (int i = 0; i < 4; ++i)
            for (int j = 0; j < 4; ++j)
                o[i * 4 + j] = ((a[i * 4] * b[j] + a[i * 4 + 1] * b[4 + j]) + a[i * 4 + 2] * b[8 + j]) + a[i * 4 + 3] * b[12 + j];
        return o;
    }

    // The body points the coming picture's draw will give (FUN_001b1b20's chain, FUN_00131438's copy): P0 = W with its
    // rows 0-2 times the model's draw scale, each bone's world = its local x its parent's (bone 0's parent P0), a point
    // = row 3 of its bone's world. False: no rig or model to read (the game's +0x150 then used).
    bool posedPoints(uint8_t *rdram, uint32_t fighter, Points &out)
    {
        const uint32_t slot = Ps2FastRead32(rdram, fighter + kPlayer);
        if (slot >= 4u)
            return false;
        const uint32_t rig = kRigs + kRigSize * slot;
        const uint32_t w = Ps2FastRead32(rdram, rig + kRigW), model = Ps2FastRead32(rdram, rig + kRigModel);
        if (!w || !model || w >= 0x2000000u || model >= 0x2000000u || (w & 3u) || (model & 3u))
            return false;
        const uint32_t part = model + 0x10u + 4u * ((Ps2FastRead32(rdram, rig + kRigFlags) & 1u) ? 1u : 2u);
        const uint32_t word = Ps2FastRead32(rdram, part);
        if (word == 0xFFFFFFFFu)
            return false;
        const uint32_t bones = part + word + 0x10u;
        if (bones >= 0x2000000u - kBoneBytes * kMaxBones)
            return false;
        const float scale = readFloat(rdram, model + 8u);
        Mat p0 = readMat(rdram, w);
        for (int i = 0; i < 12; ++i)
            p0[i] = scale * p0[i];
        std::array<Mat, kMaxBones> world;
        std::array<char, kMaxBones> made{};
        struct Item
        {
            int32_t bone, parent;
        };
        Item stack[kMaxBones * 2];
        int top = 0, guard = 0;
        stack[top++] = {0, -1};
        while (top > 0 && guard++ < static_cast<int>(kMaxBones) * 2)
        {
            const Item it = stack[--top];
            if (it.bone < 0 || it.bone >= static_cast<int32_t>(kMaxBones) || made[it.bone])
                return false;
            const uint32_t rec = bones + kBoneBytes * static_cast<uint32_t>(it.bone);
            world[it.bone] = mul(readMat(rdram, rec + kBoneLocal), it.parent < 0 ? p0 : world[it.parent]);
            made[it.bone] = 1;
            const int32_t child = static_cast<int32_t>(Ps2FastRead32(rdram, rec));
            const int32_t sibling = static_cast<int32_t>(Ps2FastRead32(rdram, rec + 4u));
            if (top + 2 > static_cast<int>(kMaxBones) * 2)
                return false;
            if (sibling >= 0)
                stack[top++] = {sibling, it.parent};
            if (child >= 0)
                stack[top++] = {child, it.bone};
        }
        for (uint32_t k = 0; k < 20u; ++k)
        {
            const uint32_t bone = Ps2FastRead32(rdram, kPointBones + 4u * k);
            if (bone >= kMaxBones || !made[bone])
                return false;
            out[3 * k] = world[bone][12], out[3 * k + 1] = world[bone][13], out[3 * k + 2] = world[bone][14];
        }
        return true;
    }

    void gamePoints(uint8_t *rdram, uint32_t fighter, Points &out)
    {
        for (uint32_t i = 0; i < 60u; ++i)
            out[i] = readFloat(rdram, fighter + kPoints + 4u * i);
    }

    // How far a place is on the kept side of what a fighter is kept off (negative: past it), and the way back: the worst
    // of its walls (within their stretch and kBand) and shapes (as a whole) for a place at height y; `slack` its own
    // allowance (the hips: each wall's keep; a body point: -touch). False: nothing holds it there.
    struct Worst
    {
        float need = 0.001f;
        float dx = 0.0f, dz = 0.0f;
        bool any = false;
    };

    void againstWall(const Wall &w, float x, float z, float y, float slack, Worst &out)
    {
        if (y > w.top)
            return;
        const float ex = w.bx - w.ax, ez = w.bz - w.az;
        const float t = ((x - w.ax) * ex + (z - w.az) * ez) / std::max(ex * ex + ez * ez, 1e-6f);
        const float d = (x - w.ax) * w.sx + (z - w.az) * w.sz;
        const float need = slack - d;
        if (t >= 0.0f && t <= 1.0f && need > out.need && need < kBand + std::max(slack, 0.0f))
            out = {need, w.sx, w.sz, true};
    }

    // a shape as a whole: the place's distance to its nearest side, signed by the kept side, and that side's kept way
    void againstSolid(const Solid &sh, float x, float z, float y, float slack, Worst &out)
    {
        const size_t n = sh.corners.size();
        if (y > sh.top || n < 3)
            return;
        float area = 0.0f;
        bool in = false;
        float nearest = 1e9f, nx = 0.0f, nz = 0.0f;
        size_t nearestSide = n;
        for (size_t i = 0, j = n - 1; i < n; j = i++)
        {
            const auto &a = sh.corners[j], &b = sh.corners[i];
            area += a.first * b.second - b.first * a.second;
            if ((b.second > z) != (a.second > z) && x < (a.first - b.first) * (z - b.second) / (a.second - b.second) + b.first)
                in = !in;
            const float ex = b.first - a.first, ez = b.second - a.second, len2 = std::max(ex * ex + ez * ez, 1e-6f);
            const float t = std::clamp(((x - a.first) * ex + (z - a.second) * ez) / len2, 0.0f, 1.0f);
            const float px = a.first + ex * t - x, pz = a.second + ez * t - z, dist = std::sqrt(px * px + pz * pz);
            if (dist < nearest)
            {
                const float len = std::sqrt(len2);
                nearest = dist, nx = -ez / len, nz = ex / len; // the left of a to b
                nearestSide = j;                               // the side from corner j to corner i
            }
        }
        if (sh.open >= 0 && nearestSide == static_cast<size_t>(sh.open))
            return; // by the doorway: free
        // the left of a side is inside for corners going round anticlockwise (area > 0); the kept way: in or out
        const float inward = area > 0.0f ? 1.0f : -1.0f, kept = sh.inside ? inward : -inward;
        const float d = (in == sh.inside ? 1.0f : -1.0f) * nearest;
        const float need = slack - d;
        if (need > out.need && need < kBand + std::max(slack, 0.0f))
            out = {need, nx * kept, nz * kept, true};
    }

    // `standoff`: the hips kept this much further than each wall's keep (a held body its limbs moved out: g_standoff),
    // for the walls that keep the hips off at all (keep over 0; a cage's sides keep none: the ropes hold a walker there)
    Worst worstAt(const Fighter &f, float x, float z, float y, bool hips, float touch, float standoff = 0.0f)
    {
        Worst w;
        for (const Wall &wall : f.walls)
            againstWall(wall, x, z, y, hips ? wall.keep + (wall.keep > 0.0f ? standoff : 0.0f) : -touch, w);
        for (const Solid &sh : f.solids)
            againstSolid(sh, x, z, y, hips ? sh.keep + (sh.keep > 0.0f ? standoff : 0.0f) : -touch, w);
        return w;
    }

    // whether a fighter is kept off any wall that keeps its hips off (keep over 0): the standoff's walls
    bool keepsHips(const Fighter &f)
    {
        for (const Wall &wall : f.walls)
            if (wall.keep > 0.0f)
                return true;
        for (const Solid &sh : f.solids)
            if (sh.keep > 0.0f)
                return true;
        return false;
    }

    // A body the walls' push holds (walking, standing, striking) pressed into a wall: the push holds its hips at the wall's
    // keep, a hand swinging in goes more than kTouchHeld through, and moving the body out for it every picture the walk
    // pulled it back in made it shake (back and forth by about 1 against the cell's mesh, worst round a corner, where it
    // stays pressed in). So for such a body the limbs move it out gently (kHeldLimbStep a picture), and the hips are then
    // held that much further off (its standoff) while it stays by the wall, so the walk can't pull it back in; the
    // standoff eases off (kStandoffEase a picture) only after kStandoffQuiet pictures with no limb past, and ends when the
    // hips are more than kStandoffNear past it from every wall (stepped away). A body a move carries is not changed.
    constexpr float kHeldLimbStep = 0.6f, kStandoffMost = 4.0f, kStandoffEase = 0.01f, kStandoffNear = 3.0f;
    constexpr int kStandoffQuiet = 120;
    float g_standoff[4] = {};
    int g_standoffQuiet[4] = {};

    // the measures of the last 600 pictures (the log)
    struct Window
    {
        int pictures = 0, moves = 0, limbMoves = 0, through = 0; // through: drawn with a point past its allowance + 0.5
        float hipsPast = 0.0f, pointPast = 0.0f, drawnPast = 0.0f; // before a move; as drawn (past the allowance)
        int pointOf = -1, stateOf = -1, playerOf = -1;
    } g_window;

    // `pts`: each fighter's body points as the coming picture draws them (moved with the fighter)
    void keepAll(uint8_t *rdram, std::vector<Fighter> &fighters, std::vector<Points> &pts)
    {
        const size_t n = fighters.size();
        std::vector<float> hx(n), hz(n), hy(n);
        std::vector<char> moved(n, 0), held(n, 0);
        for (size_t i = 0; i < n; ++i)
        {
            hx[i] = pts[i][3], hy[i] = pts[i][4], hz[i] = pts[i][5];
            held[i] = Ps2FastRead32(rdram, fighters[i].fighter + kEdgeRequest) != 0u;
        }
        // what each fighter's limbs are kept off: a held body's without the shapes that let its limbs through
        std::vector<Fighter> limbsOff(fighters);
        for (size_t i = 0; i < n; ++i)
            if (held[i])
                std::erase_if(limbsOff[i].solids, [](const Solid &sh) { return sh.heldLimbsFree; });
        for (size_t i = 0; i < n; ++i)
        {
            const Fighter &f = fighters[i];
            if (moved[i] || (f.walls.empty() && f.solids.empty()))
                continue;
            const uint32_t player = Ps2FastRead32(rdram, f.fighter + kPlayer) & 3u;
            const uint32_t state = Ps2FastRead32(rdram, f.fighter + kState);
            const float touch = held[i] ? kTouchHeld : kTouch;
            // the measures before anything is moved: how far past (no allowance) the hips and the deepest point are
            const Worst hipsNow = worstAt(f, hx[i], hz[i], hy[i], false, 0.0f);
            const float hipsPast = hipsNow.any ? hipsNow.need : 0.0f;
            float pointPast = 0.0f;
            int deepestPoint = -1;
            for (uint32_t k = 2; k < 20u; ++k)
            {
                const Worst w = worstAt(limbsOff[i], pts[i][3 * k], pts[i][3 * k + 2], pts[i][3 * k + 1], false, 0.0f);
                if (w.any && w.need > pointPast)
                    pointPast = w.need, deepestPoint = static_cast<int>(k);
            }
            ++g_window.pictures;
            g_window.hipsPast = std::max(g_window.hipsPast, hipsPast);
            if (pointPast > g_window.pointPast)
                g_window.pointPast = pointPast, g_window.pointOf = deepestPoint, g_window.stateOf = static_cast<int>(state),
                g_window.playerOf = static_cast<int>(player);
            if (hipsPast > 0.01f)
            {
                static int told[4] = {};
                if (told[player]++ % 30 == 0) // nothing should get there: always said (a line now and then while it lasts)
                    std::cerr << "[wallkeep] player " << player << "'s hips found past a wall by " << hipsPast << " (state "
                              << state << ", hips " << hx[i] << ", " << hz[i] << ")" << std::endl;
            }
            // a held body's standoff (see g_standoff): none for a body a move carries; over when it stepped away
            float &standoff = g_standoff[player];
            const bool easing = held[i] && keepsHips(f); // (a cage's: as before, nothing eased)
            if (!easing || (standoff > 0.0f && !worstAt(f, hx[i], hz[i], hy[i], true, 0.0f, standoff + kStandoffNear).any))
            {
                if (standoff > 0.0f && g_log)
                    std::cerr << "[wallkeep] player " << player << "'s standoff " << standoff << " over ("
                              << (easing ? "away from the wall" : "carried by a move") << ")" << std::endl;
                standoff = 0.0f, g_standoffQuiet[player] = 0;
            }
            // the hips: the most needed first, up to three times (a corner)
            float vx = 0.0f, vz = 0.0f;
            for (int step = 0; step < 3; ++step)
            {
                const Worst w = worstAt(f, hx[i] + vx, hz[i] + vz, hy[i], true, 0.0f, standoff);
                if (!w.any)
                    break;
                vx += w.dx * w.need, vz += w.dz * w.need;
            }
            // the limbs: up to two times, then at most kLimbStep
            float lx = 0.0f, lz = 0.0f;
            int limbPoint = -1;
            if (g_mode >= 2)
                for (int step = 0; step < 2; ++step)
                {
                    Worst most;
                    for (uint32_t k = 2; k < 20u; ++k)
                    {
                        const Worst w = worstAt(limbsOff[i], pts[i][3 * k] + vx + lx, pts[i][3 * k + 2] + vz + lz, pts[i][3 * k + 1],
                                                false, touch);
                        if (w.any && w.need > most.need)
                            most = w, limbPoint = static_cast<int>(k);
                    }
                    if (!most.any)
                        break;
                    lx += most.dx * most.need, lz += most.dz * most.need;
                }
            const float limbMost = easing ? kHeldLimbStep : kLimbStep;
            if (const float l = std::sqrt(lx * lx + lz * lz); l > limbMost)
                lx *= limbMost / l, lz *= limbMost / l;
            if (easing && g_mode >= 2)
            {
                // held by the push: what the limbs moved it out is kept as its standoff; none needed a while, eased off
                if (const float l = std::sqrt(lx * lx + lz * lz); l > 0.0f)
                {
                    standoff = std::min(standoff + l, kStandoffMost), g_standoffQuiet[player] = 0;
                    if (g_log)
                        std::cerr << "[wallkeep] player " << player << "'s standoff " << standoff << " (a limb, point "
                                  << limbPoint << ")" << std::endl;
                }
                else if (standoff > 0.0f && ++g_standoffQuiet[player] > kStandoffQuiet)
                    standoff = std::max(standoff - kStandoffEase, 0.0f);
            }
            if (g_mode == 0)
                continue;
            const float mx = vx + lx, mz = vz + lz;
            if (mx == 0.0f && mz == 0.0f)
                continue;
            ++g_window.moves;
            if (lx != 0.0f || lz != 0.0f)
                ++g_window.limbMoves;
            // the one it holds or is held by (both carried by a move, close, nothing between them) moved the same
            for (size_t j = 0; j < n; ++j)
            {
                const float dx = hx[j] - hx[i], dz = hz[j] - hz[i];
                if (moved[j] || (j != i && (held[i] || held[j] || dx * dx + dz * dz > kTogether * kTogether ||
                                            across(f, hx[i], hz[i], hx[j], hz[j]))))
                    continue;
                moveBy(rdram, fighters[j].fighter, mx, mz);
                for (uint32_t k = 0; k < 20u; ++k)
                    pts[j][3 * k] += mx, pts[j][3 * k + 2] += mz;
                hx[j] += mx, hz[j] += mz;
                moved[j] = 1;
                if (g_log)
                    std::cerr << "[wallkeep] player " << (Ps2FastRead32(rdram, fighters[j].fighter + kPlayer) & 3u) << " (state "
                              << Ps2FastRead32(rdram, fighters[j].fighter + kState) << ") moved "
                              << std::sqrt(mx * mx + mz * mz) << (lx != 0.0f || lz != 0.0f ? " (limbs)" : "")
                              << " [hips " << std::sqrt(vx * vx + vz * vz) << " at " << hx[i] - mx * (j == i) << ", "
                              << hz[i] - mz * (j == i) << "; limbs " << std::sqrt(lx * lx + lz * lz) << ", point " << limbPoint
                              << (held[i] ? ", held" : "") << "]"
                              << (j != i ? " with player " + std::to_string(player) : std::string()) << std::endl;
            }
        }
        // as the coming picture draws them: a point still past its allowance + 0.5 (the limbs' move held to kLimbStep)
        for (size_t i = 0; i < n; ++i)
        {
            const Fighter &f = fighters[i];
            if (f.walls.empty() && f.solids.empty())
                continue;
            const float touch = held[i] ? kTouchHeld : kTouch;
            float past = 0.0f;
            for (uint32_t k = 2; k < 20u; ++k)
                if (const Worst w = worstAt(limbsOff[i], pts[i][3 * k], pts[i][3 * k + 2], pts[i][3 * k + 1], false, touch); w.any)
                    past = std::max(past, w.need);
            if (past > 0.5f)
                ++g_window.through;
            g_window.drawnPast = std::max(g_window.drawnPast, past);
        }
        if (g_log && g_window.pictures >= 600)
        {
            std::cerr << "[wallkeep] the last 600 fighter-pictures: " << g_window.moves << " moved (" << g_window.limbMoves
                      << " for the limbs), " << g_window.through
                      << " with a body point through as drawn (past its allowance + 0.5)"
                      << "; the deepest past a wall before: hips " << g_window.hipsPast << ", a body point "
                      << g_window.pointPast;
            if (g_window.pointOf >= 0)
                std::cerr << " (point " << g_window.pointOf << ", player " << g_window.playerOf << ", state " << g_window.stateOf
                          << ")";
            std::cerr << "; as drawn, a body point past its allowance by " << g_window.drawnPast << std::endl;
            g_window = Window();
        }
    }

    // the walls named at the picture's start, for the fight step's end (with each fighter's state then)
    std::vector<Fighter> g_pending;
    std::vector<uint32_t> g_pendingStates;
    // the points worked out for the coming picture, per slot (VENDETTA_WALLKEEPVERIFY)
    std::array<Points, 4> g_predicted{};
    std::array<char, 4> g_hasPredicted{};
    struct Verify
    {
        int compared = 0, off = 0;
        float worst = 0.0f;
    } g_verified;

    void matchLogic(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        std::vector<Fighter> fighters;
        vendetta_cell_keepWalls(rdram, fighters);
        vendetta_cage_keepWalls(rdram, fighters);
        vendetta_walls_keepWalls(rdram, fighters);
        // one entry a fighter (two sources' walls together)
        g_pending.clear(), g_pendingStates.clear();
        for (Fighter &f : fighters)
        {
            auto it = std::find_if(g_pending.begin(), g_pending.end(), [&](const Fighter &m) { return m.fighter == f.fighter; });
            if (it == g_pending.end())
            {
                g_pendingStates.push_back(Ps2FastRead32(rdram, f.fighter + kState));
                g_pending.push_back(std::move(f));
            }
            else
            {
                it->walls.insert(it->walls.end(), f.walls.begin(), f.walls.end());
                it->solids.insert(it->solids.end(), f.solids.begin(), f.solids.end());
            }
        }
        g_next(rdram, ctx, runtime);
    }

    // the fight step's last call: the new pose made, the coming picture not drawn yet
    void recorder(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        if (getRegU32(ctx, 31) == kRecorderFromStep && !g_pending.empty() && !(Ps2FastRead16(rdram, kReplayFlags) & 2u))
        {
            std::vector<Fighter> fighters;
            std::vector<Points> pts;
            for (size_t i = 0; i < g_pending.size(); ++i)
            {
                const uint32_t f = g_pending[i].fighter;
                if (Ps2FastRead32(rdram, f + kState) != g_pendingStates[i] || Ps2FastRead32(rdram, f + kDrawn) == 0u)
                    continue; // a new state since the walls were named (a climb begun ...): the next picture
                Points p;
                if (!posedPoints(rdram, f, p))
                    gamePoints(rdram, f, p);
                fighters.push_back(std::move(g_pending[i]));
                pts.push_back(p);
            }
            if (!fighters.empty())
                keepAll(rdram, fighters, pts);
            if (g_verify)
                for (size_t i = 0; i < fighters.size(); ++i)
                    if (const uint32_t slot = Ps2FastRead32(rdram, fighters[i].fighter + kPlayer); slot < 4u)
                        g_predicted[slot] = pts[i], g_hasPredicted[slot] = 1;
        }
        g_pending.clear(), g_pendingStates.clear();
        g_nextRecorder(rdram, ctx, runtime);
    }

    // VENDETTA_WALLKEEPVERIFY: the game's own points at the next step's start against the ones worked out here
    void pointsStep(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        const uint32_t ra = getRegU32(ctx, 31), sp = getRegU32(ctx, 29), f = getRegU32(ctx, 4);
        g_nextPoints(rdram, ctx, runtime);
        if (ra != kPointsFromStep || ctx->pc != ra || getRegU32(ctx, 29) != sp)
            return;
        const uint32_t slot = Ps2FastRead32(rdram, f + kPlayer);
        if (slot >= 4u || !g_hasPredicted[slot])
            return;
        g_hasPredicted[slot] = 0;
        if (static_cast<int32_t>(Ps2FastRead32(rdram, f + kClip)) < 0 || !(readFloat(rdram, f + kFrame) >= 0.0f))
            return; // no points made this step
        Points game;
        gamePoints(rdram, f, game);
        float worst = 0.0f;
        for (uint32_t i = 0; i < 60u; ++i)
            worst = std::max(worst, std::fabs(game[i] - g_predicted[slot][i]));
        ++g_verified.compared;
        if (worst > 0.01f)
            ++g_verified.off;
        g_verified.worst = std::max(g_verified.worst, worst);
        if (g_verified.compared % 600 == 0)
        {
            std::cerr << "[wallkeep] verify: " << g_verified.compared << " steps compared, " << g_verified.off
                      << " with a point more than 0.01 off the game's, the most " << g_verified.worst << std::endl;
            g_verified = Verify();
        }
    }
}

vendetta_wallkeep::Wall vendetta_wallkeep::wallTowards(float ax, float az, float bx, float bz, float px, float pz, float top,
                                                       float keep)
{
    const float dx = bx - ax, dz = bz - az, len = std::max(std::sqrt(dx * dx + dz * dz), 1e-6f);
    float sx = -dz / len, sz = dx / len; // the left of a to b
    if ((px - ax) * sx + (pz - az) * sz < 0.0f)
        sx = -sx, sz = -sz;
    return Wall{ax, az, bx, bz, sx, sz, top, keep};
}

bool vendetta_wallkeep::across(const Fighter &f, float ax, float az, float bx, float bz)
{
    auto turn = [](float px, float pz, float qx, float qz, float rx, float rz) {
        return (qx - px) * (rz - pz) - (qz - pz) * (rx - px);
    };
    auto crosses = [&](float cx, float cz, float dx, float dz) {
        const float d1 = turn(cx, cz, dx, dz, ax, az), d2 = turn(cx, cz, dx, dz, bx, bz);
        const float d3 = turn(ax, az, bx, bz, cx, cz), d4 = turn(ax, az, bx, bz, dx, dz);
        return ((d1 > 0.0f) != (d2 > 0.0f)) && ((d3 > 0.0f) != (d4 > 0.0f));
    };
    for (const Wall &w : f.walls)
        if (crosses(w.ax, w.az, w.bx, w.bz))
            return true;
    for (const Solid &sh : f.solids)
        for (size_t i = 0, n = sh.corners.size(); i < n; ++i)
            if (static_cast<int>(i) != sh.open && crosses(sh.corners[i].first, sh.corners[i].second, sh.corners[(i + 1) % n].first, sh.corners[(i + 1) % n].second))
                return true;
    return false;
}

void installVendettaWallKeep(PS2Runtime &runtime)
{
    using namespace vendetta_wallkeep;
    if (const char *v = std::getenv("VENDETTA_WALLKEEP"); v && *v)
        g_mode = std::string(v) == "hips" ? 1 : (*v == '0' ? 0 : 2);
    if (const char *v = std::getenv("VENDETTA_WALLKEEPVERIFY"); v && *v && *v != '0')
        g_verify = true;
    const char *log = std::getenv("VENDETTA_WALLKEEPLOG");
    g_log = log && *log && *log != '0';
    g_next = runtime.lookupFunction(kMatchLogic);
    g_nextRecorder = runtime.lookupFunction(kRecorder);
    if (!g_next || !g_nextRecorder)
    {
        std::cerr << "[wallkeep] FUN_0011a600 or FUN_00134a40 not found: bodies are not kept off our walls" << std::endl;
        return;
    }
    runtime.replaceFunction(kMatchLogic, matchLogic);
    runtime.replaceFunction(kRecorder, recorder);
    if (g_verify)
    {
        g_nextPoints = runtime.lookupFunction(kPointsStep);
        if (g_nextPoints)
            runtime.replaceFunction(kPointsStep, pointsStep);
        std::cerr << "[wallkeep] VENDETTA_WALLKEEPVERIFY=1: the points worked out checked against the game's" << std::endl;
    }
    if (g_mode != 2)
        std::cerr << "[wallkeep] VENDETTA_WALLKEEP=" << (g_mode ? "hips: the hips only" : "0: nothing moved (measured)")
                  << std::endl;
}
