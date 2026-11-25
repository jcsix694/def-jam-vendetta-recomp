// Def Jam Vendetta (USA, SLUS-20639) - Hell in a Cell: the cell round the floor, its walls in the fight.
// Copied into ps2xRuntime/src/runner/ by tools/sync_generated.py; edit this file in the repo's overrides/ folder.
//
// A match is Hell in a Cell when its rule word carries kRuleCell (vendetta_cage.h; Battle's match set-up puts it there
// for Choose Match's HELL IN A CELL, a test match for "match type": "cell"). It is a normal match in every other way:
// fighters leave the ring to the floor as the game lets them (nothing of the cage's keep-inside code tests this bit).
// The cell stands on the floor round the ring: its sides at cell.json's "the cell's walls from the middle" (62), from
// the floor to "the cell's height" (58.7: 20 feet as the cage is 15); on the six-sided ring six sides, the front and back at the same distance, the
// two corners on the x axis pulled in to "six sides, the side corners from the middle" (64) so there is floor outside
// them before the game's outside wall (77). There is floor inside it (the ring's side to the cell) and a strip outside.
//
// Its walls: a game wall holds a body only from its front (the push takes a wall the body's box is within, from either
// side, and pushes it out of the front), so the cell is two sets of faces on the same lines, the inner
// facing the middle and the outer facing out, and each fighter is given only the set on its own side, in front of every
// floor list it searches (vendetta_ring.cpp's two hooks in the searches call walls() with the fighter). A fighter's side
// is where its anchor is, except within kSticky of the cell's line, where it keeps the side it had (so the wall it
// leans on is always its own side's). The records copy the game's outside wall's words (kind 0x80: a runner whipped
// into it crashes, state 66; permissions 0xA1) with each face's own stick directions and a number from 300 (never a
// rope's 1-4, the ring's sides' 34-45, or the arena's walls' 200 on).
// Nothing reaches through the wall. While the fight runs each fighter's side is fixed (found by its hips, body point 1,
// when the fight starts) and fighters on the two sides never meet: a strike's receivers (FUN_001288c8, for the hit test
// and the grab picker) leave out those across; the reach test FUN_00101d28 (the pin, the ground grapple, the pick-up,
// the ground strikes) answers "out of reach"; the grab pairing FUN_0011db38 "none"; the body push FUN_0013b268 skips
// them (config/patches.toml's jal at 0x13B3D8). A top-rope or running dive at someone across the wall is let go (the
// game's own aim, FUN_0013a050 unchanged): the hit test finds nobody, so it misses, and the diver is held at the wall as
// any carried body is. And a body carried by a clip (a throw, a fall out of the ring, a dive), which the walls' push
// leaves alone, is held on its own side, its hips and its limbs, by vendetta_wallkeep.cpp at each picture's start (the
// cell hands it each fighter with the cell's pieces on its side: vendetta_cell_keepWalls).
// The door (stage 3): the wall's pieces round the cell are the sides with the door's side cut at the door (its place
// from the cell's model, vendetta_cage::cellDoor), the door a piece of its own, last in both chains of faces. It is
// broken from inside: cross with the stick toward it, standing near it on the floor inside (state 2's checks 2 and 10,
// FUN_0013c098 / FUN_0013d158, wrapped: the door first), puts the fighter in state 102 (the table's entry pointed at
// doorState in a cell match) playing the cage's shake (3238 the grab, 3239 shaking, 3240 letting go), facing the door, the
// game's tapping bar for it (as the cage's shaker: +0x5CF bit 4, +0x570 / +0x574); every counted tap (two a window of
// 6.0) adds 1 / "the door's taps" (cell.json, times the cage's momentum factor) to the door's damage and rattles the leaf;
// a hit (any other state) stops the shake and the damage stays; the stick away lets go. Full: the door breaks (its faces
// unlinked from both chains, the model's broken door drawn instead of the leaf) and the breaker lets go with "breaking
// the door, momentum". From then on "apart" is a wall of the cell between the two (the line between the hips crosses a
// piece: the doorway is none), a fighter's side changes when its hips cross the line in the doorway, the carried body is
// held off the wall's pieces only, and a body in the doorway is moved toward its middle (kFunnel from each post, at most
// kFunnelStep a picture) so the faces beside the doorway don't catch its box.
// VENDETTA_CELLLOG=1 (=2: also a [celltrace] line for every fighter every picture while the fight runs): the cell's
// walls built, the lists given them, each fighter's side as it changes, everything kept apart. A fighter's hips found
// past the cell's line is always a line ("found past the cell's line"): nothing should be. VENDETTA_CELLTEST_PLACE=
// <player>:<x>,<z>,<facing>[,<height>][;...] (tests): once a match, when the fight starts, those players put on the
// floor there (in any match, a cell or not; the height for tests of the roof; 10.5, the mat's, in the ring).
#include "ps2_runtime.h"
#include "ps2_runtime_macros.h"
#include "vendetta_cage.h"
#include "vendetta_cage_file.h"
#include "vendetta_cell.h"
#include "vendetta_mods.h"
#include "vendetta_ring.h"
#include "vendetta_store.h"
#include "vendetta_wallkeep.h"
#include "vendetta_walls.h"

#include <algorithm>
#include <bit>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <set>
#include <unordered_map>

uint32_t vendetta_animations_cageClip(uint32_t number); // vendetta_animations.cpp: this match's clip id, 0 none

namespace vendetta_cell_walls
{
    using vendetta_cell::Numbers;

    // the store's fixed area (vendetta_store.h): the lists, the two faces' {first, last}, the records
    constexpr uint32_t kOffset = 0x05430000u, kArea = 0x07430000u, kAreaSize = 0x10000u;
    constexpr uint32_t kPairs = kArea;                // {first, last} of the inner faces, then of the outer
    constexpr uint32_t kLists = kArea + 0x100u, kListBytes = 0x40u, kMaxLists = 56u;
    constexpr uint32_t kRecords = kArea + 0x1000u, kRecordBytes = 0x50u, kMaxSides = 16u;
    static_assert(kLists + kMaxLists * kListBytes <= kRecords, "the cell's lists past its records");

    constexpr uint32_t kRuleWord = 0x2361CCu;
    constexpr uint32_t kGameFloorLists = 0x235BA8u;   // the floor's four lists by side, 16 bytes each
    constexpr uint32_t kGameOutsideWall = 0x29B5D0u;  // the game's outside wall (back): its kind and permissions copied
    constexpr uint32_t kAreaScale = 0x294A84u;        // the float (0.1) a wall's +0x3C is scaled by
    constexpr uint32_t kPlayer = 0x30u, kState = 0x40u, kX = 0xCCu, kY = 0xD0u, kZ = 0xD4u, kFacing = 0xDCu,
                       kClipFacing = 0x148u, kPlace = 0x5ACu;
    constexpr uint16_t kInRing = 4u, kOnApron = 8u, kOnFloor = 0x10u;
    constexpr uint32_t kFightPhase = 0x22FBE4u; // 3 while the fight runs
    constexpr int kFirstNumber = 300;
    constexpr float kSticky = 6.0f; // before the fight: within this of the cell's line a fighter keeps its side
    // the fighters' records; the body points (FUN_0013e130 moves 19 from the hips, point 1)
    constexpr uint32_t kFighters = 0x22FE08u, kFighterSize = 0xCD8u, kHips = 0x15Cu, kMovedPoints = 19u;
    constexpr float kKeep = 4.0f;      // a carried body's hips kept this far from the cell's line (the walls' push holds a
                                       // walker's at 4.5, more on a slanted side, so a walker is never moved by it)
    // the game's routines wrapped (each answers or goes on to what was there, as its last step)
    constexpr uint32_t kReceivers = 0x1288C8u;  // FUN_001288c8(f, kind, out[4]): who a strike / a grab may reach
    constexpr uint32_t kReach = 0x101D28u;      // FUN_00101d28(f, o, $f12 reach): o within reach of f
    constexpr uint32_t kGrabPair = 0x11DB38u;   // FUN_0011db38(grabber, grabbed): the pair the grab makes, 0 none
    // the pinned's state routine FUN_001193e8 (83 / 106) on the roof (config/patches.toml): jals in place of three loads
    constexpr uint32_t kHookPinStart = 0x1DF7A8u; // 0x1194A8, lhu $v0, 0x5AC($s0): step 0's in the ring (the kick-out time)
    constexpr uint32_t kHookPinBar = 0x1DF7ACu;   // 0x119570, lhu $v0, 4($v1) (the rule word): step 1's tapping bar
    constexpr uint32_t kHookPinRopes = 0x1DF7B0u; // 0x1197A0, lhu $v0, 0x5AC($s0): step 1's in the ring (the rope break)
    constexpr uint32_t kHookPinWalk = 0x1DF7B8u;  // 0x13D74C in FUN_0013d718 (the walk to a pin), and $v0, $v0, $v1: the
                                                  // pinner's and the downed one's ring bits ($v0 already & 4)
    constexpr uint32_t kHookCpuPinTry = 0x1DF7BCu; // 0x10FE64 in FUN_0010fe20 (the computer's pin try), lhu $v0,
                                                   // 0x5AC($s0): its own floor bit (on the floor: no pin)
    constexpr uint32_t kHookPinFloor = 0x1DF7B4u; // 0x119600, lhu $v0, 0x5AC($s0): step 1's on the floor (the counter runs
                                                  // down by itself: out of a pin on the floor)
    constexpr uint32_t kHookBodyPush = 0x1DF7A0u; // jal from 0x13B3D8 (FUN_0013b268's loop), in place of lhu $v0, 0x5B2($s0)
    PS2Runtime::RecompiledFunction g_receivers = nullptr, g_reach = nullptr, g_grabPair = nullptr;
    bool g_wasFighting = false;

    // the cell's wall in pieces round it (each side, the door's side cut at the door), the door's last: each a stretch from
    // a to b and its outward normal
    struct Piece
    {
        float ax, az, bx, bz, nx, nz;
        bool door;
    };
    std::vector<Piece> g_pieces;
    int g_door = -1; // the door's piece, -1 none
    // the roof (stage 5b): a fighter standing on the cell's top (stood up from the climb's crouch there) is marked here;
    // the game sees it on the floor (the floor's place flag) and its height is held at the cell's top (FUN_00132798 /
    // FUN_00132830, a move's end, would set 0 or 10.5); its walls are the roof's edge only (a list of their own)
    bool g_onRoof[4] = {};
    uint32_t g_firstRoof = 0u;
    constexpr uint32_t kRoofList = kArea + 0x80u; // { the roof's pair, 0 }
    constexpr float kRoofEdgeHigh = 30.0f;        // the roof's edge faces from the top up this far
    constexpr uint32_t kRoofPermissions = 0x80u;
    constexpr uint32_t kSettle = 0x132798u, kSettlePlace = 0x132830u, kTurnbuckleStart = 0x13BF18u;
    PS2Runtime::RecompiledFunction g_settleOriginal = nullptr, g_settlePlaceOriginal = nullptr, g_turnbuckleStart = nullptr;
    // the cell as one shape, for a body kept outside it (vendetta_wallkeep: a corner judged as a whole, so a hand inside
    // the cell by a corner goes out through the nearer side): the outline's corners with the door's two posts on its side;
    // the door's side the one from corner g_shapeDoor (the doorway once broken), -1 none
    std::vector<std::pair<float, float>> g_shape;
    int g_shapeDoor = -1;
    float g_doorAlongX = 1.0f, g_doorAlongZ = 0.0f, g_doorWidth = 0.0f; // from the door's first post
    bool g_doorBroken = false;
    float g_doorDamage = 0.0f; // 0 to 1: the share of the door's taps done (kept through a hit)
    constexpr float kBand = 20.0f;      // a carried body is held off a piece only within this of it (else another side's)
    constexpr float kFunnel = 4.6f;     // a body in the doorway kept this far from each post (the walls' box is 4.5)
    constexpr float kFunnelStep = 0.5f; // at most this much a picture
    constexpr float kDoorBodyRoom = 3.0f; // a climber within this of the door's posts counts as over the door (its body
                                          // would hang over the doorway), and no climb starts there
    // the door's shake: state 102 in a cell match (the table's entry pointed at doorState), the cage's shake clips
    constexpr uint32_t kStateTable = 0x27A400u, kShakeState = 102u, kStanding = 2u, kLyingState = 22u;
    constexpr uint32_t kHookDoorState = 0x1DF7A4u; // the door's shake's state routine (no recompiled function covers it)
    constexpr uint32_t kEdgeCross = 0x13C098u;     // FUN_0013c098: state 2's check 2, cross at an edge
    constexpr uint32_t kGrabCheck = 0x13D158u;     // FUN_0013d158: state 2's check 10, the grab
    constexpr uint32_t kPlayClip = 0x132158u;      // FUN_00132158(fighter, clip, flags)
    constexpr uint32_t kMomentumGain = 0x122C50u;  // FUN_00122C50(fighter, $f12 amount)
    constexpr uint32_t kMatchStep = 0x22FBD4u, kMatchFlags = 0x22FDE4u, kDecided = 0x1000u;
    constexpr uint32_t kRemaining = 0x114u, kHeld = 0x668u, kPressed = 0x66Cu, kSideByte = 0x5BCu, kBarBits = 0x5CFu,
                       kTapsNeeded = 0x570u, kTapsLeft = 0x574u, kMomentum = 0x3B8u;
    constexpr uint32_t kCross = 0x4000u, kTapButtons = 0xFF0Fu;
    constexpr uint8_t kBar = 4u, kComputer = 1u;
    constexpr uint32_t kShakeGrab = 0x3238u, kShakeLoop = 0x3239u, kShakeLetGo = 0x323Au;
    struct DoorShake
    {
        bool on = false;
        int step = 0; // 0 the grab, 1 shaking, 2 letting go
        int pictures = 0;
        uint32_t away = 0u; // the stick's way away from the door
        int tapsInWindow = 0;
        float window = 0.0f;
        float momentumDue = 0.0f;
    };
    DoorShake g_shakes[4];
    PS2Runtime::RecompiledFunction g_edgeCross = nullptr, g_grabCheck = nullptr;
    PS2Runtime *g_runtime = nullptr;

    bool g_ok = false, g_log = false, g_trace = false; // g_trace: VENDETTA_CELLLOG=2, every fighter every picture
    Numbers g_numbers;
    vendetta_mods::Json g_climb; // cell.json's "climb": the climb's numbers over the cage's
    bool g_newMatch = true, g_on = false;
    uint32_t g_firstInner = 0u, g_firstOuter = 0u, g_end = 0u;
    std::vector<std::pair<float, float>> g_outline;
    std::unordered_map<uint32_t, uint32_t> g_lists[2]; // [inside 0 / outside 1]: a floor list -> the same with the faces in front
    uint32_t g_listsUsed = 0u;
    int g_side[4] = {-1, -1, -1, -1}; // each player's side: 0 inside, 1 outside, -1 not yet known

    float readFloat(uint8_t *rdram, uint32_t a) { return std::bit_cast<float>(Ps2FastRead32(rdram, a)); }
    void writeFloat(uint8_t *rdram, uint32_t a, float v) { Ps2FastWrite32(rdram, a, std::bit_cast<uint32_t>(v)); }

    struct V
    {
        float x, y, z;
    };
    V sub(V a, V b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
    V cross(V a, V b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
    float length(V a) { return std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z); }

    // one face from a to b between the floor and the top, its front facing {fx, fz}: top(a), top(b), bottom(b),
    // bottom(a), its normal and size as FUN_00130ba8 works them out (vendetta_walls.cpp's putWall)
    void putFace(uint8_t *rdram, uint32_t at, float ax, float az, float bx, float bz, float fx, float fz, uint16_t number,
                 uint16_t flags, uint32_t more, float bottom = 0.0f, float top = -1.0f)
    {
        uint8_t *record = vendetta_store::host(at);
        std::memset(record, 0, kRecordBytes);
        if (top < 0.0f)
            top = g_numbers.height;
        for (int attempt = 0; attempt < 2; ++attempt)
        {
            const V c[4] = {{ax, top, az}, {bx, top, bz}, {bx, bottom, bz}, {ax, bottom, az}};
            std::memcpy(record, c, sizeof(c));
            V n = cross(sub(c[3], c[0]), sub(c[2], c[0]));
            const float size = length(n);
            if (size > 0.0f)
                n = {n.x / size, n.y / size, n.z / size};
            const float area = (length(cross(sub(c[1], c[0]), sub(c[2], c[0]))) + length(cross(sub(c[2], c[0]), sub(c[3], c[0])))) *
                               readFloat(rdram, kAreaScale);
            std::memcpy(record + 0x30u, &n, sizeof(n));
            std::memcpy(record + 0x3Cu, &area, sizeof(area));
            if (n.x * fx + n.z * fz >= 0.0f)
                break;
            std::swap(ax, bx);
            std::swap(az, bz);
        }
        std::memcpy(record + 0x40u, &number, 2);
        std::memcpy(record + 0x42u, &flags, 2);
        std::memcpy(record + 0x44u, &more, 4);
    }

    // the stick directions that walk into a face whose front faces {fx, fz} (1 up -z, 2 right +x, 4 down +z, 8 left -x),
    // as vendetta_walls.cpp's
    uint16_t stickInto(float fx, float fz)
    {
        const float ix = -fx, iz = -fz, slant = 0.38f;
        uint16_t bits = 0u;
        if (iz < -slant)
            bits |= 1u;
        if (ix > slant)
            bits |= 2u;
        if (iz > slant)
            bits |= 4u;
        if (ix < -slant)
            bits |= 8u;
        if (bits == 0u)
            bits = std::fabs(ix) > std::fabs(iz) ? (ix > 0.0f ? 2u : 8u) : (iz > 0.0f ? 4u : 1u);
        return bits;
    }

    void build(uint8_t *rdram)
    {
        g_outline = vendetta_cell::outline(vendetta_ring::activeSides());
        const size_t n = std::min<size_t>(g_outline.size(), kMaxSides / 2u);
        const uint16_t kind = static_cast<uint16_t>(Ps2FastRead16(rdram, kGameOutsideWall + 0x42u) & 0xFFF0u);
        const uint32_t more = Ps2FastRead32(rdram, kGameOutsideWall + 0x44u);
        // the pieces: each side, the door's side cut at the door (the model's hinge and latch on that side's line)
        g_pieces.clear();
        g_door = -1;
        float hx = 0.0f, hz = 0.0f, lx = 0.0f, lz = 0.0f;
        const bool hasDoor = vendetta_cage::cellDoor(hx, hz, lx, lz);
        Piece door{};
        bool doorFound = false;
        for (size_t i = 0; i < n; ++i)
        {
            const auto &p = g_outline[i], &q = g_outline[(i + 1) % n];
            const float dx = q.first - p.first, dz = q.second - p.second, len = std::sqrt(dx * dx + dz * dz);
            // the outline goes anticlockwise round the middle: (dz, -dx) points out of it
            const float ox = dz / len, oz = -dx / len;
            auto along = [&](float x, float z) { return ((x - p.first) * dx + (z - p.second) * dz) / (len * len); };
            auto off = [&](float x, float z) { return std::fabs((x - p.first) * ox + (z - p.second) * oz); };
            const float th = along(hx, hz), tl = along(lx, lz);
            if (hasDoor && !doorFound && off(hx, hz) < 1.0f && off(lx, lz) < 1.0f && std::min(th, tl) > 0.01f &&
                std::max(th, tl) < 0.99f)
            {
                const float t0 = std::min(th, tl), t1 = std::max(th, tl);
                const float x0 = p.first + dx * t0, z0 = p.second + dz * t0, x1 = p.first + dx * t1, z1 = p.second + dz * t1;
                g_pieces.push_back({p.first, p.second, x0, z0, ox, oz, false});
                g_pieces.push_back({x1, z1, q.first, q.second, ox, oz, false});
                door = {x0, z0, x1, z1, ox, oz, true};
                doorFound = true;
            }
            else
                g_pieces.push_back({p.first, p.second, q.first, q.second, ox, oz, false});
        }
        if (doorFound)
        {
            g_door = static_cast<int>(g_pieces.size());
            g_pieces.push_back(door);
            const float dx = door.bx - door.ax, dz = door.bz - door.az;
            g_doorWidth = std::sqrt(dx * dx + dz * dz);
            g_doorAlongX = dx / g_doorWidth, g_doorAlongZ = dz / g_doorWidth;
        }
        // the shape: the outline's corners, the door's posts between the two of its side (in the pieces' order)
        g_shape.clear();
        g_shapeDoor = -1;
        for (size_t i = 0; i < n; ++i)
        {
            g_shape.push_back(g_outline[i]);
            if (doorFound && g_shapeDoor < 0)
            {
                const auto &p = g_outline[i], &q = g_outline[(i + 1) % n];
                const float dx = q.first - p.first, dz = q.second - p.second, len2 = dx * dx + dz * dz;
                const float t = ((door.ax - p.first) * dx + (door.az - p.second) * dz) / len2;
                const float ox = door.ax - (p.first + dx * t), oz = door.az - (p.second + dz * t);
                if (t > 0.0f && t < 1.0f && ox * ox + oz * oz < 1e-4f)
                {
                    g_shape.push_back({door.ax, door.az});
                    g_shapeDoor = static_cast<int>(g_shape.size()) - 1;
                    g_shape.push_back({door.bx, door.bz});
                }
            }
        }
        // the records: the inner faces (facing the middle) in the pieces' order, then the outer; the door's last of each
        const uint32_t m = static_cast<uint32_t>(g_pieces.size());
        g_firstInner = kRecords;
        g_firstOuter = kRecords + m * kRecordBytes;
        for (uint32_t i = 0; i < m; ++i)
        {
            const Piece &pc = g_pieces[i];
            const uint32_t inner = g_firstInner + i * kRecordBytes, outer = g_firstOuter + i * kRecordBytes;
            putFace(rdram, inner, pc.ax, pc.az, pc.bx, pc.bz, -pc.nx, -pc.nz, static_cast<uint16_t>(kFirstNumber + i),
                    static_cast<uint16_t>(kind | stickInto(-pc.nx, -pc.nz)), more);
            putFace(rdram, outer, pc.ax, pc.az, pc.bx, pc.bz, pc.nx, pc.nz, static_cast<uint16_t>(kFirstNumber + 20 + i),
                    static_cast<uint16_t>(kind | stickInto(pc.nx, pc.nz)), more);
            Ps2FastWrite32(rdram, inner + 0x48u, i + 1 < m ? inner + kRecordBytes : 0u);
            Ps2FastWrite32(rdram, outer + 0x48u, i + 1 < m ? outer + kRecordBytes : 0u);
        }
        // the roof's edge: a face over each side from the roof up, facing in, held for those on the roof only (its own
        // list); a plain stop (permissions 0x80: a runner stops at it, nothing crashes into thin air)
        const uint32_t sides = static_cast<uint32_t>(n);
        g_firstRoof = g_firstOuter + m * kRecordBytes;
        for (uint32_t i = 0; i < sides; ++i)
        {
            const auto &p = g_outline[i], &q = g_outline[(i + 1) % sides];
            const float dx = q.first - p.first, dz = q.second - p.second, len = std::sqrt(dx * dx + dz * dz);
            const float ox = dz / len, oz = -dx / len;
            const uint32_t r = g_firstRoof + i * kRecordBytes;
            putFace(rdram, r, p.first, p.second, q.first, q.second, -ox, -oz, static_cast<uint16_t>(kFirstNumber + 40 + i),
                    static_cast<uint16_t>(kind | stickInto(-ox, -oz)), kRoofPermissions, g_numbers.height,
                    g_numbers.height + kRoofEdgeHigh);
            Ps2FastWrite32(rdram, r + 0x48u, i + 1 < sides ? r + kRecordBytes : 0u);
        }
        g_end = g_firstRoof + sides * kRecordBytes;
        Ps2FastWrite32(rdram, kPairs + 16u, g_firstRoof);
        Ps2FastWrite32(rdram, kPairs + 20u, g_firstRoof + (sides - 1u) * kRecordBytes);
        Ps2FastWrite32(rdram, kRoofList, kPairs + 16u);
        Ps2FastWrite32(rdram, kRoofList + 4u, 0u);
        Ps2FastWrite32(rdram, kPairs, g_firstInner);
        Ps2FastWrite32(rdram, kPairs + 4u, g_firstInner + (m - 1u) * kRecordBytes);
        Ps2FastWrite32(rdram, kPairs + 8u, g_firstOuter);
        Ps2FastWrite32(rdram, kPairs + 12u, g_firstOuter + (m - 1u) * kRecordBytes);
        std::cerr << "[cell] Hell in a Cell: " << n << " sides at " << g_numbers.walls << " round the "
                  << (vendetta_ring::activeSides() > 0 ? "six-sided ring" : "square ring") << ", " << g_numbers.height
                  << " high, ";
        if (doorFound)
            std::cerr << "the door from (" << door.ax << ", " << door.az << ") to (" << door.bx << ", " << door.bz << ")"
                      << std::endl;
        else
            std::cerr << "no door (the model marks none on a side): nobody gets out" << std::endl;
        if (g_log)
            for (uint32_t r = g_firstInner; r < g_end; r += kRecordBytes)
                std::cerr << "[cell]   wall " << Ps2FastRead16(rdram, r + 0x40u) << " flags 0x" << std::hex
                          << Ps2FastRead16(rdram, r + 0x42u) << std::dec << " from (" << readFloat(rdram, r) << ", "
                          << readFloat(rdram, r + 8u) << ") to (" << readFloat(rdram, r + 12u) << ", "
                          << readFloat(rdram, r + 20u) << ") facing (" << readFloat(rdram, r + 0x30u) << ", "
                          << readFloat(rdram, r + 0x38u) << ")" << std::endl;
    }

    // a place's distance from the cell's line, positive outside, negative inside (to the nearest side's line, within its
    // ends; past a corner, to the corner)
    float outsideBy(float x, float z)
    {
        const size_t n = g_outline.size();
        bool inside = false;
        float nearest = 1e9f;
        for (size_t i = 0, j = n - 1; i < n; j = i++)
        {
            const auto &a = g_outline[j], &b = g_outline[i];
            if ((b.second > z) != (a.second > z) && x < (a.first - b.first) * (z - b.second) / (a.second - b.second) + b.first)
                inside = !inside;
            const float dx = b.first - a.first, dz = b.second - a.second, len2 = dx * dx + dz * dz;
            const float t = std::clamp(((x - a.first) * dx + (z - a.second) * dz) / len2, 0.0f, 1.0f);
            const float px = a.first + dx * t - x, pz = a.second + dz * t - z;
            nearest = std::min(nearest, std::sqrt(px * px + pz * pz));
        }
        return inside ? -nearest : nearest;
    }

    bool fighting(uint8_t *rdram) { return Ps2FastRead32(rdram, kFightPhase) == 3u; }

    // FUN_0013e130(fighter, v): the anchor and the body points from the hips on moved by v
    void moveBy(uint8_t *rdram, uint32_t fighter, float vx, float vy, float vz)
    {
        writeFloat(rdram, fighter + kX, readFloat(rdram, fighter + kX) + vx);
        writeFloat(rdram, fighter + kY, readFloat(rdram, fighter + kY) + vy);
        writeFloat(rdram, fighter + kZ, readFloat(rdram, fighter + kZ) + vz);
        for (uint32_t i = 0; i < kMovedPoints; ++i)
        {
            const uint32_t p = fighter + kHips + 12u * i;
            writeFloat(rdram, p, readFloat(rdram, p) + vx);
            writeFloat(rdram, p + 4u, readFloat(rdram, p + 4u) + vy);
            writeFloat(rdram, p + 8u, readFloat(rdram, p + 8u) + vz);
        }
    }

    // the fighter's side this search. While the fight runs it is found by the hips at the fight's start (or when a test
    // puts the fighter somewhere) and changes only through the broken door's doorway (eachPicture). Before it, where the
    // hips are, but kept within kSticky of the line (the walk in from the entrance)
    int sideOf(uint8_t *rdram, uint32_t fighter)
    {
        const uint32_t player = Ps2FastRead32(rdram, fighter + kPlayer) & 3u;
        const float x = readFloat(rdram, fighter + kHips), z = readFloat(rdram, fighter + kHips + 8u);
        const float by = outsideBy(x, z);
        int &side = g_side[player];
        const int now = by > 0.0f ? 1 : 0;
        if (side < 0 || (!fighting(rdram) && std::fabs(by) > kSticky && now != side))
        {
            if (g_log || side >= 0)
                std::cerr << "[cell] player " << player << (side < 0 ? " starts " : " found ") << (now ? "outside" : "inside")
                          << " the cell at (" << x << ", " << z << ")" << std::endl;
            side = now;
        }
        return side;
    }

    // VENDETTA_CELLTEST_PLACE (tests): a player put on the floor at the fight's start, standing, as the cage's door leaves
    // a fighter on the floor (the place, the height 0, the place flags the floor's); at the height 10.5 in the ring
    bool g_placed[4] = {};
    // VENDETTA_CELLTEST_ROOF=1 (tests of the roof): a fighter put at the cell's top's height (the fifth number) is put on
    // the roof, standing
    bool roofTest()
    {
        static const bool on = []() { const char *v = std::getenv("VENDETTA_CELLTEST_ROOF"); return v && *v == '1'; }();
        return on;
    }
    bool onRoofAt(uint32_t f)
    {
        const uint32_t player = (f - kFighters) / kFighterSize;
        return g_on && f >= kFighters && player < 4u && (f - kFighters) % kFighterSize == 0u && g_onRoof[player];
    }
    void roofPlace(uint8_t *rdram, uint32_t f)
    {
        Ps2FastWrite16(rdram, f + kPlace,
                       static_cast<uint16_t>((Ps2FastRead16(rdram, f + kPlace) & ~(kInRing | kOnApron)) | kOnFloor));
    }
    // FUN_00132798(fighter), a move's end: the height 0 or 10.5 and the place flags by the move's +0x388 (then
    // FUN_00132830): on the roof, the roof's height and the floor's flag
    void settle(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        const uint32_t f = getRegU32(ctx, 4);
        if (onRoofAt(f))
        {
            writeFloat(rdram, f + kY, g_numbers.height);
            roofPlace(rdram, f);
            ctx->pc = getRegU32(ctx, 31);
            return;
        }
        g_settleOriginal(rdram, ctx, runtime);
    }
    // FUN_00132830(fighter): the place flags by the move's +0x388 (ring, floor or apron): on the roof, the floor's
    void settlePlace(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        const uint32_t f = getRegU32(ctx, 4);
        if (onRoofAt(f))
        {
            roofPlace(rdram, f);
            ctx->pc = getRegU32(ctx, 31);
            return;
        }
        g_settlePlaceOriginal(rdram, ctx, runtime);
    }
    // FUN_001b2230(slot): a fighter's silhouette into the shadow picture the floor and the mat are drawn with (the match's
    // picture, 0x11A1D4, each fighter in turn). One on the roof casts none down there (the user: "I dont think the
    // shadow should appear on teh floor if they are on top of the cell") but its own on the roof (the user's choice:
    // across the whole top, as the floor's): the game builds its silhouette as ever (the shadow body's bones posed into
    // the shadow picture's pixels: FUN_001ba208, the box and the shadow camera of this picture), but in the send's
    // place (FUN_001ba298, from 0x1B22D4) its triangles are read here and kept, nothing sent; the cell's draw lays them
    // on the roof (vendetta_cage_draw.cpp).
    PS2Runtime::RecompiledFunction g_silhouette = nullptr, g_shadowSend = nullptr;
    constexpr uint32_t kShadowSend = 0x1BA298u, kShadowSendFromSilhouette = 0x1B22D4u;
    bool g_captureNext = false;     // the next shadow send is a roof fighter's
    uint32_t g_lastSilhouette = 4u; // the last slot's silhouette (a lower one starts a new picture)
    int g_panelStage[8] = {}; // the roof's panels that break: each one's stage (0 whole, 1 and 2 damaged, 3 broken)
    int g_panelHits[8] = {};  // and the slams against it toward its next stage

    // The roof's panels: while a fighter on the roof receives a move (state 38 a grapple's, 42 a running grab's, 18 a
    // running attack's), the most clear air under its body: its lowest body point (+0x150 + 12k, 20 points) over its
    // floor (+0xD0), counted while its pelvis (point 0) is at standing height or above (the move's first picture, at
    // most 8.6: a fall backward lifts the feet a moment too, with the pelvis dropping). Started afresh with each move.
    struct SlamAir
    {
        uint32_t state = 0;
        float stand = 0.0f, most = 0.0f;
    };
    SlamAir g_slamAir[4];

    // The roof's panels: a fall through a broken one (marked when the panel breaks, started at the next picture's end:
    // off the roof, into state 102, our fall below; landed, lying in the ring)
    struct RoofFall
    {
        bool pending = false, on = false, slammed = false, landed = false;
        bool lying = false; // landed and lying: its down count (+0x3F4, set by state 22's first step) raised once
        float speed = 0.0f;
        int pictures = 0;
    };
    RoofFall g_falls[4];
    void trackSlamAir(uint8_t *rdram, uint32_t f, uint32_t player)
    {
        SlamAir &s = g_slamAir[player & 3u];
        const uint32_t state = Ps2FastRead32(rdram, f + kState);
        if ((state != 38u && state != 42u && state != 18u) || !g_onRoof[player & 3u])
        {
            s = SlamAir();
            return;
        }
        const float floor = readFloat(rdram, f + kY);
        const float pelvis = readFloat(rdram, f + 0x150u + 4u) - floor;
        if (s.state != state)
            s = SlamAir{state, std::min(pelvis, 8.6f), 0.0f};
        if (pelvis < s.stand)
            return;
        float lowest = 1e9f;
        for (uint32_t k = 0; k < 20u; ++k)
            lowest = std::min(lowest, readFloat(rdram, f + 0x150u + 12u * k + 4u) - floor);
        s.most = std::max(s.most, lowest);
    }
    std::vector<float> g_roofTriangles; // this picture's: x, y of three corners each, in the shadow picture's pixels
    void silhouette(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        const uint32_t slot = getRegU32(ctx, 4);
        if (slot <= g_lastSilhouette)
            g_roofTriangles.clear(); // a new picture's silhouettes
        g_lastSilhouette = slot;
        g_captureNext = slot < 4u && g_on && g_onRoof[Ps2FastRead32(rdram, kFighters + kFighterSize * slot + kPlayer) & 3u];
        g_silhouette(rdram, ctx, runtime);
    }

    // The shadow body's stream read as the shadow kernel (MPG #23 / #24) reads it: the stream at the part + its first
    // word (VIF: BASE, OFFSET, NOP, the setup UNPACK at VU 0x39, MSCALF, then per batch an UNPACK with flg at 0 and
    // MSCALF 5); each bone with a segment s >= 0 gives VU rows 0x3D + 4 s its + 0x150 (FUN_001ba298's copy). A batch:
    // row 0 {1-bone vertices, 2-bone vertices, strips, loose | 0x8000}; a 1-bone vertex one row [x y z palette address],
    // a 2-bone one [x y z 1][address A, weight A, address B, weight B]; p = rows x (x y z 1) (2 bones: each weighted,
    // added), the place p.xy / p.w (the picture's pixels, offset 1920); then the strips (a count and the vertices' VU
    // addresses) and the loose triangles (three addresses each).
    float realAt(const uint8_t *p) { float f; std::memcpy(&f, p, 4); return f; }
    uint32_t wordAt(const uint8_t *p) { uint32_t w; std::memcpy(&w, p, 4); return w; }
    bool readShadowBody(uint8_t *rdram, uint32_t part)
    {
        const uint8_t *p = rdram + (part & PS2_RAM_MASK);
        const uint32_t bytes = wordAt(p + 4), bones = wordAt(p + 8);
        const uint8_t *stream = p + (wordAt(p) & ~3u);
        if (bytes == 0u || bytes > 0x40000u || bones > 64u)
            return false;
        // the palette: VU address -> its 4 rows
        std::unordered_map<uint32_t, const float *> palette;
        for (uint32_t b = 0; b < bones; ++b)
        {
            const uint8_t *bone = p + 0x10u + 0x190u * b;
            const int32_t seg = static_cast<int32_t>(wordAt(bone + 8));
            if (seg >= 0)
                palette[0x3Du + 4u * static_cast<uint32_t>(seg)] = reinterpret_cast<const float *>(bone + 0x150);
        }
        auto xform = [](const float *m, const float v[4], float r[4]) {
            for (int j = 0; j < 4; ++j)
                r[j] = ((v[0] * m[j] + v[1] * m[4 + j]) + v[2] * m[8 + j]) + v[3] * m[12 + j];
        };
        uint32_t at = 0, base = 0, offset = 0, dbf = 0;
        bool pending = false;
        uint32_t batchAt = 0, batchRows = 0;
        std::vector<float> place; // per batch row: x, y (a vertex's at its first row)
        while (at + 4u <= bytes)
        {
            const uint32_t w = wordAt(stream + at);
            const uint32_t imm = w & 0xFFFFu, num = (w >> 16) & 0xFFu, cmd = (w >> 24) & 0x7Fu;
            at += 4;
            if (cmd == 0x00u || cmd == 0x10u || cmd == 0x11u || cmd == 0x13u)
                continue;
            if (cmd == 0x03u)
                base = imm;
            else if (cmd == 0x02u)
                offset = imm, dbf = 0;
            else if (cmd == 0x14u || cmd == 0x15u || cmd == 0x17u)
            {
                if (pending)
                {
                    pending = false;
                    const uint32_t top = base + (dbf ? offset : 0u);
                    const uint8_t *rows = stream + batchAt;
                    const uint32_t one = wordAt(rows) & 0xFFFFu, two = wordAt(rows + 4) & 0xFFFFu;
                    const uint32_t strips = wordAt(rows + 8) & 0xFFFFu, loose = wordAt(rows + 12) & 0x7FFFu;
                    const uint32_t vertexRows = one + 2u * two;
                    if (1u + vertexRows > batchRows)
                        return false;
                    place.assign(2u * batchRows, 0.0f);
                    uint32_t row = 1;
                    for (uint32_t v = 0; v < one + two; ++v)
                    {
                        const uint8_t *r = rows + 16u * row;
                        float pos[4] = {realAt(r), realAt(r + 4), realAt(r + 8), 1.0f}, q[4];
                        if (v < one)
                        {
                            const auto m = palette.find(wordAt(r + 12) & 0xFFFFu);
                            if (m == palette.end())
                                return false;
                            xform(m->second, pos, q);
                            row += 1;
                        }
                        else
                        {
                            const uint8_t *wr = r + 16;
                            const auto a = palette.find(wordAt(wr) & 0xFFFFu), b = palette.find(wordAt(wr + 8) & 0xFFFFu);
                            if (a == palette.end() || b == palette.end())
                                return false;
                            float qa[4], qb[4];
                            xform(a->second, pos, qa);
                            xform(b->second, pos, qb);
                            for (int c = 0; c < 4; ++c)
                                q[c] = qa[c] * realAt(wr + 4) + qb[c] * realAt(wr + 12);
                            row += 2;
                        }
                        const uint32_t first = row - (v < one ? 1u : 2u);
                        const float wq = q[3] != 0.0f ? q[3] : 1.0f;
                        place[2u * first] = q[0] / wq - 1920.0f;
                        place[2u * first + 1u] = q[1] / wq - 1920.0f;
                    }
                    const uint32_t words = (batchRows - 1u - vertexRows) * 4u;
                    const uint8_t *idx = rows + 16u * (1u + vertexRows);
                    uint32_t k = 0;
                    auto corner = [&](uint32_t address, float &x, float &y) {
                        const uint32_t r = (address & 0xFFFFu) - top;
                        if (r < 1u || r >= batchRows)
                            return false;
                        x = place[2u * r], y = place[2u * r + 1u];
                        return true;
                    };
                    auto keep = [&](const float c[6]) { g_roofTriangles.insert(g_roofTriangles.end(), c, c + 6); };
                    for (uint32_t s = 0; s < strips; ++s)
                    {
                        if (k >= words)
                            return false;
                        const uint32_t count = wordAt(idx + 4u * k++);
                        if (k + count > words || count < 3u)
                            return false;
                        float c[6];
                        for (uint32_t j = 0; j < count; ++j)
                        {
                            c[0] = c[2], c[1] = c[3], c[2] = c[4], c[3] = c[5];
                            if (!corner(wordAt(idx + 4u * (k + j)), c[4], c[5]))
                                return false;
                            if (j >= 2u)
                                keep(c);
                        }
                        k += count;
                    }
                    if (k + 3u * loose > words)
                        return false;
                    for (uint32_t t = 0; t < loose; ++t)
                    {
                        float c[6];
                        for (int j = 0; j < 3; ++j)
                            if (!corner(wordAt(idx + 4u * (k + 3u * t + j)), c[2 * j], c[2 * j + 1]))
                                return false;
                        keep(c);
                    }
                }
                dbf ^= 1u;
            }
            else if (cmd >= 0x60u)
            {
                const uint32_t vn = (cmd >> 2) & 3u, vl = cmd & 3u, rows = num ? num : 256u;
                if (vn != 3u || vl != 0u)
                    return false; // V4-32 only
                if ((imm >> 15) & 1u)
                {
                    if ((imm & 0x3FFu) != 0u)
                        return false;
                    batchAt = at, batchRows = rows, pending = true;
                }
                at += rows * 16u;
            }
            else
                return false;
        }
        return true;
    }

    // FUN_001ba298(shadow body): its bones' rows into its stream, then the stream to the shadow kernel; a roof
    // fighter's (from its silhouette, 0x1B22D4): read and kept instead, nothing sent
    void shadowSend(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        if (g_captureNext && getRegU32(ctx, 31) == kShadowSendFromSilhouette)
        {
            g_captureNext = false;
            const size_t before = g_roofTriangles.size();
            if (!readShadowBody(rdram, getRegU32(ctx, 4)))
            {
                g_roofTriangles.resize(before);
                static int told = 0;
                if (told++ < 3)
                    std::cerr << "[cell] the roof's shadow: a silhouette this reader doesn't know: none" << std::endl;
            }
            ctx->pc = getRegU32(ctx, 31);
            return;
        }
        g_shadowSend(rdram, ctx, runtime);
    }
    // FUN_0013cfe0, state 2's check 7, the run start (circle held, +0x668 & 0x2000; 0 = no run, the later checks go on):
    // a computer on the roof never runs (the user, 2026-11-25: "Do 1"). Up there a run goes on until the roof's edge
    // stops it, and with no ropes to send it back across, the computer's fights lived along the edges (70 % of its time
    // 40 or more out, the runs carrying it out three times as far as in); answered 0, its stick walks it there instead.
    PS2Runtime::RecompiledFunction g_runCheck = nullptr;
    constexpr uint32_t kRunCheck = 0x13CFE0u;
    void runCheck(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        const uint32_t f = getRegU32(ctx, 4);
        if (onRoofAt(f) && (Ps2FastRead8(rdram, f + kSideByte) & kComputer) != 0u)
        {
            SET_GPR_U64(ctx, 2, 0u);
            ctx->pc = getRegU32(ctx, 31);
            return;
        }
        g_runCheck(rdram, ctx, runtime);
    }
    // FUN_0013bf18, state 2's check: climbing a turnbuckle: never from the roof
    void turnbuckleStart(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        if (onRoofAt(getRegU32(ctx, 4)))
        {
            SET_GPR_U64(ctx, 2, 0u);
            ctx->pc = getRegU32(ctx, 31);
            return;
        }
        g_turnbuckleStart(rdram, ctx, runtime);
    }
    // each picture, a fighter on the roof found at another height (a way of changing it not hooked): put back, a line
    void roofHold(uint8_t *rdram, uint32_t f)
    {
        const uint32_t player = Ps2FastRead32(rdram, f + kPlayer) & 3u;
        if (!g_onRoof[player])
            return;
        const float y = readFloat(rdram, f + kY);
        if (std::fabs(y - g_numbers.height) < 0.01f)
            return;
        std::cerr << "[cell] roof: player " << player << " found at height " << y << " (state " << Ps2FastRead32(rdram, f + kState)
                  << ", place 0x" << std::hex << Ps2FastRead16(rdram, f + kPlace) << std::dec << "): put back on the roof"
                  << std::endl;
        moveBy(rdram, f, 0.0f, g_numbers.height - y, 0.0f);
        roofPlace(rdram, f);
    }
    void testPlace(uint8_t *rdram, uint32_t fighter)
    {
        static const char *asked = std::getenv("VENDETTA_CELLTEST_PLACE");
        if (!asked || !*asked)
            return;
        const uint32_t player = Ps2FastRead32(rdram, fighter + kPlayer) & 3u;
        if (Ps2FastRead32(rdram, kFightPhase) != 3u)
        {
            g_placed[player] = false;
            return;
        }
        if (g_placed[player] || Ps2FastRead32(rdram, fighter + kState) != 2u)
            return;
        for (const char *at = asked; at && *at; at = std::strchr(at, ';') ? std::strchr(at, ';') + 1 : nullptr)
        {
            unsigned who = 9u;
            float x = 0.0f, z = 0.0f, facing = 0.0f, y = 0.0f;
            if (std::sscanf(at, "%u:%f,%f,%f,%f", &who, &x, &z, &facing, &y) >= 3 && who == player)
            {
                // the body points with it, so its side is found where it was put (y: a height, tests of the roof)
                moveBy(rdram, fighter, x - readFloat(rdram, fighter + kX), y - readFloat(rdram, fighter + kY),
                       z - readFloat(rdram, fighter + kZ));
                writeFloat(rdram, fighter + kFacing, facing);
                writeFloat(rdram, fighter + kClipFacing, facing);
                // the mat's height (10.5): in the ring; anything else: on the floor (at a height: the roof's tests)
                const bool ring = std::fabs(y - 10.5f) < 0.01f;
                Ps2FastWrite16(rdram, fighter + kPlace, static_cast<uint16_t>(
                                                            (Ps2FastRead16(rdram, fighter + kPlace) & ~(kInRing | kOnApron | kOnFloor)) |
                                                            (ring ? kInRing : kOnFloor)));
                g_side[player] = -1;
                if (roofTest() && y > 20.0f)
                    g_onRoof[player] = true;
                std::cerr << "[cell] test: player " << player << (ring ? " put in the ring at (" : " put on the floor at (") << x << ", " << z << ")"
                          << (y != 0.0f ? " at a height " + std::to_string(y) : std::string()) << std::endl;
            }
        }
        g_placed[player] = true;
    }

    // a floor list with the faces of one side in front
    uint32_t sideList(uint8_t *rdram, uint32_t list, int side)
    {
        if (const auto found = g_lists[side].find(list); found != g_lists[side].end())
            return found->second;
        if (g_listsUsed >= kMaxLists)
            return list;
        const uint32_t out = kLists + kListBytes * g_listsUsed++;
        uint32_t at = out;
        Ps2FastWrite32(rdram, at, kPairs + 8u * static_cast<uint32_t>(side));
        at += 4u;
        for (uint32_t entry = list; Ps2FastRead32(rdram, entry) != 0u && at + 4u < out + kListBytes; entry += 4u, at += 4u)
            Ps2FastWrite32(rdram, at, Ps2FastRead32(rdram, entry));
        Ps2FastWrite32(rdram, at, 0u);
        g_lists[side][list] = out;
        if (g_log)
            std::cerr << "[cell] the floor list at 0x" << std::hex << list << " given the cell's " << (side ? "outer" : "inner")
                      << " faces (0x" << out << ")" << std::dec << std::endl;
        return out;
    }

    bool on(uint8_t *rdram) { return g_on && !g_newMatch && fighting(rdram); }

    uint32_t fighterAt(int i) { return kFighters + kFighterSize * static_cast<uint32_t>(i); }
    bool present(uint8_t *rdram, uint32_t fighter) { return Ps2FastRead32(rdram, fighter + kPlayer) != 0xFFFFFFFFu; }

    // the line from a to b crosses the line from c to d
    bool crosses(float ax, float az, float bx, float bz, float cx, float cz, float dx, float dz)
    {
        auto turn = [](float px, float pz, float qx, float qz, float rx, float rz) {
            return (qx - px) * (rz - pz) - (qz - pz) * (rx - px);
        };
        const float d1 = turn(cx, cz, dx, dz, ax, az), d2 = turn(cx, cz, dx, dz, bx, bz);
        const float d3 = turn(ax, az, bx, bz, cx, cz), d4 = turn(ax, az, bx, bz, dx, dz);
        return ((d1 > 0.0f) != (d2 > 0.0f)) && ((d3 > 0.0f) != (d4 > 0.0f));
    }

    // a wall of the cell between two fighters: the line between their hips crosses one of the pieces (the door's while it
    // stands)
    bool apartNow(uint8_t *rdram, uint32_t a, uint32_t b)
    {
        if (!on(rdram) || a == 0u || b == 0u || a == b)
            return false;
        // one on the roof and one not: two levels, nothing reaches between them (the user: "i shouldnt be able to
        // interact with someone when im on top of the cage and they are not, only when we are on the same level")
        // (one on the cell's wall, climbing, is a level of its own: going over the top its hips pass inside the cell's
        // line 70 up, and the body push shoved one standing inside below)
        auto level = [&](uint32_t f) {
            return g_onRoof[Ps2FastRead32(rdram, f + kPlayer) & 3u] ? 2 : vendetta_cage::climbing(rdram, f) ? 1 : 0;
        };
        if (level(a) != level(b))
            return true;
        const float ax = readFloat(rdram, a + kHips), az = readFloat(rdram, a + kHips + 8u);
        const float bx = readFloat(rdram, b + kHips), bz = readFloat(rdram, b + kHips + 8u);
        for (const Piece &p : g_pieces)
            if (!(p.door && g_doorBroken) && crosses(ax, az, bx, bz, p.ax, p.az, p.bx, p.bz))
                return true;
        return false;
    }

    // a place by the doorway: along the door from its first post (u) and out of the cell (v)
    void doorPlace(float x, float z, float &u, float &v)
    {
        const Piece &p = g_pieces[g_door];
        u = (x - p.ax) * g_doorAlongX + (z - p.az) * g_doorAlongZ;
        v = (x - p.ax) * p.nx + (z - p.az) * p.nz;
    }
    bool inDoorway(float x, float z)
    {
        if (g_door < 0)
            return false;
        float u, v;
        doorPlace(x, z, u, v);
        return u >= -0.5f && u <= g_doorWidth + 0.5f && std::fabs(v) < 8.0f;
    }

    // a line now and then for each kind of thing kept apart (with VENDETTA_CELLLOG)
    void keptApart(uint8_t *rdram, uint32_t a, uint32_t b, int kind, const char *what)
    {
        static uint32_t told[8] = {};
        if (!g_log || told[kind]++ % 120u != 0u)
            return;
        std::cerr << "[cell] across the wall: " << what << " (player " << (Ps2FastRead32(rdram, a + kPlayer) & 3u)
                  << " state " << Ps2FastRead32(rdram, a + kState) << ", player " << (Ps2FastRead32(rdram, b + kPlayer) & 3u)
                  << " state " << Ps2FastRead32(rdram, b + kState) << ")" << std::endl;
    }

    // Each picture while the fight runs: a fighter through the broken door's doorway changes side; one in the doorway is
    // moved toward its middle; a door shake a hit stopped is ended; then each fighter (but a shaker, placed by its own
    // state) is handed to vendetta_wallkeep with the cell's pieces on its side (the door's while it stands), which keeps
    // its hips and, while a move carries it, its limbs off them
    void setState(uint8_t *rdram, uint32_t f, uint32_t state); // (below, with the door)
    void eachPicture(uint8_t *rdram, std::vector<vendetta_wallkeep::Fighter> &out)
    {
        for (int i = 0; i < 4; ++i)
        {
            const uint32_t f = fighterAt(i);
            if (!present(rdram, f))
                continue;
            const uint32_t player = Ps2FastRead32(rdram, f + kPlayer) & 3u;
            int side = sideOf(rdram, f);
            float x = readFloat(rdram, f + kHips), z = readFloat(rdram, f + kHips + 8u);
            DoorShake &shake = g_shakes[player];
            if (shake.on && Ps2FastRead32(rdram, f + kState) != kShakeState)
            {
                std::cerr << "[cell] player " << player << "'s shake of the door stopped (state "
                          << Ps2FastRead32(rdram, f + kState) << "): the door keeps its damage, "
                          << static_cast<int>(g_doorDamage * 100.0f + 0.5f) << "%" << std::endl;
                shake = DoorShake();
            }
            roofHold(rdram, f);
            trackSlamAir(rdram, f, player);
            // VENDETTA_CELLTEST_FALL=<seconds> (tests): that long into the fight, the panel under the first fighter
            // breaks as a slam would break it, and everyone on it falls through
            if (i == 0)
            {
                static const int fallAt = []() { const char *v = std::getenv("VENDETTA_CELLTEST_FALL"); return v ? std::atoi(v) * 60 : -1; }();
                static int pictures = 0;
                if (fallAt > 0 && ++pictures == fallAt && g_onRoof[player])
                {
                    const int panel = vendetta_cage::cellPanelAt(x, z);
                    std::cerr << "[cell] test: the panel under player " << player << " breaks (panel " << panel << ")" << std::endl;
                    if (panel >= 0)
                    {
                        g_panelStage[panel] = 3;
                        const uint32_t state = Ps2FastRead32(rdram, f + kState);
                        vendetta_cell::panelBroke(rdram, panel, state == 38u || state == 42u || state == 18u ? f : 0u);
                    }
                }
            }
            if (g_falls[player].lying && Ps2FastRead32(rdram, f + kState) == kLyingState &&
                Ps2FastRead32(rdram, f + 0x44u) > 0u)
            {
                // lying after a fall through the roof: state 22's first step worked the game's down time out into
                // +0x3F4 (pictures, counting down; twice as fast while mashing); at least cell.json's fall's
                g_falls[player].lying = false;
                const float down = readFloat(rdram, f + 0x3F4u), least = g_numbers.panelFallDown * 60.0f;
                if (down < least)
                    writeFloat(rdram, f + 0x3F4u, least);
                std::cerr << "[cell] panels: player " << player << " lies " << std::max(down, least) / 60.0f
                          << " s after the fall (the game's down time " << down / 60.0f << " s)" << std::endl;
            }
            else if (g_falls[player].lying && Ps2FastRead32(rdram, f + kState) != kLyingState &&
                     Ps2FastRead32(rdram, f + kState) != kShakeState)
                g_falls[player].lying = false; // (up, or something else, before lying)
            if (g_falls[player].pending)
            {
                // the fall starts: off the roof (its shadow and sounds the floor's again), into state 102 (our fall)
                RoofFall &r = g_falls[player];
                r.pending = false, r.on = true, r.landed = false, r.speed = 0.0f, r.pictures = 0;
                g_onRoof[player] = false;
                setState(rdram, f, kShakeState);
                std::cerr << "[cell] panels: player " << player << " falls through the roof (state "
                          << Ps2FastRead32(rdram, f + 0x4Cu) << ", " << (r.slammed ? "the one slammed" : "standing on it")
                          << ")" << std::endl;
            }
            if (g_trace)
            {
                static uint32_t picture = 0u;
                if (i == 0)
                    ++picture;
                const float ax = readFloat(rdram, f + kX), az = readFloat(rdram, f + kZ);
                std::cerr << "[celltrace] " << picture << " p" << player << " side " << side << " state "
                          << Ps2FastRead32(rdram, f + kState) << "." << Ps2FastRead32(rdram, f + 0x44u) << " action "
                          << Ps2FastRead32(rdram, 0x22BDE8u + 0x3C0u * static_cast<uint32_t>(i) + 0x0Cu) << " clip 0x"
                          << std::hex << Ps2FastRead32(rdram, f + 0xFCu) << std::dec << " frame "
                          << readFloat(rdram, f + 0x110u) << " hips " << x << " " << z << " anchor " << ax << " " << az
                          << " out " << outsideBy(x, z) << " edge " << (Ps2FastRead32(rdram, f + 0x764u) != 0u)
                          << " walls 0x" << std::hex << Ps2FastRead32(rdram, f + 0x79Cu) << " 0x"
                          << Ps2FastRead32(rdram, f + 0x7A0u) << " stick 0x" << Ps2FastRead32(rdram, f + kHeld)
                          << " run 0x" << Ps2FastRead16(rdram, f + 0x5B6u) << std::dec << " facing "
                          << readFloat(rdram, f + kFacing) << " clipfacing " << readFloat(rdram, f + kClipFacing)
                          << " y " << readFloat(rdram, f + kY) << " place 0x" << std::hex
                          << Ps2FastRead16(rdram, f + kPlace) << std::dec << " hy " << readFloat(rdram, f + kHips + 4u)
                          << std::endl;
            }
            if (g_onRoof[player])
            {
                // on the roof: held inside its edge (a body a move carries too); none of the cell's sides
                vendetta_wallkeep::Fighter kept{f, {}};
                kept.solids.push_back({g_outline, true, 1e9f, kKeep});
                out.push_back(std::move(kept));
                continue;
            }
            if (shake.on || side < 0 || Ps2FastRead32(rdram, f + kState) == kShakeState)
                continue; // the door's shaker, a climber and the climb's shaker are placed by their own state
            const float by = outsideBy(x, z);
            const bool wrong = side == 0 ? by > 0.0f : by < 0.0f;
            if (wrong && g_doorBroken && inDoorway(x, z))
            {
                side = 1 - side;
                g_side[player] = side;
                std::cerr << "[cell] player " << player << " through the doorway: now " << (side ? "outside" : "inside")
                          << " (state " << Ps2FastRead32(rdram, f + kState) << ", hips " << x << ", " << z << ")" << std::endl;
            }
            else if (g_doorBroken && g_door >= 0)
            {
                // in the doorway's mouth (nearer the line than a wall lets a body come): toward its middle
                float u, v;
                doorPlace(x, z, u, v);
                if (std::fabs(v) < kKeep + 0.7f && u > -1.5f && u < g_doorWidth + 1.5f)
                {
                    const float lo = std::min(kFunnel, g_doorWidth * 0.5f), hi = std::max(g_doorWidth - kFunnel, lo);
                    const float shift = u < lo ? std::min(kFunnelStep, lo - u) : u > hi ? -std::min(kFunnelStep, u - hi) : 0.0f;
                    if (shift != 0.0f)
                    {
                        moveBy(rdram, f, g_doorAlongX * shift, 0.0f, g_doorAlongZ * shift);
                        if (g_log)
                            std::cerr << "[cell] player " << player << " in the doorway: moved " << shift << " toward its middle"
                                      << std::endl;
                    }
                }
            }
            vendetta_wallkeep::Fighter kept{f, {}};
            if (side == 0)
            {
                // inside: each piece facing in (a corner from inside: both its sides hold a place)
                for (const Piece &pc : g_pieces)
                    if (!(pc.door && g_doorBroken))
                        kept.walls.push_back({pc.ax, pc.az, pc.bx, pc.bz, -pc.nx, -pc.nz, g_numbers.height, kKeep});
            }
            else
            {
                // outside: the cell as a whole (one-sided pieces would send a hand inside the cell by a corner out through
                // the side round the corner, a runner along the cell shoved along it every picture), the doorway open once
                // the door is broken; and the barricade (the game's outside wall; an arena's own outside walls are given by
                // vendetta_walls.cpp), on a strip of about 15 a move would otherwise carry a body through it; the limbs of a
                // walker or a runner let over it (the game's push holds them there, a hand over it as in any match)
                kept.solids.push_back({g_shape, false, g_numbers.height, kKeep, g_doorBroken ? g_shapeDoor : -1});
                if (!vendetta_walls::moved())
                {
                    const float w = vendetta_walls::kGameWall;
                    kept.solids.push_back({{{w, -w}, {w, w}, {-w, w}, {-w, -w}}, true, 1e9f, kKeep, -1, true});
                }
            }
            out.push_back(std::move(kept));
        }
    }

    // ---- the door ----
    void setState(uint8_t *rdram, uint32_t f, uint32_t state) // FUN_001015d0's writes (a leaf), as the cage's climb does
    {
        uint16_t flags = static_cast<uint16_t>(Ps2FastRead16(rdram, f + 0x5B4u) & 0xF9F7u);
        Ps2FastWrite16(rdram, f + 0x5B2u, static_cast<uint16_t>(Ps2FastRead16(rdram, f + 0x5B2u) & 0xDE9Fu));
        Ps2FastWrite8(rdram, f + 0x5C3u, static_cast<uint8_t>(Ps2FastRead8(rdram, f + 0x5C3u) & 0xFBu));
        Ps2FastWrite16(rdram, f + 0x5ACu, static_cast<uint16_t>(Ps2FastRead16(rdram, f + 0x5ACu) | 1u));
        Ps2FastWrite8(rdram, f + 0x5BAu, static_cast<uint8_t>(Ps2FastRead8(rdram, f + 0x5BAu) | 0x10u | 0x1u));
        Ps2FastWrite32(rdram, f + 0x4Cu, Ps2FastRead32(rdram, f + 0x40u));
        Ps2FastWrite32(rdram, f + 0x50u, Ps2FastRead32(rdram, f + 0x44u));
        Ps2FastWrite32(rdram, f + 0x40u, state);
        Ps2FastWrite32(rdram, f + 0x44u, 0u);
        Ps2FastWrite32(rdram, f + 0x48u, 0u);
        Ps2FastWrite32(rdram, f + 0x438u, 0u);
        Ps2FastWrite16(rdram, f + 0x5AEu, 0u);
        Ps2FastWrite16(rdram, f + 0x5B0u, 0u);
        Ps2FastWrite8(rdram, f + 0x5C8u, 0u);
        Ps2FastWrite8(rdram, f + 0x5C7u, 0u);
        Ps2FastWrite8(rdram, f + 0x5C9u, 0u);
        Ps2FastWrite32(rdram, f + 0x790u, 0u);
        if (state != 0x16u)
            flags &= 0xF7FFu;
        if (state == kStanding)
        {
            Ps2FastWrite32(rdram, f + 0xCD0u, 0xFFFFFFFFu);
            flags &= 0xFFFBu;
        }
        Ps2FastWrite16(rdram, f + 0x5B4u, flags);
    }

    // the routine's end: back to the caller, or by way of FUN_00132158(fighter, clip, flags) (the one game routine a
    // picture calls, as its last step: it returns there itself)
    void finish(uint8_t *rdram, R5900Context *ctx, uint32_t fighter, uint32_t clipNumber, uint32_t flags = 0u)
    {
        const uint32_t id = clipNumber ? vendetta_animations_cageClip(clipNumber) : 0u;
        if (!id)
        {
            ctx->pc = getRegU32(ctx, 31);
            return;
        }
        SET_GPR_U64(ctx, 4, fighter);
        SET_GPR_U64(ctx, 5, id);
        SET_GPR_U64(ctx, 6, flags);
        g_runtime->lookupFunction(kPlayClip)(rdram, ctx, g_runtime);
    }

    // the door's taps for this fighter: cell.json's, times the cage's factor by the momentum meter
    int32_t doorTapsFor(uint8_t *rdram, uint32_t fighter)
    {
        const vendetta_cage::LeaveNumbers &l = vendetta_cage::cageFile().leave;
        const float m = std::clamp(readFloat(rdram, fighter + kMomentum) / 100.0f, 0.0f, 1.0f);
        const float times = l.tapsEmpty + (l.tapsFull - l.tapsEmpty) * m;
        return std::max(1, static_cast<int32_t>(std::lround(g_numbers.doorTaps * times)));
    }

    // the door broken: its faces (the last of each chain) taken out, the broken door drawn
    void breakDoor(uint8_t *rdram, uint32_t player)
    {
        g_doorBroken = true;
        const uint32_t m = static_cast<uint32_t>(g_pieces.size());
        if (m >= 2u)
            for (const uint32_t first : {g_firstInner, g_firstOuter})
            {
                const uint32_t before = first + (m - 2u) * kRecordBytes;
                Ps2FastWrite32(rdram, before + 0x48u, 0u);
                Ps2FastWrite32(rdram, kPairs + (first == g_firstInner ? 4u : 12u), before);
            }
        vendetta_cage::cellDoorBroken(true);
        std::cerr << "[cell] player " << player << " broke the door: the doorway is open for the rest of the match"
                  << std::endl;
    }

    void hideBar(uint8_t *rdram, uint32_t fighter)
    {
        Ps2FastWrite8(rdram, fighter + kBarBits, static_cast<uint8_t>(Ps2FastRead8(rdram, fighter + kBarBits) & ~kBar));
    }

    // state 2's cross checks: cross with the stick toward the door, standing on the floor inside near it, the door still
    // whole: the door's shake (state 102 runs this picture)
    bool tryDoorShake(uint8_t *rdram, R5900Context *ctx, uint32_t fighter)
    {
        if (!on(rdram) || g_door < 0 || g_doorBroken || !vendetta_animations_cageClip(kShakeLoop) ||
            !(Ps2FastRead32(rdram, fighter + kPressed) & kCross) || !(Ps2FastRead16(rdram, fighter + kPlace) & kOnFloor) ||
            sideOf(rdram, fighter) != 0)
            return false;
        const Piece &d = g_pieces[static_cast<size_t>(g_door)];
        if (!(Ps2FastRead32(rdram, fighter + kHeld) & stickInto(-d.nx, -d.nz)))
            return false;
        float u, v;
        doorPlace(readFloat(rdram, fighter + kHips), readFloat(rdram, fighter + kHips + 8u), u, v);
        if (u < 1.0f || u > g_doorWidth - 1.0f || v < -10.0f || v > 0.0f)
            return false;
        const uint32_t player = Ps2FastRead32(rdram, fighter + kPlayer) & 3u;
        g_shakes[player] = DoorShake();
        g_shakes[player].on = true;
        g_shakes[player].away = stickInto(d.nx, d.nz);
        setState(rdram, fighter, kShakeState);
        std::cerr << "[cell] player " << player << " shakes the door (its damage so far "
                  << static_cast<int>(g_doorDamage * 100.0f + 0.5f) << "%, " << doorTapsFor(rdram, fighter)
                  << " taps for all of it)" << std::endl;
        SET_GPR_U64(ctx, 2, 1u);
        ctx->pc = getRegU32(ctx, 31);
        return true;
    }

    void edgeCross(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        g_runtime = runtime;
        if (onRoofAt(getRegU32(ctx, 4)))
        {
            SET_GPR_U64(ctx, 2, 0u); // no edge on the roof (the ring's, the apron's)
            ctx->pc = getRegU32(ctx, 31);
            return;
        }
        if (!tryDoorShake(rdram, ctx, getRegU32(ctx, 4)))
            g_edgeCross(rdram, ctx, runtime);
    }
    void grabCheck(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        g_runtime = runtime;
        if (!tryDoorShake(rdram, ctx, getRegU32(ctx, 4)))
            g_grabCheck(rdram, ctx, runtime);
    }

    // A fall through a broken panel, each picture in state 102: down by gravity (the climb's fall's: a body's real one
    // times cage.json's "the fall into the ring, times gravity") from the roof to the ring's mat (10.5: the middle
    // panels are all over the ring); the one slammed keeps its move's clip playing (the pose its slam left it in),
    // anyone else the cage's falling pose (0x3241). Landed: cell.json's fall damage taken (never below its least), the
    // size kept as the last hit (+0x40C: the time it stays down), in the ring; the one slammed lying at once on the side
    // its move ends on (the playback ending +0x38C if a lying one, 51-78, else face up or down by +0x5B2 bit 0), anyone
    // else the cage's landing (0x3242, flat, face up) and then lying face up (51).
    constexpr uint32_t kLying = 0x16u, kEnding = 0x3ECu, kPlayEnding = 0x38Cu, kLastHit = 0x40Cu;
    constexpr uint32_t kHealth = 0x3A8u, kFullHealth = 0x3ACu;
    constexpr uint32_t kFallingClip = 0x3241u, kLandingClip = 0x3242u;
    constexpr float kMatHeight = 10.5f;
    void lieDown(uint8_t *rdram, uint32_t f, uint32_t ending)
    {
        Ps2FastWrite32(rdram, f + kEnding, ending);
        const uint16_t b = static_cast<uint16_t>(Ps2FastRead16(rdram, f + 0x5B2u));
        Ps2FastWrite16(rdram, f + 0x5B2u, static_cast<uint16_t>((ending & 1u) ? (b & ~1u) : (b | 1u)));
        setState(rdram, f, kLying);
    }
    void roofFallState(uint8_t *rdram, R5900Context *ctx, uint32_t f, uint32_t player)
    {
        RoofFall &r = g_falls[player];
        ++r.pictures;
        if (r.landed)
        {
            if (readFloat(rdram, f + kRemaining) > 0.0f && r.pictures < 600)
            {
                ctx->pc = getRegU32(ctx, 31);
                return;
            }
            lieDown(rdram, f, 51u);
            r = RoofFall();
            r.lying = true;
            finish(rdram, ctx, f, 0u);
            return;
        }
        const float times = vendetta_cage::cageFile().numbers.fallGravity;
        r.speed += 9.8f * (22.0f / 1.85f) / 3600.0f * (times > 0.0f ? times : 1.0f);
        const float y = readFloat(rdram, f + kY);
        if (y - r.speed > kMatHeight)
        {
            moveBy(rdram, f, 0.0f, -r.speed, 0.0f);
            if (r.pictures == 1 && !r.slammed)
                finish(rdram, ctx, f, kFallingClip, 2u);
            else
                ctx->pc = getRegU32(ctx, 31);
            return;
        }
        // landed on the mat
        moveBy(rdram, f, 0.0f, kMatHeight - y, 0.0f);
        Ps2FastWrite16(rdram, f + kPlace,
                       static_cast<uint16_t>((Ps2FastRead16(rdram, f + kPlace) & ~(kOnApron | kOnFloor | 0x100u)) | kInRing));
        const float full = readFloat(rdram, f + kFullHealth), health = readFloat(rdram, f + kHealth);
        const float after = std::max(std::min(health, full * g_numbers.panelFallLeaves / 100.0f),
                                     health - full * g_numbers.panelFallDamage / 100.0f);
        writeFloat(rdram, f + kHealth, after);
        writeFloat(rdram, f + kLastHit, health - after);
        std::cerr << "[cell] panels: player " << player << " lands in the ring after " << r.pictures << " pictures, health "
                  << health << " -> " << after << " (of " << full << ")" << std::endl;
        if (r.slammed)
        {
            const uint32_t played = Ps2FastRead32(rdram, f + kPlayEnding);
            const uint32_t ending = played >= 51u && played <= 78u ? played : (Ps2FastRead16(rdram, f + 0x5B2u) & 1u) ? 52u : 51u;
            lieDown(rdram, f, ending);
            r = RoofFall();
            r.lying = true;
            finish(rdram, ctx, f, 0u);
            return;
        }
        r.landed = true, r.pictures = 0;
        finish(rdram, ctx, f, kLandingClip, 0u);
    }

    // state 102 in a cell match, each picture: the door's shake (the grab, shaking with the bar, letting go)
    void doorState(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        g_runtime = runtime;
        const uint32_t fighter = getRegU32(ctx, 4);
        const uint32_t player = Ps2FastRead32(rdram, fighter + kPlayer) & 3u;
        if (g_falls[player].on)
        {
            roofFallState(rdram, ctx, fighter, player);
            return;
        }
        if (vendetta_cage::cellClimbState(rdram, ctx, runtime))
            return; // a climber on the cell's wall, or shaking one off it
        DoorShake &s = g_shakes[player];
        if (!s.on || g_door < 0)
        {
            s = DoorShake();
            setState(rdram, fighter, kStanding);
            finish(rdram, ctx, fighter, 0u);
            return;
        }
        const Piece &d = g_pieces[static_cast<size_t>(g_door)];
        ++s.pictures;
        writeFloat(rdram, fighter + kFacing, std::atan2(d.nx, d.nz) * 180.0f / 3.14159265f);
        if (s.pictures == 1)
        {
            // at the door's middle, as near it as the shake's clips let the body come (their farthest reach ahead at the
            // door's line), inside the grab's blend
            float most = -1e9f;
            for (uint32_t clip : {kShakeGrab, kShakeLoop, kShakeLetGo})
            {
                float ahead = 0.0f, behind = 0.0f;
                if (vendetta_cage::clipBodyReach(rdram, fighter, clip, 1e9f, ahead, behind))
                    most = std::max(most, ahead);
            }
            float u, v;
            doorPlace(readFloat(rdram, fighter + kX), readFloat(rdram, fighter + kZ), u, v);
            const float toU = g_doorWidth * 0.5f - u, toV = (most > -1e8f ? -most - 0.2f : -6.0f) - v;
            moveBy(rdram, fighter, g_doorAlongX * toU + d.nx * toV, 0.0f, g_doorAlongZ * toU + d.nz * toV);
            if (g_log)
                std::cerr << "[cell] door: player " << player << " placed " << toU << " along, " << toV << " out (its clips"
                          << " reach " << most << " ahead)" << std::endl;
            finish(rdram, ctx, fighter, kShakeGrab, 2u); // blended in from the stance
            return;
        }
        const bool clipEnded = readFloat(rdram, fighter + kRemaining) <= 0.0f;
        if (s.step == 2)
        {
            // letting go: at its end standing; the momentum a broken door earned paid on its first picture
            const float due = s.momentumDue;
            s.momentumDue = 0.0f;
            if (clipEnded)
            {
                s = DoorShake();
                setState(rdram, fighter, kStanding);
            }
            if (due > 0.0f)
            {
                SET_GPR_U64(ctx, 4, fighter);
                ctx->f[12] = due;
                g_runtime->lookupFunction(kMomentumGain)(rdram, ctx, g_runtime);
                return;
            }
            finish(rdram, ctx, fighter, 0u);
            return;
        }
        auto letGo = [&](const char *why) {
            std::cerr << "[cell] player " << player << " lets go of the door (" << why << ")" << std::endl;
            s.step = 2;
            hideBar(rdram, fighter);
            finish(rdram, ctx, fighter, kShakeLetGo, 2u);
        };
        if (Ps2FastRead16(rdram, kMatchFlags) & kDecided)
            return letGo("the match is decided");
        if (Ps2FastRead32(rdram, fighter + kHeld) & s.away)
            return letGo("backed away from the door");
        // the taps, as the cage's bars count them (at most two a window of 6.0 of the game's time); the computer's ours
        const bool computer = (Ps2FastRead8(rdram, fighter + kSideByte) & kComputer) != 0u;
        const bool pressed = computer ? vendetta_cage::cpuTap(rdram, fighter, s.pictures)
                                      : (Ps2FastRead32(rdram, fighter + kPressed) & kTapButtons) != 0u;
        const int32_t needed = doorTapsFor(rdram, fighter);
        if (pressed && s.tapsInWindow < 2 && s.step == 1)
        {
            ++s.tapsInWindow;
            g_doorDamage = std::min(1.0f, g_doorDamage + 1.0f / static_cast<float>(needed));
            vendetta_cage::doorRattle(0.05f, 6.0f);
        }
        s.window += readFloat(rdram, kMatchStep);
        if (s.window >= 6.0f)
            s.window = 0.0f, s.tapsInWindow = 0;
        Ps2FastWrite8(rdram, fighter + kBarBits, static_cast<uint8_t>(Ps2FastRead8(rdram, fighter + kBarBits) | kBar));
        writeFloat(rdram, fighter + kTapsNeeded, static_cast<float>(needed));
        writeFloat(rdram, fighter + kTapsLeft, static_cast<float>(needed) * (1.0f - g_doorDamage));
        if (g_doorDamage >= 1.0f)
        {
            breakDoor(rdram, player);
            s.momentumDue = g_numbers.doorMomentum;
            return letGo("the door is broken");
        }
        if (s.step == 0 && clipEnded)
        {
            s.step = 1;
            finish(rdram, ctx, fighter, kShakeLoop, 0u); // the grab ends where the shaking starts
            return;
        }
        finish(rdram, ctx, fighter, 0u);
    }

    // ---- the game's routines ----
    void answer(R5900Context *ctx, uint64_t value)
    {
        SET_GPR_U64(ctx, 2, value);
        ctx->pc = getRegU32(ctx, 31);
    }

    // FUN_001288c8 is a leaf (nothing it calls can leave it early): the list it made, those across the wall taken out
    void receivers(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        const uint32_t striker = getRegU32(ctx, 4), out = getRegU32(ctx, 6);
        g_receivers(rdram, ctx, runtime);
        if (!on(rdram))
            return;
        uint32_t kept = 0u;
        for (uint32_t i = 0; i < 4u; ++i)
        {
            const uint32_t r = Ps2FastRead32(rdram, out + 4u * i);
            if (r == 0u)
                break;
            if (apartNow(rdram, striker, r))
                keptApart(rdram, striker, r, 0, "left out of a strike's or a grab's reach");
            else
                Ps2FastWrite32(rdram, out + 4u * kept++, r);
        }
        for (uint32_t i = kept; i < 4u; ++i)
        {
            if (Ps2FastRead32(rdram, out + 4u * i) == 0u)
                break;
            Ps2FastWrite32(rdram, out + 4u * i, 0u);
        }
    }

    void reach(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        const uint32_t f = getRegU32(ctx, 4), o = getRegU32(ctx, 5);
        if (apartNow(rdram, f, o))
        {
            keptApart(rdram, f, o, 1, "out of reach (a pin, a ground grapple, a pick-up, a ground strike)");
            answer(ctx, 0u);
            return;
        }
        g_reach(rdram, ctx, runtime);
    }

    void grabPair(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        const uint32_t grabber = getRegU32(ctx, 4), grabbed = getRegU32(ctx, 5);
        if (apartNow(rdram, grabber, grabbed))
        {
            keptApart(rdram, grabber, grabbed, 2, "no grab");
            answer(ctx, 0u);
            return;
        }
        g_grabPair(rdram, ctx, runtime);
    }

    // 0x13B3D8, the body push's loop: $s1 the fighter pushed, $s0 another; the delay slot (andi $v0, $v0, 0x80) ran
    // first: $v0 = the other's +0x5B2 & 0x80 (set: left out), and set for one across the wall
    // pins in a Hell in a Cell match count anywhere (the user, 2026-11-23: "I think pins should count anywhere. but if
    // rope break is on then if they are in the ring and near the rope like default it stops, same as subsmissions"): the
    // ring, the cell's floor, the strip outside, the roof. The pinned's routine asks the place flag's ring bit at the
    // pin's start (no ring: a kick-out time of 0, out at once), the rule word's pinfall bit with the ring bit each
    // picture for the tapping bar, the floor's bit (the counter running down by itself, out of the pin) and the ring bit
    // for the rope break; the walk to a pin both fighters' ring bits; the computer's pin try its own floor bit. Each is
    // answered as in the ring, but the rope break: the game's own, only in the ring with the rule on (a submission's is
    // the same already: its win needs no ring under the rule word's 8, which the cell's has, its rope break the ring)
    bool cellFighter(uint32_t f)
    {
        return g_on && f >= kFighters && (f - kFighters) / kFighterSize < 4u && (f - kFighters) % kFighterSize == 0u;
    }
    bool pinnedOnRoof(uint8_t *rdram, uint32_t f)
    {
        return cellFighter(f) && g_onRoof[(f - kFighters) / kFighterSize];
    }
    void pinStart(uint8_t *rdram, R5900Context *ctx, PS2Runtime *)
    {
        const uint32_t f = getRegU32(ctx, 16);
        answer(ctx, cellFighter(f) ? kInRing : (Ps2FastRead16(rdram, f + kPlace) & kInRing));
    }
    void pinBar(uint8_t *rdram, R5900Context *ctx, PS2Runtime *)
    {
        const uint32_t f = getRegU32(ctx, 16);
        const uint32_t pinfall = Ps2FastRead16(rdram, getRegU32(ctx, 3) + 4u) & 4u;
        if (pinfall && cellFighter(f) && !(Ps2FastRead16(rdram, f + kPlace) & kInRing))
        {
            // off the ring: the bar shown as in it; the game's own test after this answer then skipped
            Ps2FastWrite8(rdram, f + kBarBits, static_cast<uint8_t>(Ps2FastRead8(rdram, f + kBarBits) | kBar));
            answer(ctx, 0u);
            return;
        }
        answer(ctx, pinfall);
    }
    void pinRopes(uint8_t *rdram, R5900Context *ctx, PS2Runtime *)
    {
        // the game's own: a rope break only for one in the ring (on the roof the place has the floor's bit, never the ring's)
        const uint32_t f = getRegU32(ctx, 16);
        answer(ctx, pinnedOnRoof(rdram, f) ? 0u : (Ps2FastRead16(rdram, f + kPlace) & kInRing));
    }
    void pinWalk(uint8_t *rdram, R5900Context *ctx, PS2Runtime *)
    {
        // (the reach test after it keeps the two on one level and one side of the cell's wall: apartNow)
        const uint32_t self = getRegU32(ctx, 16), other = getRegU32(ctx, 17);
        uint32_t mine = getRegU32(ctx, 2), theirs = getRegU32(ctx, 3);
        if (cellFighter(self) && cellFighter(other))
        {
            mine |= kInRing;
            theirs |= kInRing;
        }
        answer(ctx, mine & theirs);
    }
    void cpuPinTry(uint8_t *rdram, R5900Context *ctx, PS2Runtime *)
    {
        const uint32_t f = getRegU32(ctx, 16);
        const bool cell = cellFighter(f), off = (Ps2FastRead16(rdram, f + kPlace) & kOnFloor) != 0u;
        if (cell && off && g_log)
        {
            static uint32_t tries[4] = {};
            const uint32_t player = Ps2FastRead32(rdram, f + kPlayer) & 3u;
            if (tries[player]++ % 30u == 0u)
                std::cerr << "[cell] the computer's pin try off the ring: player " << player << (pinnedOnRoof(rdram, f) ? " (on the roof)" : "")
                          << " (" << tries[player] << " so far), let past the floor's test" << std::endl;
        }
        answer(ctx, cell ? 0u : (Ps2FastRead16(rdram, f + kPlace) & kOnFloor));
    }
    void pinFloor(uint8_t *rdram, R5900Context *ctx, PS2Runtime *)
    {
        const uint32_t f = getRegU32(ctx, 16);
        answer(ctx, cellFighter(f) ? 0u : (Ps2FastRead16(rdram, f + kPlace) & kOnFloor));
    }

    void bodyPush(uint8_t *rdram, R5900Context *ctx, PS2Runtime *)
    {
        const uint32_t self = getRegU32(ctx, 17), other = getRegU32(ctx, 16);
        uint32_t skip = Ps2FastRead16(rdram, other + 0x5B2u) & 0x80u;
        if (!skip && apartNow(rdram, self, other))
        {
            keptApart(rdram, self, other, 4, "no body push");
            skip = 0x80u;
        }
        answer(ctx, skip);
    }

    // cell.json, beside the cell's model
    void readFile()
    {
        g_numbers = Numbers{};
        g_climb = vendetta_mods::Json{};
        const std::filesystem::path path = vendetta_cell::cellFolder() / "cell.json";
        std::error_code ec;
        if (!std::filesystem::is_regular_file(path, ec))
        {
            std::cerr << "[cell] no cell.json in " << vendetta_cell::cellFolder().string() << ": the standard cell's values"
                      << std::endl;
            return;
        }
        std::ifstream in(path, std::ios::binary);
        const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        vendetta_mods::Json root;
        std::string why;
        if (!vendetta_mods::parseJson(text, root, why) || !root.isObject())
        {
            std::cerr << "[cell] " << path.string() << " can't be read" << (why.empty() ? "" : ": " + why)
                      << ": the standard cell's values" << std::endl;
            return;
        }
        struct Named
        {
            const char *name;
            float *value;
            float least, most;
        };
        const Named named[] = {{"the cell's walls from the middle", &g_numbers.walls, 42.0f, 76.0f},
                               {"the cell's height", &g_numbers.height, 20.0f, 200.0f},
                               {"six sides, the side corners from the middle", &g_numbers.sixCorner, 42.0f, 76.0f},
                               {"the door's taps", &g_numbers.doorTaps, 1.0f, 1000.0f},
                               {"breaking the door, momentum", &g_numbers.doorMomentum, 0.0f, 100.0f},
                               {"computer: a climb's chance a second", &g_numbers.cpuClimb, 0.0f, 1.0f},
                               {"computer: more chance a minute of the fight", &g_numbers.cpuClimbMore, 0.0f, 1.0f},
                               {"computer: a climb's chance a second, most", &g_numbers.cpuClimbMost, 0.0f, 1.0f},
                               {"computer: a climb's chance a second, every opponent down and hurt", &g_numbers.cpuClimbHurt,
                                0.0f, 1.0f},
                               {"computer: seconds before following its opponent up", &g_numbers.cpuFollow, 0.0f, 60.0f},
                               {"computer: seconds before going at its opponent shaking the door", &g_numbers.cpuDoor, 0.0f, 60.0f},
                               {"computer: seconds on the roof before climbing down after its opponent", &g_numbers.cpuAfter,
                                0.0f, 60.0f},
                               {"computer: seconds alone on the roof before climbing down", &g_numbers.cpuAlone, 0.0f, 600.0f},
                               {"the roof's panels: slams a stage", &g_numbers.panelSlams, 1.0f, 100.0f},
                               {"the roof's panels: clear air under a body slammed", &g_numbers.panelAir, 0.0f, 100.0f},
                               {"the roof's panels: a fall through, damage", &g_numbers.panelFallDamage, 0.0f, 100.0f},
                               {"the roof's panels: a fall through leaves at least", &g_numbers.panelFallLeaves, 0.0f, 100.0f},
                               {"the roof's panels: a fall through, seconds down", &g_numbers.panelFallDown, 0.0f, 60.0f}};
        if (const vendetta_mods::Json *numbers = root.find("numbers"); numbers && numbers->isObject())
            for (const auto &[key, value] : numbers->members)
            {
                bool used = false;
                for (const Named &f : named)
                    if (key == f.name && value.type == vendetta_mods::Json::Type::Number && std::isfinite(value.number) &&
                        value.number >= f.least && value.number <= f.most)
                    {
                        *f.value = static_cast<float>(value.number);
                        used = true;
                    }
                if (!used)
                    std::cerr << "[cell] cell.json: \"" << key << "\" not used" << std::endl;
            }
        if (const vendetta_mods::Json *climb = root.find("climb"); climb && climb->isObject())
            g_climb = *climb;
        std::cerr << "[cell] " << path.string() << ": walls " << g_numbers.walls << ", height " << g_numbers.height
                  << ", six sides' side corners " << g_numbers.sixCorner << ", the door's taps " << g_numbers.doorTaps
                  << ", breaking the door's momentum " << g_numbers.doorMomentum << std::endl;
    }
}

bool vendetta_cell::cellMatch(uint8_t *rdram)
{
    return (Ps2FastRead16(rdram, vendetta_cell_walls::kRuleWord) & vendetta_cage::kRuleCell) != 0u;
}

std::filesystem::path vendetta_cell::cellFolder() { return PS2Runtime::getIoPaths().elfDirectory / "standard" / "cell"; }

const vendetta_cell::Numbers &vendetta_cell::numbers() { return vendetta_cell_walls::g_numbers; }

namespace
{
    vendetta_cage::CageFile g_clipValues; // the cell's own animations' values (cell.json)
    std::set<std::string> g_borrowedValues; // the cage's animations the cell gives its own values (cell.json)
    vendetta_cell::RoofSounds g_roofSounds;  // cell.json's "roof sounds"

    // a list of the cage's recordings by name (names as cage.json's "custom sounds" keeps them: in capitals)
    void readNames(const vendetta_mods::Json &root, const char *key, std::vector<std::string> &names,
                   std::vector<std::string> &skipped)
    {
        const vendetta_mods::Json *list = root.find(key);
        if (!list)
            return;
        if (!list->isArray())
        {
            skipped.push_back(std::string("\"roof sounds\" \"") + key + "\" (not a list)");
            return;
        }
        for (const vendetta_mods::Json &name : list->items)
        {
            if (!name.isString() || name.text.empty())
            {
                skipped.push_back(std::string("\"roof sounds\" \"") + key + "\": an entry that is not a name");
                continue;
            }
            std::string upper = name.text;
            for (char &c : upper)
                c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
            names.push_back(upper);
        }
    }
}

void vendetta_cell::readClipValues()
{
    g_clipValues = vendetta_cage::CageFile{};
    g_borrowedValues.clear();
    g_roofSounds = RoofSounds{};
    const std::filesystem::path path = cellFolder() / "cell.json";
    std::ifstream in(path, std::ios::binary);
    if (!in)
        return;
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    vendetta_mods::Json root;
    std::string why;
    if (!vendetta_mods::parseJson(text, root, why) || !root.isObject())
        return; // (its numbers' reading says what is wrong with it)
    std::vector<std::string> skipped;
    vendetta_cage::readClipValues(root, g_clipValues, skipped);
    if (const vendetta_mods::Json *borrowed = root.find("borrowed with the cell's values"); borrowed && borrowed->isArray())
        for (const vendetta_mods::Json &key : borrowed->items)
            if (key.isString())
                g_borrowedValues.insert(key.text);
    if (const vendetta_mods::Json *roof = root.find("roof sounds"))
    {
        if (roof->isObject())
        {
            g_roofSounds.given = true;
            readNames(*roof, "on top of a step", g_roofSounds.onStep, skipped);
            readNames(*roof, "on top of a stomp", g_roofSounds.onStomp, skipped);
            readNames(*roof, "in place of a slam", g_roofSounds.slam, skipped);
            readNames(*roof, "when a panel breaks", g_roofSounds.panelBreaks, skipped);
        }
        else
            skipped.push_back("\"roof sounds\" (not an object)");
    }
    // a name the cage's recordings lack: said once here, never played
    const std::map<std::string, uint32_t> &recorded = vendetta_cage::customSoundIds();
    for (const std::vector<std::string> *list :
         {&g_roofSounds.onStep, &g_roofSounds.onStomp, &g_roofSounds.slam, &g_roofSounds.panelBreaks})
        for (const std::string &name : *list)
            if (recorded.find(name) == recorded.end())
                skipped.push_back("\"roof sounds\": \"" + name + "\" (no such recording in cage.json's \"custom sounds\")");
    for (const std::string &s : skipped)
        std::cerr << "[cell] cell.json: " << s << " not used" << std::endl;
    std::cerr << "[cell] cell.json: its animations' sounds for " << g_clipValues.sounds.size() << ", moments for "
              << g_clipValues.ropeBends.size() << ", speeds for " << g_clipValues.speeds.size() << ", "
              << g_clipValues.loops.size() << " looping; the cage's played with the cell's values: "
              << g_borrowedValues.size() << "; the roof's sounds: " << g_roofSounds.onStep.size() << " on a step, "
              << g_roofSounds.onStomp.size() << " on a stomp, " << g_roofSounds.slam.size() << " for a slam" << std::endl;
}

const vendetta_cell::RoofSounds &vendetta_cell::roofSounds() { return g_roofSounds; }

const vendetta_cage::CageFile &vendetta_cell::clipValues() { return g_clipValues; }

bool vendetta_cell::borrowedWithValues(const std::string &key) { return g_borrowedValues.count(key) != 0u; }

std::vector<std::pair<float, float>> vendetta_cell::outline(int ringSides)
{
    const Numbers &n = vendetta_cell_walls::g_numbers;
    const float w = n.walls;
    if (ringSides == 6)
    {
        // a hexagon with its flat sides front and back (as the six-sided ring's), the two corners on the x axis pulled in
        const float half = w * std::tan(3.14159265f / 6.0f);
        return {{n.sixCorner, 0.0f}, {half, w}, {-half, w}, {-n.sixCorner, 0.0f}, {-half, -w}, {half, -w}};
    }
    return {{w, -w}, {w, w}, {-w, w}, {-w, -w}};
}

void vendetta_cell::matchStarting(uint8_t *rdram)
{
    using namespace vendetta_cell_walls;
    g_newMatch = true;
    std::fill(std::begin(g_onRoof), std::end(g_onRoof), false);
    g_doorBroken = false;
    g_doorDamage = 0.0f;
    for (DoorShake &d : g_shakes)
        d = DoorShake();
    vendetta_cage::cellDoorBroken(false);
    // the roof's panels: whole at every match's start; VENDETTA_CELLTEST_PANELS=<a>,<b>,<c>,<d> (tests): each panel at
    // that stage from the start (0 whole, 1 and 2 damaged, 3 broken)
    std::fill(std::begin(g_panelStage), std::end(g_panelStage), 0);
    std::fill(std::begin(g_panelHits), std::end(g_panelHits), 0);
    std::fill(std::begin(g_slamAir), std::end(g_slamAir), SlamAir());
    std::fill(std::begin(g_falls), std::end(g_falls), RoofFall());
    if (const char *v = std::getenv("VENDETTA_CELLTEST_PANELS"))
    {
        int q = 0;
        for (const char *c = v; *c && q < 8; ++c)
            if (*c >= '0' && *c <= '3')
                g_panelStage[q++] = *c - '0';
        std::cerr << "[cell] test: the roof's panels at stages " << v << std::endl;
    }
    if (cellMatch(rdram))
        readFile();
}

int vendetta_cell::panelStage(int panel)
{
    using namespace vendetta_cell_walls;
    return panel >= 0 && panel < 8 ? g_panelStage[panel] : 0;
}

int vendetta_cell::damagePanel(int panel, int &hits)
{
    using namespace vendetta_cell_walls;
    hits = 0;
    if (panel < 0 || panel >= 8 || g_panelStage[panel] >= 3)
        return -1;
    if (++g_panelHits[panel] >= static_cast<int>(g_numbers.panelSlams + 0.5f))
        g_panelHits[panel] = 0, ++g_panelStage[panel];
    hits = g_panelHits[panel];
    return g_panelStage[panel];
}

void vendetta_cell::panelBroke(uint8_t *rdram, int panel, uint32_t slammed)
{
    using namespace vendetta_cell_walls;
    for (int i = 0; i < 4; ++i)
    {
        const uint32_t f = fighterAt(i);
        if (!present(rdram, f))
            continue;
        const uint32_t player = Ps2FastRead32(rdram, f + kPlayer) & 3u;
        if (!g_onRoof[player] || g_falls[player].on)
            continue;
        if (f != slammed && vendetta_cage::cellPanelAt(readFloat(rdram, f + kHips), readFloat(rdram, f + kHips + 8u)) != panel)
            continue;
        g_falls[player].pending = true;
        g_falls[player].slammed = f == slammed;
        std::cerr << "[cell] panels: panel " << panel << " broke under player " << player << (f == slammed ? " (slammed)" : "")
                  << std::endl;
    }
}

bool vendetta_cell::shakingDoor(uint8_t *rdram, uint32_t fighter)
{
    using namespace vendetta_cell_walls;
    return on(rdram) && fighter && g_shakes[Ps2FastRead32(rdram, fighter + kPlayer) & 3u].on &&
           Ps2FastRead32(rdram, fighter + kState) == kShakeState;
}

float vendetta_cell::slamAir(uint8_t *rdram, uint32_t fighter)
{
    using namespace vendetta_cell_walls;
    const uint32_t player = Ps2FastRead32(rdram, fighter + kPlayer) & 3u;
    return g_slamAir[player].state ? g_slamAir[player].most : 0.0f;
}

void vendetta_cell::stateTableForMatch(uint8_t *rdram)
{
    using namespace vendetta_cell_walls;
    if (cellMatch(rdram)) // (any other match: the cage's climb has set the entry, its own or the game's)
        Ps2FastWrite32(rdram, kStateTable + 4u * kShakeState, kHookDoorState);
}

uint32_t vendetta_cell::walls(uint8_t *rdram, uint32_t fighter, uint32_t gameList, uint32_t list)
{
    using namespace vendetta_cell_walls;
    if (g_newMatch)
    {
        g_newMatch = false;
        for (auto &l : g_lists)
            l.clear();
        g_listsUsed = 0u;
        std::fill(std::begin(g_side), std::end(g_side), -1);
        g_wasFighting = false;
        g_on = g_ok && cellMatch(rdram);
        if (g_on)
            build(rdram);
    }
    testPlace(rdram, fighter); // (tests) in any match
    if (!g_on || list == 0u || gameList - kGameFloorLists >= 0x40u)
        return list;
    if (g_onRoof[Ps2FastRead32(rdram, fighter + kPlayer) & 3u] && g_firstRoof)
        return kRoofList; // the roof's edge only (nothing else reaches up there)
    return sideList(rdram, list, sideOf(rdram, fighter));
}

bool vendetta_cell::slanted(uint8_t *rdram, uint32_t wall)
{
    using namespace vendetta_cell_walls;
    return g_on && wall >= g_firstInner && wall < g_end && std::fabs(readFloat(rdram, wall + 0x30u)) > 0.01f &&
           std::fabs(readFloat(rdram, wall + 0x38u)) > 0.01f;
}

// vendetta_wallkeep.cpp, each picture: the fight's start finds each side again; while the fight runs, each fighter and the
// cell's pieces on its side
void vendetta_cell_keepWalls(uint8_t *rdram, std::vector<vendetta_wallkeep::Fighter> &out)
{
    using namespace vendetta_cell_walls;
    if (!g_on || g_newMatch)
        return;
    const bool now = fighting(rdram);
    if (now && !g_wasFighting)
        std::fill(std::begin(g_side), std::end(g_side), -1);
    g_wasFighting = now;
    if (now)
        eachPicture(rdram, out);
}

bool vendetta_cell::apart(uint8_t *rdram, uint32_t a, uint32_t b) { return vendetta_cell_walls::apartNow(rdram, a, b); }

CageNumbers vendetta_cell::climbNumbers()
{
    using namespace vendetta_cell_walls;
    CageNumbers n = vendetta_cage::cageFile().numbers;
    const float wireDepth = n.walls - n.wires; // the cage's wires this far inside its walls: the cell's the same
    n.walls = g_numbers.walls;
    n.wires = g_numbers.walls - wireDepth;
    n.height = g_numbers.height;
    n.stepCost = 0.0f;
    n.steps = 4;          // (cell.json's "climb" says it too: 4 steps of 5.07, the top hold 12.6 under the top as the
    n.stepUp = 5.0667f;   // cage's, for a cell 58.7 high)
    n.ontoCell = 1;
    n.fallBack = 0.2f;
    if (g_climb.isObject())
    {
        std::vector<std::string> skipped;
        vendetta_cage::applyClimbNumbers(g_climb, n, skipped);
        static size_t told = 0; // once a run each
        for (const std::string &s : skipped)
            if (told++ < 20u)
                std::cerr << "[cell] cell.json: climb " << s.substr(8) << " not used" << std::endl;
    }
    return n;
}

bool vendetta_cell::climbSide(uint8_t *rdram, uint32_t fighter, CageSide &side)
{
    using namespace vendetta_cell_walls;
    if (!on(rdram) || !(Ps2FastRead16(rdram, fighter + kPlace) & kOnFloor) || sideOf(rdram, fighter) != 1)
        return false;
    const float x = readFloat(rdram, fighter + kHips), z = readFloat(rdram, fighter + kHips + 8u);
    const uint32_t held = Ps2FastRead32(rdram, fighter + kHeld) & 0xFu;
    float best = 1e9f;
    for (const Piece &pc : g_pieces)
    {
        if (pc.door)
            continue;
        const float tx = pc.nz, tz = -pc.nx;
        const float v = (x - pc.ax) * pc.nx + (z - pc.az) * pc.nz; // out from the wall's line
        const float a0 = pc.ax * tx + pc.az * tz, a1 = pc.bx * tx + pc.bz * tz, u = x * tx + z * tz;
        if (v <= 0.0f || v > 10.0f || u < std::min(a0, a1) - 1.0f || u > std::max(a0, a1) + 1.0f ||
            !(held & stickInto(pc.nx, pc.nz)) || v >= best)
            continue;
        if (float top = 0.0f; vendetta_cell::overDoor(x, z, top))
            continue; // beside the doorway: the frame is climbed onto from further along
        best = v;
        side = CageSide{pc.nx, pc.nz, pc.ax * pc.nx + pc.az * pc.nz, a0, a1};
        // the door's side as one wall: from its first piece's far end to the other's (climbed round the door's frame,
        // vendetta_cage_climb.cpp keeping the feet above it over the door)
        if (g_door >= 0)
        {
            const Piece &d = g_pieces[static_cast<size_t>(g_door)];
            if (pc.nx * d.nx + pc.nz * d.nz > 0.999f && std::fabs((pc.ax - d.ax) * d.nx + (pc.az - d.az) * d.nz) < 0.01f)
                for (const Piece &other : g_pieces)
                    if (other.nx * d.nx + other.nz * d.nz > 0.999f &&
                        std::fabs((other.ax - d.ax) * d.nx + (other.az - d.az) * d.nz) < 0.01f)
                    {
                        const float b0 = other.ax * tx + other.az * tz, b1 = other.bx * tx + other.bz * tz;
                        const bool up = side.alongTo >= side.alongFrom;
                        const float lo = std::min({side.alongFrom, side.alongTo, b0, b1});
                        const float hi = std::max({side.alongFrom, side.alongTo, b0, b1});
                        side.alongFrom = up ? lo : hi;
                        side.alongTo = up ? hi : lo;
                    }
        }
    }
    return best < 1e9f;
}

namespace vendetta_cell_walls
{
    // ---- the computer's way round the cell (stage 5): the game's computer walks straight at its opponent (no path
    // finding), so with the cell between them it would press into the mesh. A way of corners round each side of it
    constexpr float kWayInside = 9.0f;  // the way on the inside floor: this far in from the cell's sides
    constexpr float kWayOutside = 7.5f; // on the strip outside: this far out (the strip's middle on the square)
    constexpr float kWayMost = 72.0f;   // its corners never nearer the barricade (77) than the body's box and a little
    constexpr float kWayClear = 4.0f;   // a straight walk outside kept this far off the cell (its corners: the body's box
                                        // is 4.5, a walker along a side is held at 4.5 from it)
    constexpr float kRingBox = 45.5f;   // the ring's side (41) and the body's box: a straight walk inside kept off it
    constexpr float kDoorIn = 6.0f, kDoorOut = 7.5f; // the door's places in front of it, inside and outside
    constexpr float kReached = 3.0f;    // a corner of the way this near: on to the next

    // the outline moved out by `by` (in: negative): each corner where its two sides, moved along their outward
    // normals, meet
    std::vector<std::pair<float, float>> movedOutline(float by)
    {
        const size_t n = g_outline.size();
        std::vector<std::pair<float, float>> out(n);
        auto side = [&](size_t i, float &nx, float &nz, float &d) {
            const auto &a = g_outline[i], &b = g_outline[(i + 1) % n];
            const float dx = b.first - a.first, dz = b.second - a.second, len = std::sqrt(dx * dx + dz * dz);
            nx = dz / len, nz = -dx / len, d = a.first * nx + a.second * nz + by;
        };
        for (size_t k = 0; k < n; ++k)
        {
            float n1x, n1z, d1, n2x, n2z, d2;
            side((k + n - 1) % n, n1x, n1z, d1);
            side(k, n2x, n2z, d2);
            const float det = n1x * n2z - n1z * n2x;
            out[k] = std::fabs(det) < 1e-5f ? std::make_pair(g_outline[k].first + n2x * by, g_outline[k].second + n2z * by)
                                            : std::make_pair((d1 * n2z - n1z * d2) / det, (n1x * d2 - d1 * n2x) / det);
        }
        return out;
    }

    // the ring as the inside floor's walks see it: its sides at kRingBox (the square's four, the six-sided ring's six
    // with flat sides front and back)
    std::vector<std::pair<float, float>> ringBox()
    {
        const int n = vendetta_ring::activeSides() == 6 ? 6 : 4;
        const float half = 3.14159265f / static_cast<float>(n), r = kRingBox / std::cos(half);
        std::vector<std::pair<float, float>> out;
        for (int k = 0; k < n; ++k)
        {
            const float b = half + 2.0f * half * static_cast<float>(k);
            out.push_back({r * std::sin(b), r * std::cos(b)});
        }
        return out;
    }

    bool lineHits(float ax, float az, float bx, float bz, const std::vector<std::pair<float, float>> &shape)
    {
        for (size_t i = 0, n = shape.size(); i < n; ++i)
            if (crosses(ax, az, bx, bz, shape[i].first, shape[i].second, shape[(i + 1) % n].first, shape[(i + 1) % n].second))
                return true;
        return false;
    }

    float pointToSegment(float px, float pz, float ax, float az, float bx, float bz)
    {
        const float dx = bx - ax, dz = bz - az, len2 = std::max(dx * dx + dz * dz, 1e-9f);
        const float t = std::clamp(((px - ax) * dx + (pz - az) * dz) / len2, 0.0f, 1.0f);
        const float ex = ax + dx * t - px, ez = az + dz * t - pz;
        return std::sqrt(ex * ex + ez * ez);
    }

    // a straight walk from a to b outside the cell passes nearer it than kWayClear (crosses it, or by a side's end)
    bool nearCell(float ax, float az, float bx, float bz)
    {
        const size_t n = g_outline.size();
        for (size_t i = 0; i < n; ++i)
        {
            const auto &c = g_outline[i], &d = g_outline[(i + 1) % n];
            if (crosses(ax, az, bx, bz, c.first, c.second, d.first, d.second) ||
                pointToSegment(c.first, c.second, ax, az, bx, bz) < kWayClear ||
                pointToSegment(ax, az, c.first, c.second, d.first, d.second) < kWayClear - 0.6f ||
                pointToSegment(bx, bz, c.first, c.second, d.first, d.second) < kWayClear - 0.6f)
                return true;
        }
        return false;
    }

    // a place round the outline, by its direction from the middle (the outline is convex round it, so each direction
    // meets one side: no ties by a corner): that side i and how far along it (0 at corner i, 1 at the next), as i + that
    float roundAt(float x, float z)
    {
        const size_t n = g_outline.size();
        for (size_t i = 0; i < n; ++i)
        {
            const auto &a = g_outline[i], &b = g_outline[(i + 1) % n];
            const float ex = b.first - a.first, ez = b.second - a.second;
            const float across = ex * z - ez * x; // (b - a) x p
            if (std::fabs(across) < 1e-6f)
                continue;
            const float t = -(a.first * z - a.second * x) / across; // a + t (b - a) on the line through the middle and p
            const float hx = a.first + ex * t, hz = a.second + ez * t;
            if (t >= 0.0f && t <= 1.0f && hx * x + hz * z > 0.0f)
                return static_cast<float>(i) + std::min(t, 0.999f);
        }
        return 0.0f;
    }

    // the next place on one side of the cell (0 inside, 1 outside) from (x, z) toward (gx, gz) on that side: straight
    // when nothing is in the way, else the next corner of the way in the turn kept (+1 round the outline's order, -1
    // back; 0, or the other way much shorter: the shorter)
    void wayOnSide(int side, float x, float z, float gx, float gz, int &turn, float &wx, float &wz)
    {
        const bool clear = side ? !nearCell(x, z, gx, gz) : !lineHits(x, z, gx, gz, ringBox());
        if (clear)
        {
            wx = gx, wz = gz;
            return;
        }
        auto way = movedOutline(side ? kWayOutside : -kWayInside);
        if (side)
            for (auto &c : way)
                c.first = std::clamp(c.first, -kWayMost, kWayMost), c.second = std::clamp(c.second, -kWayMost, kWayMost);
        const int n = static_cast<int>(way.size());
        const float s = roundAt(x, z), sg = roundAt(gx, gz), nf = static_cast<float>(n);
        const float up = std::fmod(sg - s + nf, nf), down = nf - up;
        if (turn == 0 || (turn > 0 ? down < 0.6f * up : up < 0.6f * down))
            turn = up <= down ? 1 : -1;
        int k = (turn > 0 ? static_cast<int>(std::ceil(s)) : static_cast<int>(std::floor(s))) % n;
        const float dx = way[k].first - x, dz = way[k].second - z;
        if (dx * dx + dz * dz < kReached * kReached)
            k = (k + turn + n) % n;
        // by a corner, the place counted on the side round it: the corner of the way behind first
        else if (side ? nearCell(x, z, way[k].first, way[k].second) : lineHits(x, z, way[k].first, way[k].second, ringBox()))
            k = (k - turn + n) % n;
        wx = way[k].first, wz = way[k].second;
    }
}

bool vendetta_cell::wayBlocked(uint8_t *rdram, uint32_t a, uint32_t b)
{
    using namespace vendetta_cell_walls;
    if (!on(rdram) || a == 0u || b == 0u || a == b)
        return false;
    const int sa = sideOf(rdram, a), sb = sideOf(rdram, b);
    if (sa != sb)
        return apartNow(rdram, a, b); // (the broken doorway between them: straight through it)
    if (sa != 1)
        return false;
    const float ax = readFloat(rdram, a + kHips), az = readFloat(rdram, a + kHips + 8u);
    const float bx = readFloat(rdram, b + kHips), bz = readFloat(rdram, b + kHips + 8u);
    return nearCell(ax, az, bx, bz);
}

int vendetta_cell::fighterSide(uint8_t *rdram, uint32_t fighter)
{
    using namespace vendetta_cell_walls;
    return on(rdram) ? sideOf(rdram, fighter) : -1;
}

vendetta_cell::CpuWay vendetta_cell::cpuWay(uint8_t *rdram, uint32_t fighter, float goalX, float goalZ, int goalSide,
                                            int &turn, int &leg, float &toX, float &toZ)
{
    using namespace vendetta_cell_walls;
    const int mine = on(rdram) ? sideOf(rdram, fighter) : -1;
    const float x = readFloat(rdram, fighter + kHips), z = readFloat(rdram, fighter + kHips + 8u);
    toX = x, toZ = z;
    if (mine < 0 || goalSide < 0 || g_outline.size() < 3)
        return CpuWay::Wait;
    auto setLeg = [&](int l) {
        if (leg != l)
            leg = l, turn = 0;
    };
    if (mine == goalSide)
    {
        setLeg(1 + mine);
        wayOnSide(mine, x, z, goalX, goalZ, turn, toX, toZ);
        return CpuWay::Walk;
    }
    if (g_door < 0)
        return CpuWay::Wait;
    // to the other side: by the door (its place in front of it on this side, then through)
    const Piece &d = g_pieces[static_cast<size_t>(g_door)];
    const float mx = 0.5f * (d.ax + d.bx), mz = 0.5f * (d.az + d.bz);
    const float inX = mx - d.nx * kDoorIn, inZ = mz - d.nz * kDoorIn, outX = mx + d.nx * kDoorOut, outZ = mz + d.nz * kDoorOut;
    const float hereX = mine ? outX : inX, hereZ = mine ? outZ : inZ, thereX = mine ? inX : outX, thereZ = mine ? inZ : outZ;
    const float fx = hereX - x, fz = hereZ - z;
    bool atDoor = fx * fx + fz * fz < 2.5f * 2.5f || (g_doorBroken && inDoorway(x, z));
    if (mine == 0 && !g_doorBroken)
    {
        // in front of the shut door where its shake starts (tryDoorShake's place, a little inside it)
        float u, v;
        doorPlace(x, z, u, v);
        atDoor = atDoor || (u >= 1.5f && u <= g_doorWidth - 1.5f && v >= -9.5f && v <= -0.5f);
    }
    if (!atDoor)
    {
        setLeg(3 + mine);
        wayOnSide(mine, x, z, hereX, hereZ, turn, toX, toZ);
        return CpuWay::Walk;
    }
    setLeg(5);
    if (g_doorBroken)
    {
        toX = thereX, toZ = thereZ; // through the doorway
        return CpuWay::Walk;
    }
    if (mine == 0)
    {
        toX = mx + d.nx * 10.0f, toZ = mz + d.nz * 10.0f; // the door, to be broken
        return CpuWay::BreakDoor;
    }
    return CpuWay::Wait; // the door shut, seen from outside: it is broken only from inside
}

const std::vector<float> &vendetta_cell::roofSilhouettes() { return vendetta_cell_walls::g_roofTriangles; }

bool vendetta_cell::onRoof(uint8_t *rdram, uint32_t fighter)
{
    using namespace vendetta_cell_walls;
    return on(rdram) && g_onRoof[Ps2FastRead32(rdram, fighter + kPlayer) & 3u];
}


void vendetta_cell::setOnRoof(uint8_t *rdram, uint32_t fighter, bool onIt)
{
    using namespace vendetta_cell_walls;
    const uint32_t player = Ps2FastRead32(rdram, fighter + kPlayer) & 3u;
    if (g_onRoof[player] != onIt)
        std::cerr << "[cell] player " << player << (onIt ? " stands on the roof" : " leaves the roof") << std::endl;
    g_onRoof[player] = onIt;
    if (onIt)
        roofPlace(rdram, fighter);
}

float vendetta_cell::roofHeight() { return vendetta_cell_walls::g_numbers.height; }


bool vendetta_cell::roofEdge(uint8_t *rdram, uint32_t fighter, float reach, float &nx, float &nz, float &x, float &z,
                             CageSide &side)
{
    using namespace vendetta_cell_walls;
    if (!on(rdram) || !g_onRoof[Ps2FastRead32(rdram, fighter + kPlayer) & 3u])
        return false;
    // the roof's edge nearest the hips, within reach, the stick out through it
    const float hx = readFloat(rdram, fighter + kHips), hz = readFloat(rdram, fighter + kHips + 8u);
    const uint32_t held = Ps2FastRead32(rdram, fighter + kHeld) & 0xFu;
    float best = reach;
    bool found = false;
    for (size_t i = 0, n = g_outline.size(); i < n; ++i)
    {
        const auto &p = g_outline[i], &q = g_outline[(i + 1) % n];
        const float dx = q.first - p.first, dz = q.second - p.second, len = std::sqrt(dx * dx + dz * dz);
        const float ox = dz / len, oz = -dx / len;
        const float d = -((hx - p.first) * ox + (hz - p.second) * oz); // in from the edge
        const float t = ((hx - p.first) * dx + (hz - p.second) * dz) / (len * len);
        // (stickInto(f) is the way into a face whose front faces f: out through the edge is into one facing in)
        if (d < 0.0f || d > best || t < 0.0f || t > 1.0f || !(held & stickInto(-ox, -oz)))
            continue;
        best = d, found = true;
        nx = ox, nz = oz, x = hx, z = hz;
        // the whole side as a wall to climb (its ends along (tx, tz) = (nz, -nx))
        side = CageSide{ox, oz, p.first * ox + p.second * oz, p.first * oz - p.second * ox, q.first * oz - q.second * ox};
    }
    return found;
}

bool vendetta_cell::climbPlace(float x, float z, float &gx, float &gz, float &nx, float &nz)
{
    using namespace vendetta_cell_walls;
    constexpr float kOut = 5.5f, kFromEnds = 5.0f; // out from the wall (the body's box holds a walker at 4.5), in from its ends
    float best = 1e30f;
    for (const Piece &pc : g_pieces)
    {
        if (pc.door)
            continue;
        const float tx = pc.nz, tz = -pc.nx, dist = pc.ax * pc.nx + pc.az * pc.nz;
        const float a0 = pc.ax * tx + pc.az * tz, a1 = pc.bx * tx + pc.bz * tz;
        const float lo = std::min(a0, a1) + kFromEnds, hi = std::max(a0, a1) - kFromEnds;
        if (lo > hi)
            continue;
        const float u = std::clamp(x * tx + z * tz, lo, hi);
        // tried at the nearest place along, then further along each way until clear of the door
        for (float off : {0.0f, 6.0f, -6.0f, 12.0f, -12.0f, 18.0f, -18.0f})
        {
            const float a = std::clamp(u + off, lo, hi);
            const float px = pc.nx * (dist + kOut) + tx * a, pz = pc.nz * (dist + kOut) + tz * a;
            if (float top = 0.0f; overDoor(px - pc.nx * kOut, pz - pc.nz * kOut, top))
                continue;
            const float d = (px - x) * (px - x) + (pz - z) * (pz - z);
            if (d < best)
                best = d, gx = px, gz = pz, nx = pc.nx, nz = pc.nz;
            break;
        }
    }
    return best < 1e30f;
}

bool vendetta_cell::doorOutside(float &x, float &z)
{
    using namespace vendetta_cell_walls;
    if (g_door < 0)
        return false;
    const Piece &d = g_pieces[static_cast<size_t>(g_door)];
    x = (d.ax + d.bx) * 0.5f + d.nx * kDoorOut;
    z = (d.az + d.bz) * 0.5f + d.nz * kDoorOut;
    return true;
}

bool vendetta_cell::roofEdgePlace(float x, float z, float &gx, float &gz, float &nx, float &nz)
{
    using namespace vendetta_cell_walls;
    constexpr float kIn = 4.0f; // in from the edge (the climb down reaches 8)
    float best = 1e30f;
    for (size_t i = 0, n = g_outline.size(); i < n; ++i)
    {
        const auto &p = g_outline[i], &q = g_outline[(i + 1) % n];
        const float dx = q.first - p.first, dz = q.second - p.second, len = std::sqrt(dx * dx + dz * dz);
        if (len < 1.0f)
            continue;
        const float ox = dz / len, oz = -dx / len;
        const float t = std::clamp(((x - p.first) * dx + (z - p.second) * dz) / (len * len), 0.2f, 0.8f);
        const float ex = p.first + dx * t, ez = p.second + dz * t;
        const float d = (ex - x) * (ex - x) + (ez - z) * (ez - z);
        if (d < best)
            best = d, gx = ex - ox * kIn, gz = ez - oz * kIn, nx = ox, nz = oz;
    }
    return best < 1e30f;
}

bool vendetta_cell::overDoor(float x, float z, float &top)
{
    using namespace vendetta_cell_walls;
    if (g_door < 0)
        return false;
    float u, v;
    doorPlace(x, z, u, v);
    if (u < -kDoorBodyRoom || u > g_doorWidth + kDoorBodyRoom || std::fabs(v) > 10.0f)
        return false;
    top = vendetta_cage::cellDoorTop();
    return top > 0.0f;
}

void installVendettaCell(PS2Runtime &runtime)
{
    using namespace vendetta_cell_walls;
    const char *log = std::getenv("VENDETTA_CELLLOG");
    g_log = log && *log && *log != '0';
    g_trace = log && *log == '2';
    g_ok = vendetta_store::fixed(kOffset, kAreaSize, "the cell's walls") == kArea;
    if (!g_ok)
        std::cerr << "[cell] no room for the cell's walls: a Hell in a Cell match has none" << std::endl;
    g_runtime = &runtime;
    // the patched jal (config/patches.toml) has only this answer: always registered; the door's state routine too
    runtime.registerFunction(kHookBodyPush, bodyPush);
    runtime.registerFunction(kHookPinStart, pinStart);
    runtime.registerFunction(kHookPinBar, pinBar);
    runtime.registerFunction(kHookPinRopes, pinRopes);
    runtime.registerFunction(kHookPinFloor, pinFloor);
    runtime.registerFunction(kHookPinWalk, pinWalk);
    runtime.registerFunction(kHookCpuPinTry, cpuPinTry);
    runtime.registerFunction(kHookDoorState, doorState);
    // each wraps whatever is there now (the cage's grab pairing and state 2's cross checks, installed before this)
    struct Wrap
    {
        uint32_t address;
        PS2Runtime::RecompiledFunction *original;
        PS2Runtime::RecompiledFunction replacement;
        const char *name;
    };
    const Wrap wraps[] = {{kSettle, &g_settleOriginal, settle, "FUN_00132798"},
                          {kSettlePlace, &g_settlePlaceOriginal, settlePlace, "FUN_00132830"},
                          {kTurnbuckleStart, &g_turnbuckleStart, turnbuckleStart, "FUN_0013bf18"},
                          {kRunCheck, &g_runCheck, runCheck, "FUN_0013cfe0"},
                          {0x1B2230u, &g_silhouette, silhouette, "FUN_001b2230"},
                          {kShadowSend, &g_shadowSend, shadowSend, "FUN_001ba298"},
                          {kReceivers, &g_receivers, receivers, "FUN_001288c8"},
                          {kReach, &g_reach, reach, "FUN_00101d28"},
                          {kGrabPair, &g_grabPair, grabPair, "FUN_0011db38"},
                          {kEdgeCross, &g_edgeCross, edgeCross, "FUN_0013c098"},
                          {kGrabCheck, &g_grabCheck, grabCheck, "FUN_0013d158"}};
    for (const Wrap &w : wraps)
    {
        *w.original = runtime.lookupFunction(w.address);
        if (*w.original)
            runtime.replaceFunction(w.address, w.replacement);
        else
            std::cerr << "[cell] " << w.name << " not found: fighters across the cell's wall may meet there" << std::endl;
    }
}
