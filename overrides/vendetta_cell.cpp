// Def Jam Vendetta (USA, SLUS-20639) - Hell in a Cell: the cell round the floor, its walls in the fight.
// Copied into ps2xRuntime/src/runner/ by tools/sync_generated.py; edit this file in the repo's overrides/ folder.
//
// A match is Hell in a Cell when its rule word carries kRuleCell (vendetta_cage.h; Battle's match set-up puts it there
// for Choose Match's HELL IN A CELL, a test match for "match type": "cell"). It is a normal match in every other way:
// fighters leave the ring to the floor as the game lets them (nothing of the cage's keep-inside code tests this bit).
// The cell stands on the floor round the ring: its sides at cell.json's "the cell's walls from the middle" (62), from
// the floor to "the cell's height" (58.7: 20 feet as the cage is 15); on the six-sided ring six sides, its two corners
// on the x axis at "six sides, the side corners from the middle" (71.59: an even hexagon, every side at 62 as the
// square's, so the floor from the ring's side to the cell is the same all round; the strip outside narrows to about 5
// at those two corners, before the game's outside wall at 77). There is floor inside it and a strip outside.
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
// when the fight starts, and again when it comes back down off the cell: off the roof, out of a climb or a fall) and fighters on the two sides never meet: a strike's receivers (FUN_001288c8, for the hit test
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
// VENDETTA_CELLLOG=1 (=2: also a [celltrace] line for every fighter every picture while the fight runs, =3 every 10th): the cell's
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
    constexpr float kDownLine = 1.0f; // back down off the cell: within this of the cell's line the side is kept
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
    constexpr uint32_t kRoofList = kArea + 0x80u; // { the roof's pair, the hole's rim's pair or 0, 0 }
    constexpr uint32_t kRoofEdgeList = kArea + 0x90u; // { the roof's pair, 0 }: the edge without the hole's rim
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
    void breakDoor(uint8_t *rdram, uint32_t player);
    float g_doorDamage = 0.0f; // 0 to 1: the share of the door's taps done (kept through a hit)
    constexpr float kBand = 20.0f;      // a carried body is held off a piece only within this of it (else another side's)
    constexpr float kFunnel = 4.6f;     // a body in the doorway kept this far from each post (the walls' box is 4.5)
    constexpr float kFunnelStep = 0.5f; // at most this much a picture
    constexpr float kDoorPast = 1.0f;   // through the broken doorway: the hips this far past its line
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
    uint32_t g_traceEvery = 1u; // VENDETTA_CELLLOG=3: the trace every 10th picture (a long run at the game's speed)
    Numbers g_numbers;
    vendetta_mods::Json g_climb; // cell.json's "climb": the climb's numbers over the cage's
    bool g_newMatch = true, g_on = false;
    uint32_t g_firstInner = 0u, g_firstOuter = 0u, g_end = 0u;
    int g_holeMask = -1;     // the roof's hole: the broken panels its rim was made for (-1: not made)
    uint16_t g_roofKind = 0; // the game's outside wall's kind, as the roof's edge records have it
    std::vector<std::pair<float, float>> g_outline;
    std::unordered_map<uint32_t, uint32_t> g_lists[2]; // [inside 0 / outside 1]: a floor list -> the same with the faces in front
    uint32_t g_listsUsed = 0u;
    int g_side[4] = {-1, -1, -1, -1}; // each player's side: 0 inside, 1 outside, -1 not yet known
    bool g_wasUp[4] = {};             // each player on the roof or in the cell's state 102 last picture

    float readFloat(uint8_t *rdram, uint32_t a) { return std::bit_cast<float>(Ps2FastRead32(rdram, a)); }
    void writeFloat(uint8_t *rdram, uint32_t a, float v) { Ps2FastWrite32(rdram, a, std::bit_cast<uint32_t>(v)); }
    // a body's way as it lies: the world heading (degrees, 0 = +z) from between its feet (body points 16, 19) to its
    // head (5), and its hips (point 1) from its anchor along its facing and across (to the facing's right)
    float bodyHeading(uint8_t *rdram, uint32_t f)
    {
        auto at = [&](uint32_t k, uint32_t c) { return readFloat(rdram, f + 0x150u + 12u * k + c); };
        const float dx = at(5u, 0u) - 0.5f * (at(16u, 0u) + at(19u, 0u)), dz = at(5u, 8u) - 0.5f * (at(16u, 8u) + at(19u, 8u));
        return std::atan2(dx, dz) * 180.0f / 3.14159265f;
    }
    void hipsFromAnchor(uint8_t *rdram, uint32_t f, float &along, float &across)
    {
        const float a = readFloat(rdram, f + 0xDCu) * 3.14159265f / 180.0f, ux = std::sin(a), uz = std::cos(a);
        const float px = readFloat(rdram, f + 0x15Cu) - readFloat(rdram, f + 0xCCu);
        const float pz = readFloat(rdram, f + 0x164u) - readFloat(rdram, f + 0xD4u);
        along = px * ux + pz * uz, across = px * uz - pz * ux;
    }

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
        g_roofKind = kind;
        g_holeMask = -1; // the hole's rim made again after the roof's edge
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
        Ps2FastWrite32(rdram, kRoofEdgeList, kPairs + 16u);
        Ps2FastWrite32(rdram, kRoofEdgeList + 4u, 0u);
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
    // puts the fighter somewhere) and changes only through the broken door's doorway or back down off the cell (eachPicture). Before it, where the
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
    // The roof's hole (step 4): the broken panels' boxes, the rim's stretches (the boxes' sides less what two broken
    // panels share; (nx, nz) out of the hole), made again whenever the broken panels change (g_holeMask: which, -1 not
    // made). The rim is a game wall each stretch (after the roof's edge records, g_end on), facing out of the hole, a
    // plain stop (the roof's edge's permissions 0x80), in the roof's list after the edge's pair.
    struct HoleEdge
    {
        float ax, az, bx, bz, nx, nz;
        bool goesOnA = false, goesOnB = false; // the rim goes on past that end (the next panel along open too)
    };
    std::vector<std::array<float, 4>> g_holeBoxes;
    std::vector<HoleEdge> g_holeEdges;
    constexpr uint32_t kHolePair = kPairs + 24u;
    constexpr int kHoleNumber = kFirstNumber + 60;
    constexpr float kHoleIn = 0.5f; // hips this far in over the hole: over it (a walker is held 4.5 out)
    int g_panelHits[8] = {};  // and the slams against it toward its next stage

    // The roof's panels: while a fighter on the roof receives a move (state 38 a grapple's, 42 a running grab's, 18 a
    // running attack's), the most clear air under its body: its lowest body point (+0x150 + 12k, 20 points) over its
    // floor (+0xD0), counted while its pelvis (point 0) is at standing height or above (the move's first picture, at
    // most 8.6: a fall backward lifts the feet a moment too, with the pelvis dropping). Started afresh with each move.
    // Its move lets it go at its last slam (the clip's last impact on the floor, vendetta_cage_sounds.cpp's laterImpact):
    // only then can the move's pose take it over the roof's edge or into the hole (held until then, a move that swings
    // it out over the drop and back keeps it on the roof; the user, 2026-12-13, a Blazin' move at the edge).
    struct SlamAir
    {
        uint32_t state = 0;
        float stand = 0.0f, most = 0.0f;
        bool released = false;
    };
    SlamAir g_slamAir[4];

    // The roof's panels: a fall through a broken one (marked when the panel breaks, started at the next picture's end:
    // off the roof, into state 102, our fall below; landed, lying in the ring)
    struct RoofFall
    {
        bool pending = false, on = false, slammed = false, landed = false;
        bool offEdge = false;      // off the roof's edge (to the floor outside), else through a hole (into the ring)
        bool pushed = false;       // pushed out over the drop (a fall from the balance): (nx, nz) the way
        bool backward = false;     // pushed off with its back to the drop: falls backward (else face first)
        float nx = 0.0f, nz = 0.0f;
        float turn = 0.0f, turned = 0.0f; // off the edge: the turn in the air to land where it fits (degrees), and so far
        float poseFacing = 0.0f;   // thrown off the edge by a move: the falling pose's facing, before the turn
        bool lying = false; // landed and lying: its down count (+0x3F4, set by state 22's first step) raised once
        float speed = 0.0f;
        int pictures = 0;
        // falling in a falling pose and landing in its landing: the cage's (0x3241, 0x3242, ends face up) or the cell's
        // face first (0x3274, 0x3275, ends face down); the landing starts when the anchor is this high over the ground
        // (the landing's first root over the falling pose's, on this body, as the climb's fall), the anchor then put on
        // the ground, so the body goes on from where it was
        float lift = 0.0f;
        bool liftKnown = false;
        bool falling = false;  // in the falling pose (knocked off: its clip, the hit, over; slammed: through the hole)
        bool faceDown = false; // the face-first pair, then lying face down (52); else the cage's, then face up (51)
    };
    RoofFall g_falls[4];
    // The climb down through a hole (the user, 2026-12-09: "the persion will "exit" the cell via teh hole, they should
    // kinda climb down, dangle for a second or something, then drop into the ring"): the cell's 3279 (the crouch at the
    // rim, the turn round crouched to the back to the hole, over the rim back first into the hang: one clip, the user:
    // "make them all one animation"), the cell's dangle (3276: the cage's 3264 with the right leg hanging straight, not
    // against a cage), the drop (3265, one pose, by gravity), the landing (3266: the cage's faces the other way from its
    // drop, so played turned half round), standing in the ring
    struct HoleClimb
    {
        bool on = false;
        int step = 0, pictures = 0;
        float ex = 0.0f, ez = 0.0f, nx = 0.0f, nz = 1.0f; // the rim's point, the way down into the hole
        float fromX = 0.0f, fromZ = 0.0f;                 // where it stood
        float cx = 0.0f, cz = 0.0f;                       // the crouch's anchor
        float face0 = 0.0f, turn = 0.0f;                  // the facing it stood with, the turn to face the hole
        float speed = 0.0f;
    };
    HoleClimb g_holeClimbs[4];
    // 3279: the crouch, the turn round crouched and over the rim into the hang as one clip (the user, 2026-12-09: "make
    // them all one animation"), one anchor: its hands at its end cell.json's "the hands ahead of the anchor" ahead
    constexpr uint32_t kHoleDown = 0x3279u, kHoleDangle = 0x3276u, kHoleDrop = 0x3265u, kHoleLand = 0x3266u;
    constexpr float kHoleCrouchTo = 24.0f; // 3279's frame the crouch ends on and the turn starts (make_hole_down.py)
    int g_lieMeasure[4] = {}; // (VENDETTA_CELLLOG) pictures until a fallen body's lying pose is measured
    // The balance at an edge (the user, 2026-11-26: an Irish whip onto an edge, the roof's or a hole's, or a strike's
    // stagger near one: a balancing clip; any strike knocks the balancing one off; not hit, back from the edge after a
    // while; the computer goes to hit it off). The edge: a point on it (ex, ez), the way down over it (nx, nz), a hole's
    // rim or the roof's edge.
    struct Balance
    {
        bool on = false, hole = false;
        bool backward = false; // its back to the edge: the clips the other way round, facing away from the drop
        int step = 0, pictures = 0;
        float ex = 0.0f, ez = 0.0f, nx = 0.0f, nz = 1.0f;
        float turned = 0.0f;   // its facing now (degrees), turned quickly to the balance's
    };
    Balance g_balance[4];
    // a run pushed at an edge too near for the game to start it (it refuses a run with the edge about 4.5 ahead, where a
    // walker is held): the balance starts at the next picture instead
    struct RunAtEdge
    {
        bool on = false, hole = false;
        float ex = 0.0f, ez = 0.0f, nx = 0.0f, nz = 1.0f;
    };
    RunAtEdge g_runAtEdge[4];
    bool edgeNear(float x, float z, float within, float &ex, float &ez, float &nx, float &nz, float &dist, bool &hole);
    // the cell's own clips: the teeter, the balance and back from the edge in one; the other way round (its back to it)
    constexpr uint32_t kBalanceClip = 0x326Cu, kBalanceClipBack = 0x326Fu;
    constexpr uint32_t kFallFaceFirst = 0x3272u, kFallBackward = 0x3273u; // knocked off: into the lying poses 52 / 51
    // The wall a whipped fighter hits (cell.json's "wall sounds"): the wall a fighter touches, +0x7A0 (kept by the push
    // FUN_0012ACC8 and the probe FUN_0012B600), remembered while it runs (8), is whipped (65) or crashes (66), and
    // forgotten in any other state. The crash's state (FUN_00114E68 -> 66) clears +0x7A0 as it starts, so a runner's
    // wall is kept from its run; the edge whip's receiver (65) is held to the wall it touches now, so one whipped off a
    // wall into the open isn't taken for a hit on the wall behind it.
    constexpr uint32_t kTouched = 0x7A0u;
    constexpr uint32_t kRunningState = 8u, kWhippedState = 65u, kCrashingState = 66u;
    // The crash's own sound (the heavy fall) comes as its second clip starts, about 0.4 s after the hit: the picture a
    // runner goes into the crash (66) against one of the cell's faces, not on the roof, the wall's sounds start then.
    uint32_t g_lastWall[4] = {};
    uint32_t g_wallState[4] = {}; // each fighter's state the picture before
    void trackWall(uint8_t *rdram, uint32_t f, uint32_t player)
    {
        const uint32_t state = Ps2FastRead32(rdram, f + kState), wall = Ps2FastRead32(rdram, f + kTouched);
        const bool crashStarts = state == kCrashingState && g_wallState[player] != kCrashingState;
        g_wallState[player] = state;
        if (state == kWhippedState)
            g_lastWall[player] = wall;
        else if (state == kRunningState || state == kCrashingState)
        {
            if (wall)
                g_lastWall[player] = wall;
        }
        else
            g_lastWall[player] = 0u;
        if (crashStarts && !g_onRoof[player] && vendetta_cell::hitCellWall(rdram, f))
            vendetta_cage::cellWallCrash(rdram, player);
    }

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
            s = SlamAir{state, std::min(pelvis, 8.6f), 0.0f, false};
        if (pelvis < s.stand)
            return;
        float lowest = 1e9f;
        for (uint32_t k = 0; k < 20u; ++k)
            lowest = std::min(lowest, readFloat(rdram, f + 0x150u + 12u * k + 4u) - floor);
        s.most = std::max(s.most, lowest);
    }
    // receiving a move on the roof that has lifted it (cell.json's "the roof's panels: clear air under a body slammed"):
    // the roof's edge no longer holds it, so the move can carry it over (into the hole, or off the roof's edge)
    bool liftedReceiver(uint8_t *rdram, uint32_t f, uint32_t player)
    {
        const uint32_t state = Ps2FastRead32(rdram, f + kState);
        return g_onRoof[player & 3u] && (state == 38u || state == 42u || state == 18u) &&
               g_slamAir[player & 3u].state == state && g_slamAir[player & 3u].most >= g_numbers.panelAir;
    }
    // past the roof's edge: how far past the side it is furthest past (the cell's outline is convex), and that side's
    // way down (out from the cell)
    float pastRoofEdge(float x, float z, float &nx, float &nz)
    {
        float best = -1e9f;
        for (size_t i = 0, n = g_outline.size(); i < n; ++i)
        {
            const auto &p = g_outline[i], &q = g_outline[(i + 1) % n];
            const float sx = q.first - p.first, sz = q.second - p.second, len = std::sqrt(sx * sx + sz * sz);
            if (len < 1e-6f)
                continue;
            const float ox = sz / len, oz = -sx / len, by = (x - p.first) * ox + (z - p.second) * oz;
            if (by > best)
                best = by, nx = ox, nz = oz;
        }
        return best;
    }
    std::vector<float> g_roofTriangles; // this picture's: x, y of three corners each, in the shadow picture's pixels
    bool g_overRoofSaid[4] = {};        // (VENDETTA_CELLLOG) a climber's shadow last said to be on the roof

    // a climber going over the roof's edge (onto the roof, crouched there, back off it): its shadow on the roof while its
    // hips are over the roof (above it and inside the cell's line), on the floor below otherwise, so the shadow crosses
    // the edge with the body (it went to the roof only when the fighter stood up there, and back to the floor when the
    // climb down was asked for, still crouched on the roof)
    bool climberOverRoof(uint8_t *rdram, uint32_t f, uint32_t player)
    {
        const bool over = vendetta_cage::climbing(rdram, f) && readFloat(rdram, f + 0x150u + 4u) > g_numbers.height &&
                          outsideBy(readFloat(rdram, f + 0x150u), readFloat(rdram, f + 0x150u + 8u)) < 0.0f;
        if (g_log && over != g_overRoofSaid[player])
            std::cerr << "[cell] player " << player << " climbing: its shadow on the " << (over ? "roof" : "floor")
                      << " (the hips " << readFloat(rdram, f + 0x150u + 4u) << " high, "
                      << outsideBy(readFloat(rdram, f + 0x150u), readFloat(rdram, f + 0x150u + 8u))
                      << " from the cell's line)" << std::endl;
        g_overRoofSaid[player] = over;
        return over;
    }

    void silhouette(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        const uint32_t slot = getRegU32(ctx, 4);
        if (slot <= g_lastSilhouette)
            g_roofTriangles.clear(); // a new picture's silhouettes
        g_lastSilhouette = slot;
        g_captureNext = false;
        if (slot < 4u && g_on)
        {
            const uint32_t f = kFighters + kFighterSize * slot, player = Ps2FastRead32(rdram, f + kPlayer) & 3u;
            g_captureNext = g_onRoof[player] || climberOverRoof(rdram, f, player);
        }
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
    // the way from (x, z) along (dx, dz) (of length 1) to the roof's edge, 1e9 if it never meets one
    // along a line from (x, z), how far to the hole's rim (the rim's wall holds a body's box 4.5 out: that far before
    // it); 1e9: it never meets it
    float toHole(float x, float z, float dx, float dz)
    {
        float best = 1e9f;
        for (const std::array<float, 4> &b : g_holeBoxes)
        {
            // the box grown by the wall's hold, met by the ray (slabs)
            const float lo[2] = {b[0] - 4.5f, b[2] - 4.5f}, hi[2] = {b[1] + 4.5f, b[3] + 4.5f}, o[2] = {x, z}, d[2] = {dx, dz};
            float t0 = 0.0f, t1 = 1e9f;
            bool miss = false;
            for (int k = 0; k < 2 && !miss; ++k)
            {
                if (std::fabs(d[k]) < 1e-6f)
                {
                    miss = o[k] < lo[k] || o[k] > hi[k];
                    continue;
                }
                float a = (lo[k] - o[k]) / d[k], c = (hi[k] - o[k]) / d[k];
                if (a > c)
                    std::swap(a, c);
                t0 = std::max(t0, a), t1 = std::min(t1, c);
                miss = t0 > t1;
            }
            if (!miss)
                best = std::min(best, t0);
        }
        return best;
    }
    float toRoofEdge(float x, float z, float dx, float dz)
    {
        float best = 1e9f;
        for (size_t i = 0, n = g_outline.size(); i < n; ++i)
        {
            const auto &p = g_outline[i], &q = g_outline[(i + 1) % n];
            const float ex = q.first - p.first, ez = q.second - p.second, len = std::sqrt(ex * ex + ez * ez);
            const float ox = ez / len, oz = -ex / len; // out through this edge
            const float out = dx * ox + dz * oz;
            if (out <= 1e-4f)
                continue;
            best = std::min(best, std::max(0.0f, -((x - p.first) * ox + (z - p.second) * oz)) / out);
        }
        return best;
    }
    // FUN_0013cfe0, state 2's check 7, the run start (circle held, +0x668 & 0x2000; 0 = no run, the later checks go on).
    // Up there a run goes on until the roof's edge stops it (no ropes to send it back across): with every run allowed
    // the computer's fights lived along the edges (70 % of its time 40 or more out). A computer on the roof runs only at
    // an opponent on the roof ahead of it (within 45 degrees of the run's line), that opponent at least cell.json's
    // "computer: runs on the roof: the opponent in from the edge" in, with at least "...: open roof past the opponent"
    // along the run's line beyond it; otherwise 0 and its stick walks it in. The run's line is the one the check itself
    // takes (+0x598): the held direction's heading from the table at 0x235C60 (FUN_00132cc8: the stick's eight ways, 1
    // to 8), else the fighter's heading +0x55C (degrees, x = sin, z = cos as FUN_0012f2a0 makes the step). A run that
    // misses is stopped short of the edge by runStop.
    PS2Runtime::RecompiledFunction g_runCheck = nullptr;
    constexpr uint32_t kRunCheck = 0x13CFE0u;
    constexpr uint32_t kRunHeadings = 0x235C60u, kHeading = 0x55Cu, kRunStep = 0x588u, kRunKind = 0x5B6u;
    constexpr uint16_t kWhipped = 0x10u;
    int stickWay(uint32_t held) // FUN_00132cc8
    {
        switch (held & 0xFu)
        {
        case 1: return 1;
        case 3: return 2;
        case 2: return 3;
        case 6: return 4;
        case 4: return 5;
        case 12: return 6;
        case 8: return 7;
        case 9: return 8;
        default: return 0;
        }
    }
    bool roofRunRoom(uint8_t *rdram, uint32_t f, bool say)
    {
        const int way = stickWay(Ps2FastRead32(rdram, f + kHeld));
        const float deg = way ? readFloat(rdram, kRunHeadings + 4u * static_cast<uint32_t>(way - 1)) : readFloat(rdram, f + kHeading);
        const float a = deg * 3.14159265f / 180.0f;
        const float dx = std::sin(a), dz = std::cos(a);
        const float x = readFloat(rdram, f + kHips), z = readFloat(rdram, f + kHips + 8u);
        const float ahead = std::min(toRoofEdge(x, z, dx, dz), toHole(x, z, dx, dz));
        const uint32_t player = Ps2FastRead32(rdram, f + kPlayer) & 3u;
        // the opponent the run is at: the nearest other fighter on the roof within 45 degrees of the line
        float along = 1e9f, oin = 0.0f;
        int who = -1;
        for (int i = 0; i < 4; ++i)
        {
            const uint32_t o = kFighters + kFighterSize * static_cast<uint32_t>(i);
            if (o == f || Ps2FastRead32(rdram, o + kPlayer) == 0xFFFFFFFFu)
                continue;
            const uint32_t op = Ps2FastRead32(rdram, o + kPlayer) & 3u;
            if (!g_onRoof[op])
                continue;
            const float px = readFloat(rdram, o + kHips), pz = readFloat(rdram, o + kHips + 8u);
            const float ox = px - x, oz = pz - z;
            const float d = ox * dx + oz * dz, dist = std::sqrt(ox * ox + oz * oz);
            if (d <= 0.0f || d < dist * 0.7071f || d >= along)
                continue;
            along = d, who = static_cast<int>(op);
            oin = -outsideBy(px, pz);
        }
        const bool room = who >= 0 && oin >= g_numbers.cpuRunIn && ahead - along >= g_numbers.cpuRunPast;
        if (say && g_log)
        {
            static int told = 0;
            if (told++ < 300)
            {
                std::cerr << "[cell] cpu: player " << player << " on the roof would run (stick way " << way << ", heading "
                          << deg << ", " << ahead << " to the edge): ";
                if (who < 0)
                    std::cerr << "nobody ahead";
                else
                    std::cerr << "player " << who << " " << along << " ahead, " << oin << " in from the edge, "
                              << ahead - along << " past";
                std::cerr << (room ? ": runs" : ": walks") << std::endl;
            }
        }
        return room;
    }
    void runCheck(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        const uint32_t f = getRegU32(ctx, 4);
        if (onRoofAt(f) && (Ps2FastRead8(rdram, f + kSideByte) & kComputer) != 0u &&
            (Ps2FastRead32(rdram, f + kHeld) & 0x2000u) != 0u && !roofRunRoom(rdram, f, true))
        {
            SET_GPR_U64(ctx, 2, 0u);
            ctx->pc = getRegU32(ctx, 31);
            return;
        }
        if (onRoofAt(f) && (Ps2FastRead32(rdram, f + kHeld) & 0x2000u) != 0u)
        {
            // a run on the roof at an edge within cell.json's "the balance: a run starts it this near an edge" (the run's
            // line within about 50 degrees of straight at it): no run, the balance (a run there would start it at once,
            // and right at the edge the game refuses the run, turning it away from the edge)
            const int way = stickWay(Ps2FastRead32(rdram, f + kHeld));
            const float deg = way ? readFloat(rdram, kRunHeadings + 4u * static_cast<uint32_t>(way - 1)) : readFloat(rdram, f + kHeading);
            const float a = deg * 3.14159265f / 180.0f;
            const float x = readFloat(rdram, f + kHips), z = readFloat(rdram, f + kHips + 8u);
            RunAtEdge e;
            float dist = 0.0f;
            if (edgeNear(x, z, g_numbers.balanceRunNear, e.ex, e.ez, e.nx, e.nz, dist, e.hole) &&
                std::sin(a) * e.nx + std::cos(a) * e.nz > 0.6f)
            {
                e.on = true;
                g_runAtEdge[Ps2FastRead32(rdram, f + kPlayer) & 3u] = e;
                SET_GPR_U64(ctx, 2, 0u);
                ctx->pc = getRegU32(ctx, 31);
                return;
            }
        }
        g_runCheck(rdram, ctx, runtime);
    }
    // each picture: a computer's own run on the roof (state 8's loop, step 2; not one whipped, +0x5B6 & 0x10) whose line
    // meets the roof's edge within cell.json's "computer: runs on the roof: a missed run stops from the edge" is stopped
    // there (step 3, the run's own stop clip, as a new circle press stops it), so a run that missed doesn't carry the
    // fight to the edge
    void runStop(uint8_t *rdram, uint32_t f)
    {
        const uint32_t player = Ps2FastRead32(rdram, f + kPlayer) & 3u;
        if (!g_onRoof[player] || (Ps2FastRead8(rdram, f + kSideByte) & kComputer) == 0u ||
            Ps2FastRead32(rdram, f + kState) != 8u || Ps2FastRead32(rdram, f + 0x44u) != 2u ||
            (Ps2FastRead16(rdram, f + kRunKind) & kWhipped) != 0u)
            return;
        const float sx = readFloat(rdram, f + kRunStep), sz = readFloat(rdram, f + kRunStep + 8u);
        const float len = std::sqrt(sx * sx + sz * sz);
        if (len < 1e-4f)
            return;
        const float hx = readFloat(rdram, f + kHips), hz = readFloat(rdram, f + kHips + 8u);
        const float edge = std::min(toRoofEdge(hx, hz, sx / len, sz / len), toHole(hx, hz, sx / len, sz / len));
        if (edge > g_numbers.cpuRunStop)
            return;
        Ps2FastWrite32(rdram, f + 0x44u, 3u);
        if (g_log)
            std::cerr << "[cell] cpu: player " << player << "'s run on the roof stopped " << edge << " from the edge"
                      << std::endl;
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
        if (!g_onRoof[player] || g_holeClimbs[player].on) // (climbing down through a hole: placed by its own state)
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
        // only two of the four fighters (the hooks' arguments are now and then something else of the game's)
        auto fighter = [](uint32_t f) {
            return f >= kFighters && (f - kFighters) / kFighterSize < 4u && (f - kFighters) % kFighterSize == 0u;
        };
        if (on(rdram) && a != 0u && b != 0u && (!fighter(a) || !fighter(b)))
        {
            static int told = 0;
            if (told++ < 5)
                std::cerr << "[cell] apart: not a fighter: 0x" << std::hex << a << " 0x" << b << std::dec
                          << " (the game's state " << (fighter(a) ? Ps2FastRead32(rdram, a + kState) : 0u) << ")" << std::endl;
        }
        if (!on(rdram) || !fighter(a) || !fighter(b) || a == b)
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
    // the hole's rim made for the broken panels now (nothing when they haven't changed)
    void buildHole(uint8_t *rdram)
    {
        int mask = 0;
        std::vector<std::array<float, 4>> boxes;
        for (int q = 0; q < 8; ++q)
        {
            float b[4];
            if (g_panelStage[q] >= 3 && vendetta_cage::cellPanelBox(q, b[0], b[1], b[2], b[3]))
                mask |= 1 << q, boxes.push_back({b[0], b[1], b[2], b[3]});
        }
        if (mask == g_holeMask || !g_firstRoof)
            return;
        g_holeMask = mask;
        g_holeBoxes = boxes;
        g_holeEdges.clear();
        constexpr float kSame = 0.05f;
        for (size_t i = 0; i < boxes.size(); ++i)
        {
            const std::array<float, 4> &b = boxes[i];
            // its sides: 0 at z from (out -z), 1 at z to (out +z), 2 at x from (out -x), 3 at x to (out +x)
            for (int s = 0; s < 4; ++s)
            {
                const bool alongX = s < 2;
                const float at = b[alongX ? 2 + s : s - 2], out = s % 2 == 0 ? -1.0f : 1.0f;
                std::vector<std::pair<float, float>> keep{{alongX ? b[0] : b[2], alongX ? b[1] : b[3]}};
                for (size_t j = 0; j < boxes.size(); ++j)
                {
                    const std::array<float, 4> &o = boxes[j];
                    const float oat = o[s == 0 ? 3 : s == 1 ? 2 : s == 2 ? 1 : 0];
                    if (j == i || std::fabs(oat - at) > kSame)
                        continue;
                    // the other's facing side on the same line: the stretch they share is open
                    const float lo = alongX ? o[0] : o[2], hi = alongX ? o[1] : o[3];
                    std::vector<std::pair<float, float>> left;
                    for (const auto &k : keep)
                    {
                        if (lo > k.first)
                            left.push_back({k.first, std::min(k.second, lo)});
                        if (hi < k.second)
                            left.push_back({std::max(k.first, hi), k.second});
                    }
                    keep = left;
                }
                for (const auto &k : keep)
                    if (k.second - k.first > 0.1f)
                        g_holeEdges.push_back(alongX ? HoleEdge{k.first, at, k.second, at, 0.0f, out}
                                                     : HoleEdge{at, k.first, at, k.second, out, 0.0f});
            }
        }
        // an end where another stretch of the rim carries on along the same line (two open panels side by side): no
        // corner there for the balance to keep away from
        for (HoleEdge &e : g_holeEdges)
            for (const HoleEdge &o : g_holeEdges)
            {
                if (&o == &e || o.nx != e.nx || o.nz != e.nz)
                    continue;
                auto at = [&](float px, float pz) {
                    return (std::fabs(px - o.ax) < kSame && std::fabs(pz - o.az) < kSame) ||
                           (std::fabs(px - o.bx) < kSame && std::fabs(pz - o.bz) < kSame);
                };
                e.goesOnA = e.goesOnA || at(e.ax, e.az);
                e.goesOnB = e.goesOnB || at(e.bx, e.bz);
            }
        const uint32_t room = (kArea + kAreaSize - g_end) / kRecordBytes;
        if (g_holeEdges.size() > room)
            g_holeEdges.resize(room);
        const uint32_t count = static_cast<uint32_t>(g_holeEdges.size());
        for (uint32_t k = 0; k < count; ++k)
        {
            const HoleEdge &e = g_holeEdges[k];
            const uint32_t r = g_end + k * kRecordBytes;
            putFace(rdram, r, e.ax, e.az, e.bx, e.bz, e.nx, e.nz, static_cast<uint16_t>(kHoleNumber + static_cast<int>(k)),
                    static_cast<uint16_t>(g_roofKind | stickInto(e.nx, e.nz)), kRoofPermissions, g_numbers.height,
                    g_numbers.height + kRoofEdgeHigh);
            Ps2FastWrite32(rdram, r + 0x48u, k + 1 < count ? r + kRecordBytes : 0u);
        }
        Ps2FastWrite32(rdram, kHolePair, count ? g_end : 0u);
        Ps2FastWrite32(rdram, kHolePair + 4u, count ? g_end + (count - 1u) * kRecordBytes : 0u);
        Ps2FastWrite32(rdram, kRoofList + 4u, count ? kHolePair : 0u);
        Ps2FastWrite32(rdram, kRoofList + 8u, 0u);
        std::cerr << "[cell] the roof's hole: " << boxes.size() << " panel" << (boxes.size() == 1 ? "" : "s") << " open, its rim "
                  << count << " stretch" << (count == 1 ? "" : "es") << " of wall" << std::endl;
        if (g_log)
            for (const HoleEdge &e : g_holeEdges)
                std::cerr << "[cell]   the hole's rim from (" << e.ax << ", " << e.az << ") to (" << e.bx << ", " << e.bz
                          << ") facing (" << e.nx << ", " << e.nz << ")" << (e.goesOnA ? ", goes on past its start" : "")
                          << (e.goesOnB ? ", goes on past its end" : "") << std::endl;
    }
    bool inHoleBox(float x, float z, float margin)
    {
        for (const std::array<float, 4> &b : g_holeBoxes)
            if (x > b[0] - margin && x < b[1] + margin && z > b[2] - margin && z < b[3] + margin)
                return true;
        return false;
    }
    // over the hole, `margin` out from it (a negative margin: that far in from its rim, the open panels as one, so
    // the seam between two open panels is open)
    bool inHole(float x, float z, float margin)
    {
        if (margin >= 0.0f)
            return inHoleBox(x, z, margin);
        const float in = -margin;
        return inHoleBox(x, z, 0.0f) && inHoleBox(x - in, z, 0.0f) && inHoleBox(x + in, z, 0.0f) &&
               inHoleBox(x, z - in, 0.0f) && inHoleBox(x, z + in, 0.0f);
    }
    // the states of a move's two (the one doing it, the one receiving it): a running attack, a grapple, a running grab
    bool inMove(uint32_t state)
    {
        return state == 17u || state == 18u || state == 37u || state == 38u || state == 41u || state == 42u;
    }
    // lying, or down (a fall through in the pose it lies in)
    bool down(uint32_t state) { return state == 21u || state == 22u || state == 23u || state == 28u || state == 29u; }
    void markFall(uint8_t *rdram, uint32_t f, bool slammed, const char *why);

    void setState(uint8_t *rdram, uint32_t f, uint32_t state); // (below, with the door)
    // the edge nearest (x, z) on the roof within `within`: the roof's own edge (the way down outward) or a hole's rim
    // (the way down into the hole); a point on it, the way down and how far in from it
    bool edgeNear(float x, float z, float within, float &ex, float &ez, float &nx, float &nz, float &dist, bool &hole)
    {
        bool found = false;
        dist = within;
        auto consider = [&](float ax, float az, float bx, float bz, float downX, float downZ, bool isHole, bool onA,
                            bool onB) {
            const float sx = bx - ax, sz = bz - az, len2 = sx * sx + sz * sz;
            if (len2 < 1e-6f)
                return;
            const float t = ((x - ax) * sx + (z - az) * sz) / len2;
            if (t < -0.02f || t > 1.02f)
                return; // past the stretch's ends: another stretch's
            // a hole's rim: only where the whole body is along the hole, cell.json's "the balance: at a hole, kept from
            // its corners" from a corner (an end where the rim goes on, the next panel open too, is no corner)
            const float len = std::sqrt(len2), keep = isHole ? g_numbers.balanceHoleCorner : 0.0f;
            if ((!onA && t * len < keep) || (!onB && (1.0f - t) * len < keep))
                return;
            const float in = (ax - x) * downX + (az - z) * downZ; // ahead to it along the way down
            if (in < -1.0f || in > dist)
                return;
            const float c = std::clamp(t, 0.0f, 1.0f);
            found = true, dist = in, hole = isHole, nx = downX, nz = downZ;
            ex = ax + sx * c, ez = az + sz * c;
        };
        for (size_t i = 0, n = g_outline.size(); i < n; ++i)
        {
            const auto &p = g_outline[i], &q = g_outline[(i + 1) % n];
            const float sx = q.first - p.first, sz = q.second - p.second, len = std::sqrt(sx * sx + sz * sz);
            consider(p.first, p.second, q.first, q.second, sz / len, -sx / len, false, true, true);
        }
        for (const HoleEdge &e : g_holeEdges)
            consider(e.ax, e.az, e.bx, e.bz, -e.nx, -e.nz, true, e.goesOnA, e.goesOnB);
        return found;
    }
    void startBalance(uint8_t *rdram, uint32_t f, uint32_t player, float ex, float ez, float nx, float nz, bool hole,
                      const char *why, bool run)
    {
        // a run onto the edge: facing out over it (turned to it quickly, whichever way it faced as the run started);
        // a stagger: as it faces, its back to the way down the other way round
        const float facing = readFloat(rdram, f + kFacing) * 3.14159265f / 180.0f;
        const bool backward = !run && std::sin(facing) * nx + std::cos(facing) * nz < 0.0f;
        for (uint32_t clip : {kBalanceClip, kBalanceClipBack, kFallFaceFirst, kFallBackward})
            if (!vendetta_animations_cageClip(clip))
                return; // the cell's balance clips not there: as before
        Balance &b = g_balance[player];
        b = Balance();
        b.on = true, b.hole = hole, b.backward = backward, b.ex = ex, b.ez = ez, b.nx = nx, b.nz = nz;
        b.turned = readFloat(rdram, f + kFacing);
        g_runAtEdge[player] = RunAtEdge();
        std::cerr << "[cell] balance: player " << player << " " << why << ": balancing " << (backward ? "(its back to it) " : "")
                  << "at " << (hole ? "a hole's rim" : "the roof's edge")
                  << " (state " << Ps2FastRead32(rdram, f + kState) << ", hips " << readFloat(rdram, f + kHips) << " "
                  << readFloat(rdram, f + kHips + 8u) << ", the edge at " << ex << " " << ez << ", the way down " << nx
                  << " " << nz << ")" << std::endl;
        setState(rdram, f, kShakeState);
    }
    // each picture, a fighter on the roof: anyone running at an edge (an Irish whip's runner, or one running by itself
    // and not stopped in time: state 8, its step +0x588, any of its steps, the stop's slide too), or one staggered by a
    // strike near one, starts the balance; one balancing whose state changed (the game's: a hit or a grab) falls off or is let go
    void balanceWatch(uint8_t *rdram, uint32_t f, uint32_t player, float x, float z)
    {
        Balance &b = g_balance[player];
        const uint32_t state = Ps2FastRead32(rdram, f + kState);
        if (b.on)
        {
            if (!g_onRoof[player])
            {
                b = Balance();
                return;
            }
            if (state == kShakeState)
                return;
            if (state >= 34u && state <= 42u)
            {
                std::cerr << "[cell] balance: player " << player << " grabbed while balancing (state " << state
                          << "): the grapple goes on" << std::endl;
                b = Balance();
                return;
            }
            // a strike (or anything else of the game's): knocked off
            RoofFall &r = g_falls[player];
            r = RoofFall();
            r.pending = true, r.slammed = false, r.offEdge = !b.hole, r.pushed = true, r.backward = b.backward;
            r.nx = b.nx, r.nz = b.nz;
            std::cerr << "[cell] balance: player " << player << " hit while balancing (state " << state << "): falls "
                      << (b.hole ? "through the hole" : "off the roof's edge") << std::endl;
            b = Balance();
            return;
        }
        if (!g_onRoof[player] || g_falls[player].pending || g_falls[player].on)
        {
            g_runAtEdge[player] = RunAtEdge();
            return;
        }
        if (const RunAtEdge e = g_runAtEdge[player]; e.on)
        {
            startBalance(rdram, f, player, e.ex, e.ez, e.nx, e.nz, e.hole, "ran at an edge from right by it", true);
            return;
        }
        float ex, ez, nx, nz, dist;
        bool hole = false;
        // tests: VENDETTA_CELLTEST_BALANCE=facing|back: player 0 starts balancing at the nearest edge, once (facing out
        // over it as a run onto it, or with its back to it as a stagger facing into the roof)
        static const char *testBalance = std::getenv("VENDETTA_CELLTEST_BALANCE");
        static bool testBalanced = false;
        if (testBalance && !testBalanced && player == 0u && edgeNear(x, z, 40.0f, ex, ez, nx, nz, dist, hole))
        {
            testBalanced = true;
            const bool facingOut = std::strcmp(testBalance, "back") != 0;
            if (!facingOut)
            {
                const float a = std::atan2(-nx, -nz) * 180.0f / 3.14159265f;
                writeFloat(rdram, f + kFacing, a), writeFloat(rdram, f + kClipFacing, a);
            }
            startBalance(rdram, f, player, ex, ez, nx, nz, hole, "put there by the test", facingOut);
            return;
        }
        if (state == 8u)
        {
            const float sx = readFloat(rdram, f + kRunStep), sz = readFloat(rdram, f + kRunStep + 8u);
            const float len = std::sqrt(sx * sx + sz * sz);
            if (len > 1e-4f && edgeNear(x, z, g_numbers.balanceRunNear, ex, ez, nx, nz, dist, hole) &&
                (sx * nx + sz * nz) / len > 0.6f)
                startBalance(rdram, f, player, ex, ez, nx, nz, hole,
                             (Ps2FastRead16(rdram, f + kRunKind) & kWhipped) ? "whipped onto an edge" : "ran onto an edge", true);
        }
        else if ((state == 16u || state == 19u) && edgeNear(x, z, g_numbers.balanceStaggerNear, ex, ez, nx, nz, dist, hole))
            startBalance(rdram, f, player, ex, ez, nx, nz, hole, "staggered near an edge", false);
    }

    void setState(uint8_t *rdram, uint32_t f, uint32_t state); // (below, with the door)
    void eachPicture(uint8_t *rdram, std::vector<vendetta_wallkeep::Fighter> &out)
    {
        buildHole(rdram);
        for (int i = 0; i < 4; ++i)
        {
            const uint32_t f = fighterAt(i);
            if (!present(rdram, f))
                continue;
            const uint32_t player = Ps2FastRead32(rdram, f + kPlayer) & 3u;
            float x = readFloat(rdram, f + kHips), z = readFloat(rdram, f + kHips + 8u);
            {
                // back down off the cell (off the roof, or out of the cell's state 102: a climb, a fall through or off
                // the roof, the door's shake): the side found again where the hips are. A climb is made from outside, so
                // one that ended in the ring through a hole kept the outside's side, and the outside's walls then put a
                // run out of the ring outside the cell. Right at the line the side it had is kept.
                const bool up = g_onRoof[player] || Ps2FastRead32(rdram, f + kState) == kShakeState;
                if (g_wasUp[player] && !up && g_side[player] >= 0)
                {
                    const float by = outsideBy(x, z);
                    const int now = by > 0.0f ? 1 : 0;
                    if (std::fabs(by) > kDownLine && now != g_side[player])
                    {
                        std::cerr << "[cell] player " << player << " down off the cell " << (now ? "outside" : "inside")
                                  << " it (was " << (g_side[player] ? "outside" : "inside") << ", state "
                                  << Ps2FastRead32(rdram, f + kState) << ", hips " << x << ", " << z << ")" << std::endl;
                        g_side[player] = now;
                    }
                }
                g_wasUp[player] = up;
            }
            int side = sideOf(rdram, f);
            DoorShake &shake = g_shakes[player];
            if (shake.on && Ps2FastRead32(rdram, f + kState) != kShakeState)
            {
                std::cerr << "[cell] player " << player << "'s shake of the door stopped (state "
                          << Ps2FastRead32(rdram, f + kState) << "): the door keeps its damage, "
                          << static_cast<int>(g_doorDamage * 100.0f + 0.5f) << "%" << std::endl;
                shake = DoorShake();
            }
            roofHold(rdram, f);
            balanceWatch(rdram, f, player, x, z);
            if (g_onRoof[player] && !g_falls[player].pending && !g_falls[player].on && !g_holeBoxes.empty())
            {
                // over the hole, not in a move (the one receiving one falls when its slam lands, below in the sounds;
                // a move that ends with it lying over the hole, or a knock that took it there, now)
                const uint32_t state = Ps2FastRead32(rdram, f + kState);
                if (!inMove(state) && state != kShakeState && inHole(x, z, -kHoleIn))
                    markFall(rdram, f, down(state), down(state) ? "lying over the hole" : "over the hole");
                // receiving a move that has lifted it (cell.json's "the roof's panels: clear air under a body slammed") and
                // let it go (its last slam landed), its hips over the hole at any picture after: it falls through in the
                // move's pose. Its impact may come with the hips still on the roof and the body settle on over the hole
                // after; at the move's end the lying state's push (a box as wide as the body, the rim a wall to it) would
                // shove it back onto the roof. Held (before the last slam) the move carries it over the hole and on.
                else if ((state == 38u || state == 42u || state == 18u) && g_slamAir[player].state == state &&
                         g_slamAir[player].most >= g_numbers.panelAir && g_slamAir[player].released && inHole(x, z, 0.0f))
                    markFall(rdram, f, true, "a move carried it over the hole");
            }
            const SlamAir &air = g_slamAir[player]; // (the last picture's: trackSlamAir below)
            const bool moveEnded = g_onRoof[player] && air.state && air.state != Ps2FastRead32(rdram, f + kState) &&
                                   air.most >= g_numbers.panelAir;
            if (!g_falls[player].pending && !g_falls[player].on &&
                ((liftedReceiver(rdram, f, player) && air.released) || moveEnded))
            {
                // receiving a move that has lifted it and let it go (its last slam landed), or the move just over, its
                // hips past the roof's edge: thrown off, down to the floor outside in the move's pose (as a move through
                // the hole, the edge's fall after). Held, before its last slam, the move carries it out over the drop and
                // maybe back (the edge doesn't hold a lifted body, below): no fall.
                float nx = 0.0f, nz = 1.0f;
                if (pastRoofEdge(x, z, nx, nz) > 0.0f)
                {
                    RoofFall &r = g_falls[player];
                    r = RoofFall();
                    r.pending = true, r.slammed = true, r.offEdge = true, r.nx = nx, r.nz = nz;
                    std::cerr << "[cell] edge: player " << player << " thrown off the roof's edge ("
                              << (moveEnded ? "its move ended with it over" : "let go over it at its move's last slam") << ", state "
                              << Ps2FastRead32(rdram, f + kState) << ", clip 0x" << std::hex << Ps2FastRead32(rdram, f + 0xFCu)
                              << std::dec << ", hips " << x << " " << z << ", the way down " << nx << " " << nz << ")" << std::endl;
                }
            }
            runStop(rdram, f);
            trackSlamAir(rdram, f, player);
            trackWall(rdram, f, player);
            // VENDETTA_CELLTEST_FALL=<seconds> (tests): that long into the fight, the panel under the first fighter
            // breaks as a slam would break it, and everyone on it falls through
            // VENDETTA_CELLTEST_DOOR=1 (tests): the door broken as the fight starts
            if (i == 0 && !g_doorBroken && g_door >= 0)
            {
                static const bool doorTest = []() { const char *v = std::getenv("VENDETTA_CELLTEST_DOOR"); return v && *v == '1'; }();
                if (doorTest)
                    breakDoor(rdram, player);
            }
            if (i == 0)
            {
                static const int fallAt =[]() { const char *v = std::getenv("VENDETTA_CELLTEST_FALL"); return v ? std::atoi(v) * 60 : -1; }();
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
                g_lieMeasure[player] = 30;
            }
            if (g_lieMeasure[player] > 0 && --g_lieMeasure[player] == 0 && g_log &&
                Ps2FastRead32(rdram, f + kState) == kLyingState)
            {
                // (VENDETTA_CELLLOG) half a second into lying: the body's points from its anchor, along its facing and across
                const float ax = readFloat(rdram, f + kX), az = readFloat(rdram, f + kZ);
                const float a = readFloat(rdram, f + kFacing) * 3.14159265f / 180.0f, dx = std::sin(a), dz = std::cos(a);
                float lo = 1e9f, hi = -1e9f, wide = 0.0f, nearCell = 1e9f, nearWall = 1e9f;
                float hipsAlong = 0.0f, hipsAcross = 0.0f;
                hipsFromAnchor(rdram, f, hipsAlong, hipsAcross);
                for (uint32_t k = 0; k < kMovedPoints; ++k)
                {
                    const float x = readFloat(rdram, f + kHips + 12u * k), z = readFloat(rdram, f + kHips + 12u * k + 8u);
                    const float px = x - ax, pz = z - az;
                    lo = std::min(lo, px * dx + pz * dz), hi = std::max(hi, px * dx + pz * dz);
                    wide = std::max(wide, std::fabs(px * dz - pz * dx));
                    nearCell = std::min(nearCell, outsideBy(x, z));
                    float d = 0.0f;
                    while (d < 30.0f && !vendetta_walls::pastOutside(x + d, z) && !vendetta_walls::pastOutside(x - d, z) &&
                           !vendetta_walls::pastOutside(x, z + d) && !vendetta_walls::pastOutside(x, z - d))
                        d += 0.1f;
                    nearWall = std::min(nearWall, d);
                }
                std::cerr << "[cell] panels: player " << player << " lying (ending " << Ps2FastRead32(rdram, f + 0x3ECu)
                          << ", facing " << a * 180.0f / 3.14159265f << "): its body from " << lo << " to " << hi
                          << " along its facing, " << wide << " across, the anchor " << outsideBy(ax, az)
                          << " out of the cell; its points at least " << nearCell << " out of the cell, " << nearWall
                          << " from the outside wall; the head from the feet "
                          << std::remainder(bodyHeading(rdram, f) - a * 180.0f / 3.14159265f, 360.0f)
                          << " degrees off its facing, the hips " << hipsAlong << " along it, " << hipsAcross << " across"
                          << std::endl;
            }
            else if (g_falls[player].lying && Ps2FastRead32(rdram, f + kState) != kLyingState &&
                     Ps2FastRead32(rdram, f + kState) != kShakeState)
                g_falls[player].lying = false; // (up, or something else, before lying)
            if (g_falls[player].pending)
            {
                // the fall starts: off the roof (its shadow and sounds the floor's again), into state 102 (our fall)
                RoofFall &r = g_falls[player];
                r.pending = false, r.on = true, r.landed = false, r.speed = r.pushed ? -g_numbers.balanceFallUp : 0.0f;
                r.faceDown = r.pushed && !r.backward, r.falling = false, r.liftKnown = false;
                r.pictures = 0;
                g_onRoof[player] = false;
                setState(rdram, f, kShakeState);
                std::cerr << "[cell] panels: player " << player << (r.offEdge ? " falls off the roof's edge (state " : " falls through the roof (state ")
                          << Ps2FastRead32(rdram, f + 0x4Cu) << ", " << (r.slammed ? "the one slammed" : r.pushed ? "knocked off balancing" : "standing on it")
                          << ")" << std::endl;
            }
            static uint32_t picture = 0u;
            if (g_trace && i == 0)
                ++picture;
            if (g_trace && picture % g_traceEvery == 0u)
            {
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
            if (g_onRoof[player] && g_balance[player].on)
                continue; // balancing at the edge: placed by its own state, nearer the edge than a body is kept
            if (g_onRoof[player] && liftedReceiver(rdram, f, player))
                continue; // a move that has lifted it carries it: the edge doesn't hold it (thrown off, above)
            if (g_onRoof[player])
            {
                // on the roof: held inside its edge (a body a move carries before it lifts it too); none of the cell's sides.
                // A body the walls' push holds (walking, standing, striking) has its limbs let out over the edge: nothing is
                // there to hit, and a fist over the drop (knocking a balancer off) made a standoff that held the computer up
                // to 4 further in for seconds, short of where it climbs down (seen 2026-12-13: 6.33 in, the climb's 4)
                vendetta_wallkeep::Fighter kept{f, {}};
                kept.solids.push_back({g_outline, true, 1e9f, kKeep, -1, true});
                out.push_back(std::move(kept));
                continue;
            }
            if (shake.on || side < 0 || Ps2FastRead32(rdram, f + kState) == kShakeState)
                continue; // the door's shaker, a climber and the climb's shaker are placed by their own state
            const float by = outsideBy(x, z);
            const bool wrong = side == 0 ? by > 0.0f : by < 0.0f;
            // through the doorway only clearly past its line: a walk's first steps sway the hips across it, and each
            // change of side turned a computer's walk round (seen 2026-12-07: 3 s on the spot, the side every picture)
            if (wrong && std::fabs(by) > kDoorPast && g_doorBroken && inDoorway(x, z))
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
    constexpr uint32_t kFallingFaceDown = 0x3274u, kLandingFaceDown = 0x3275u;
    constexpr float kMatHeight = 10.5f;
    // Knocked off the roof's edge: the turn (degrees, signed) its fall takes in the air so it lands lying where it fits
    // between the cell and the outside wall. The strip outside the cell is narrower than a body lying straight out
    // from it (its head in the outside wall, its feet in the mesh), so the body is turned toward lying along the strip,
    // only as far as it needs (none where there is room, as by the cell's corners), the way with more room; none fits:
    // the turn with the most. The lying body from cell.json's "the balance: lying, ..." (the game's lying pose measured).
    float fallTurn(uint8_t *rdram, uint32_t f, uint32_t player, const RoofFall &r, bool ownHead = false, float head = 0.0f)
    {
        // from its anchor (a move's fall: just put under the hips for its falling pose; the body's points are the last
        // picture's until the pose is drawn); its head toward the drop, or (a move's fall) the way `head` points, degrees
        const float ax = readFloat(rdram, f + kX), az = readFloat(rdram, f + kZ);
        // where it lands: out along the way down to cell.json's distance (and about a picture's push past it)
        const float out = std::max(0.0f, g_numbers.balanceFallOut + 1.0f - outsideBy(ax, az));
        const float lx = ax + r.nx * out, lz = az + r.nz * out;
        const float c = g_numbers.lieClear;
        // the room left at a point: from the cell's line out, and to the outside wall (the walls' four ways)
        auto room = [&](float x, float z) {
            float best = outsideBy(x, z) - c;
            for (float d = 0.0f; d <= 12.0f && !vendetta_walls::pastOutside(x, z); d += 0.25f)
            {
                if (vendetta_walls::pastOutside(x + d, z) || vendetta_walls::pastOutside(x - d, z) ||
                    vendetta_walls::pastOutside(x, z + d) || vendetta_walls::pastOutside(x, z - d))
                    return std::min(best, d - c);
            }
            return vendetta_walls::pastOutside(x, z) ? -1.0f : best;
        };
        // the body turned by t: its two sides at its place, and its two ends (the head's toward the drop) with half its
        // width to each side (the hands by the head, the feet apart)
        auto fit = [&](float t) {
            const float a = (ownHead ? head * 3.14159265f / 180.0f : std::atan2(r.nx, r.nz)) + t * 3.14159265f / 180.0f,
                        ux = std::sin(a), uz = std::cos(a);
            const float w = g_numbers.lieAcross, h = w * 0.5f;
            const float hx = lx + ux * g_numbers.lieToward, hz = lz + uz * g_numbers.lieToward;
            const float fx = lx - ux * g_numbers.lieAway, fz = lz - uz * g_numbers.lieAway;
            return std::min({room(hx + uz * h, hz - ux * h), room(hx - uz * h, hz + ux * h),
                             room(fx + uz * h, fz - ux * h), room(fx - uz * h, fz + ux * h),
                             room(lx + uz * w, lz - ux * w), room(lx - uz * w, lz + ux * w)});
        };
        float bestTurn = 0.0f, bestRoom = fit(0.0f);
        if (bestRoom < 0.0f)
            for (float t = 5.0f; t <= 90.0f; t += 5.0f)
            {
                const float left = fit(t), right = fit(-t);
                const float better = std::max(left, right), turn = left >= right ? t : -t;
                if (better > bestRoom)
                    bestRoom = better, bestTurn = turn;
                if (better >= 0.0f)
                    break;
            }
        std::cerr << "[cell] balance: player " << player << "'s fall off the edge turns " << bestTurn
                  << " degrees in the air (lands at " << lx << ", " << lz << ", " << (bestRoom >= 0.0f ? "room left " : "short by ")
                  << std::fabs(bestRoom) << ")" << std::endl;
        return bestTurn;
    }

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
            if (g_log)
            {
                float along = 0.0f, across = 0.0f;
                hipsFromAnchor(rdram, f, along, across);
                std::cerr << "[cell] panels: player " << player << " landed (facing " << readFloat(rdram, f + kFacing)
                          << ", the last clip's turn " << readFloat(rdram, f + 0x148u) << ", place " << readFloat(rdram, f + 0x138u)
                          << " " << readFloat(rdram, f + 0x140u) << "): the head from the feet "
                          << std::remainder(bodyHeading(rdram, f) - readFloat(rdram, f + kFacing), 360.0f)
                          << " degrees off its facing, the hips " << along << " along it, " << across << " across" << std::endl;
            }
            // The landing (0x3242) ends with the body lying another way round its facing than the game's lying face up
            // (ending 51) lies: its head 126 degrees off the facing, the lying pose's 178. The blend into the lying pose
            // happens in the world (the old pose keeps its heading), so the body swung about 55 degrees on the mat.
            // Turned so the lying pose lies the way the landing left it, its hips where they are: the lying clip starts at
            // the last clip's place and turn (+0x138 / +0x140, +0x148), and the anchor and facing as well.
            // Face down (the face-first landing 0x3275) the same, into the game's lying face down (ending 52).
            {
                // the lying pose's head off its facing, and its hips along it: ending 51 (face up) 178.35, -1.15; ending
                // 52 (face down, measured the same way: the "lying (ending 52 ...)" log line) 0.6, 1.15
                const float kLyingHead = r.faceDown ? 0.6f : 178.35f, kLyingHips = r.faceDown ? 1.15f : -1.15f;
                const float turn = std::remainder(bodyHeading(rdram, f) - kLyingHead, 360.0f);
                const float hx = readFloat(rdram, f + kHips), hz = readFloat(rdram, f + kHips + 8u);
                const float a = turn * 3.14159265f / 180.0f;
                const float ax = hx - std::sin(a) * kLyingHips, az = hz - std::cos(a) * kLyingHips;
                for (const uint32_t o : {kFacing, kClipFacing, 0x148u})
                    writeFloat(rdram, f + o, turn);
                writeFloat(rdram, f + kX, ax), writeFloat(rdram, f + kZ, az);
                writeFloat(rdram, f + 0x138u, ax), writeFloat(rdram, f + 0x140u, az);
            }
            lieDown(rdram, f, r.faceDown ? 52u : 51u);
            r = RoofFall();
            r.lying = true;
            finish(rdram, ctx, f, 0u);
            return;
        }
        if (r.pushed)
        {
            // knocked off balancing: facing as it balanced (the game's reaction may have turned it to the hitter), and
            // first the hit (its fall's clip starts with it), held at the edge for cell.json's pictures
            const float way = r.backward ? -1.0f : 1.0f;
            if (r.offEdge && r.pictures == static_cast<int>(g_numbers.balanceHit) + 1)
                r.turn = fallTurn(rdram, f, player, r);
            if (r.pictures > static_cast<int>(g_numbers.balanceHit))
            {
                // the drop: turning to where it lands lying (cell.json's degrees a picture)
                const float step = std::max(g_numbers.fallTurn, 0.1f), off = r.turn - r.turned;
                r.turned = std::fabs(off) <= step ? r.turn : r.turned + (off > 0.0f ? step : -step);
            }
            const float facing = std::atan2(r.nx * way, r.nz * way) * 180.0f / 3.14159265f + r.turned;
            writeFloat(rdram, f + kFacing, facing);
            writeFloat(rdram, f + kClipFacing, facing);
            if (r.pictures <= static_cast<int>(g_numbers.balanceHit))
            {
                if (r.pictures == 1)
                    finish(rdram, ctx, f, r.backward ? kFallBackward : kFallFaceFirst, 2u);
                else
                    ctx->pc = getRegU32(ctx, 31);
                return;
            }
        }
        // gravity: the cage's fall into the ring's; knocked off balancing, cell.json's "the balance: knocked off, times
        // gravity" when it has one
        const float times = r.pushed && g_numbers.balanceFallGravity > 0.0f ? g_numbers.balanceFallGravity
                                                                             : vendetta_cage::cageFile().numbers.fallGravity;
        // knocked off balancing: eased into the fall over cell.json's "the balance: knocked off, easing into the fall
        // (pictures)": the drop's first pictures move only part of a picture's worth (none of it at the start, all of it
        // after that many), so it tips off the edge rather than leaving it at full speed
        float pace = 1.0f;
        if (r.pushed && g_numbers.balanceFallEase > 0.0f)
            pace = std::clamp((r.pictures - g_numbers.balanceHit) / g_numbers.balanceFallEase, 0.0f, 1.0f);
        r.speed += 9.8f * (22.0f / 1.85f) / 3600.0f * (times > 0.0f ? times : 1.0f) * pace;
        const float y = readFloat(rdram, f + kY);
        const float ground = r.offEdge ? 0.0f : kMatHeight; // the floor outside, or the ring's mat
        // a falling pose and its landing (face up the cage's, face down the cell's): a fall through a broken panel from
        // the start; knocked off after its hit; a move through a hole once the hips are below the roof (until then the
        // move's own animation)
        if (!r.pushed && !r.slammed && r.pictures == 1)
            r.falling = true;
        const uint32_t fallingClip = r.faceDown ? kFallingFaceDown : kFallingClip;
        const uint32_t landingClip = r.faceDown ? kLandingFaceDown : kLandingClip;
        if (r.falling && !r.liftKnown)
        {
            float x = 0.0f, fall = 0.0f, land = 0.0f, z = 0.0f;
            if (vendetta_cage::clipRoot(rdram, f, fallingClip, 0.0f, x, fall, z) &&
                vendetta_cage::clipRoot(rdram, f, landingClip, 0.0f, x, land, z))
                r.lift = std::max(0.0f, land - fall);
            r.liftKnown = true;
        }
        // (not yet in the falling pose: landing as it is, the landing blended in)
        const float landAt = ground + (r.falling ? r.lift : 0.0f);
        // knocked off balancing: out over the drop as it falls (off the edge until the anchor is cell.json's distance
        // past the cell's line; through a hole until it is well inside the hole)
        float push = 0.0f;
        if (r.slammed && r.offEdge &&
            outsideBy(readFloat(rdram, f + kHips), readFloat(rdram, f + kHips + 8u)) < g_numbers.balanceFallOut)
            push = g_numbers.balanceFallOutSpeed;
        if (r.pushed)
        {
            const float ax = readFloat(rdram, f + kX), az = readFloat(rdram, f + kZ);
            if (r.offEdge ? outsideBy(ax, az) < g_numbers.balanceFallOut : !inHole(ax, az, -3.0f))
                push = g_numbers.balanceFallOutSpeed * pace;
        }
        if (r.slammed && r.offEdge && r.falling)
        {
            // thrown off the edge by a move, in its falling pose: turning to where it lands lying
            const float step = std::max(g_numbers.fallTurn, 0.1f), off = r.turn - r.turned;
            r.turned = std::fabs(off) <= step ? r.turn : r.turned + (off > 0.0f ? step : -step);
            writeFloat(rdram, f + kFacing, r.poseFacing + r.turned);
        }
        writeFloat(rdram, f + kClipFacing, readFloat(rdram, f + kFacing)); // (the falling pose's own left it unset)
        if (y - r.speed * pace > landAt)
        {
            moveBy(rdram, f, r.nx * push, -r.speed * pace, r.nz * push);
            if (!r.pushed && !r.slammed && r.pictures == 1)
                finish(rdram, ctx, f, fallingClip, 2u);
            else if (r.pushed && !r.falling && r.pictures > static_cast<int>(g_numbers.balanceHit) &&
                     readFloat(rdram, f + kRemaining) <= 0.0f)
            {
                // knocked off: its clip (the hit, then into the falling pose with the root where the hit left it) over:
                // the falling pose, the anchor moved by the two roots' difference so the body stays put
                float x0 = 0.0f, y0 = 0.0f, z0 = 0.0f, x1 = 0.0f, y1 = 0.0f, z1 = 0.0f;
                const uint32_t clip = r.backward ? kFallBackward : kFallFaceFirst;
                float last = 0.0f, reachX = 0.0f, reachZ = 0.0f, at = 0.0f;
                if (vendetta_cage::clipReach(rdram, f, clip, reachX, reachZ, at, last) &&
                    vendetta_cage::clipRoot(rdram, f, clip, last, x0, y0, z0) &&
                    vendetta_cage::clipRoot(rdram, f, fallingClip, 0.0f, x1, y1, z1))
                {
                    const float a = readFloat(rdram, f + kClipFacing) * 3.14159265f / 180.0f;
                    moveBy(rdram, f, std::sin(a) * (z0 - z1), y0 - y1, std::cos(a) * (z0 - z1));
                    if (g_log)
                        std::cerr << "[cell] balance: player " << player << " in the falling pose, the anchor moved "
                                  << z0 - z1 << " ahead, " << y0 - y1 << " up (" << x0 - x1 << " across left)" << std::endl;
                }
                r.falling = true;
                finish(rdram, ctx, f, fallingClip, 0u);
            }
            else if (r.slammed && !r.falling &&
                     readFloat(rdram, f + kHips + 4u) < vendetta_cell::roofHeight() - g_numbers.panelMoveFall)
            {
                // a move through a hole, the hips below the roof: from the move's own animation into the falling pose the
                // way the move would leave the body lying (its ending: odd face up, even face down), the anchor put
                // under the hips where the pose has them (along its facing and up), blended in
                const uint32_t played = Ps2FastRead32(rdram, f + kPlayEnding);
                const uint32_t ending = played >= 51u && played <= 78u ? played : (Ps2FastRead16(rdram, f + 0x5B2u) & 1u) ? 52u : 51u;
                r.faceDown = (ending & 1u) == 0u;
                const uint32_t clip = r.faceDown ? kFallingFaceDown : kFallingClip;
                // turned so the falling pose's body points the way the move's does (its head from its feet, seen from
                // above): the falling poses hold it at their own angle off the facing (face up 0x3241 -141.1 degrees,
                // face down 0x3274 3.5: measured in the game), so with the move's facing kept the body swung round in
                // the air (about 45 degrees after a suplex); a body the move holds near upright (its head and feet
                // less than kHeadingLeast apart seen from above) keeps the move's facing
                const float moveFacing = readFloat(rdram, f + kFacing);
                const float moveHead = std::remainder(bodyHeading(rdram, f) - moveFacing, 360.0f);
                float facing = moveFacing;
                {
                    auto at = [&](uint32_t k, uint32_t c) { return readFloat(rdram, f + 0x150u + 12u * k + c); };
                    const float lx = at(5u, 0u) - 0.5f * (at(16u, 0u) + at(19u, 0u)),
                                lz = at(5u, 8u) - 0.5f * (at(16u, 8u) + at(19u, 8u));
                    constexpr float kHeadingLeast = 6.0f;
                    if (lx * lx + lz * lz >= kHeadingLeast * kHeadingLeast)
                        facing = std::remainder(bodyHeading(rdram, f) - (r.faceDown ? 3.5f : -141.1f), 360.0f);
                }
                writeFloat(rdram, f + kFacing, facing);
                writeFloat(rdram, f + kClipFacing, facing);
                float x1 = 0.0f, y1 = 0.0f, z1 = 0.0f;
                if (vendetta_cage::clipRoot(rdram, f, clip, 0.0f, x1, y1, z1))
                {
                    const float a = facing * 3.14159265f / 180.0f;
                    const float hx = readFloat(rdram, f + kHips), hy = readFloat(rdram, f + kHips + 4u),
                                hz = readFloat(rdram, f + kHips + 8u);
                    const float dx = hx - std::sin(a) * z1 - readFloat(rdram, f + kX), dy = hy - y1 - readFloat(rdram, f + kY),
                                dz = hz - std::cos(a) * z1 - readFloat(rdram, f + kZ);
                    moveBy(rdram, f, dx, dy, dz);
                    if (r.offEdge)
                    {
                        // off the roof's edge: the turn in the air so it lands lying where it fits on the strip
                        r.poseFacing = facing, r.turned = 0.0f;
                        r.turn = fallTurn(rdram, f, player, r, true, bodyHeading(rdram, f));
                    }
                    std::cerr << "[cell] panels: player " << player << (r.offEdge ? " off the roof's edge" : " through the hole")
                              << " (the move's head from the feet "
                              << moveHead << " degrees off its facing " << moveFacing << ", turned to " << facing
                              << "), into the falling pose "
                              << (r.faceDown ? "face down" : "face up") << " (the move's ending " << ending
                              << "), the anchor moved " << dx << " " << dy << " " << dz << std::endl;
                }
                r.falling = true;
                finish(rdram, ctx, f, clip, 2u);
            }
            else
                ctx->pc = getRegU32(ctx, 31);
            return;
        }
        // landed: on the mat, or on the floor outside the cell (its side now the outside)
        moveBy(rdram, f, r.nx * push, ground - y, r.nz * push);
        if (r.offEdge)
        {
            Ps2FastWrite16(rdram, f + kPlace,
                           static_cast<uint16_t>((Ps2FastRead16(rdram, f + kPlace) & ~(kOnApron | kInRing | 0x100u)) | kOnFloor));
            g_side[player] = 1;
        }
        else
            Ps2FastWrite16(rdram, f + kPlace,
                           static_cast<uint16_t>((Ps2FastRead16(rdram, f + kPlace) & ~(kOnApron | kOnFloor | 0x100u)) | kInRing));
        const float full = readFloat(rdram, f + kFullHealth), health = readFloat(rdram, f + kHealth);
        const float after = std::max(std::min(health, full * g_numbers.panelFallLeaves / 100.0f),
                                     health - full * (r.offEdge ? g_numbers.edgeFallDamage : g_numbers.panelFallDamage) / 100.0f);
        writeFloat(rdram, f + kHealth, after);
        writeFloat(rdram, f + kLastHit, health - after);
        std::cerr << "[cell] panels: player " << player << (r.offEdge ? " lands on the floor outside after " : " lands in the ring after ")
                  << r.pictures << " pictures, health "
                  << health << " -> " << after << " (of " << full << ")" << std::endl;
        if (r.slammed && !r.falling)
        {
            // (a move that never got below the roof's line in the air: lying as the move leaves it)
            const uint32_t played = Ps2FastRead32(rdram, f + kPlayEnding);
            const uint32_t ending = played >= 51u && played <= 78u ? played : (Ps2FastRead16(rdram, f + 0x5B2u) & 1u) ? 52u : 51u;
            lieDown(rdram, f, ending);
            r = RoofFall();
            r.lying = true;
            finish(rdram, ctx, f, 0u);
            return;
        }
        // (knocked off and landed before its falling pose: the landing blended in from where it is)
        const uint32_t blendIn = r.falling ? 0u : 2u;
        r.landed = true, r.pictures = 0;
        finish(rdram, ctx, f, landingClip, blendIn);
    }

    // The balance in state 102, each picture: placed facing the way down, the feet cell.json's distance from the edge
    // ("the balance: facing the drop, the feet from the edge", or with its back to it "the balance: the feet from the edge"),
    // 326C (teetering, balancing, back from the edge: one clip, blended in; 326F its back to the edge), then standing.
    // A hit or a grab changes the state (the game's): balanceWatch sees it.
    void balanceState(uint8_t *rdram, R5900Context *ctx, uint32_t f, uint32_t player)
    {
        Balance &b = g_balance[player];
        ++b.pictures;
        const float way = b.backward ? -1.0f : 1.0f; // facing the way down, or with its back to it
        const float facing = std::atan2(b.nx * way, b.nz * way) * 180.0f / 3.14159265f;
        // turned to it at cell.json's "the balance: the turn to the edge (degrees a picture)"
        float off = std::remainder(facing - b.turned, 360.0f);
        const float turn = std::max(g_numbers.balanceTurn, 1.0f);
        b.turned = std::fabs(off) <= turn ? facing : b.turned + (off > 0.0f ? turn : -turn);
        writeFloat(rdram, f + kFacing, b.turned);
        if (b.step == 0 || b.turned != facing || off != 0.0f)
            writeFloat(rdram, f + kClipFacing, b.turned);
        if (b.step == 0)
        {
            const float ax = readFloat(rdram, f + kX), az = readFloat(rdram, f + kZ);
            const float by = (b.ex - ax) * b.nx + (b.ez - az) * b.nz -
                             (b.backward ? g_numbers.balanceFeet : g_numbers.balanceFeetFacing);
            moveBy(rdram, f, b.nx * by, 0.0f, b.nz * by);
            b.step = 1;
            finish(rdram, ctx, f, b.backward ? kBalanceClipBack : kBalanceClip, 2u);
            return;
        }
        if (readFloat(rdram, f + kRemaining) > 0.0f)
        {
            ctx->pc = getRegU32(ctx, 31);
            return;
        }
        std::cerr << "[cell] balance: player " << player << " stepped " << (b.backward ? "forward" : "back")
                  << " from the edge (not hit in " << b.pictures / 60.0f << " s)" << std::endl;
        b = Balance();
        setState(rdram, f, kStanding);
        finish(rdram, ctx, f, 0u);
    }

    // state 102 in a cell match, each picture: the door's shake (the grab, shaking with the bar, letting go)
    void holeClimbState(uint8_t *rdram, R5900Context *ctx, uint32_t f, uint32_t player)
    {
        HoleClimb &h = g_holeClimbs[player];
        ++h.pictures;
        // nobody hits or grabs it on its way down (as a climber)
        Ps2FastWrite16(rdram, f + kPlace, static_cast<uint16_t>(Ps2FastRead16(rdram, f + kPlace) | 0x4001u));
        const float facing = std::atan2(h.nx, h.nz) * 180.0f / 3.14159265f;
        const bool ended = readFloat(rdram, f + kRemaining) <= 0.0f;
        auto root = [&](uint32_t clip, float frame, float &up, float &ahead) {
            float across = 0.0f;
            up = 0.0f, ahead = 0.0f;
            return vendetta_cage::clipRoot(rdram, f, clip, frame, across, up, ahead);
        };
        auto say = [&](const std::string &what) {
            std::cerr << "[cell] hole: player " << player << " " << what << " (anchor " << readFloat(rdram, f + kX) << " "
                      << readFloat(rdram, f + kY) << " " << readFloat(rdram, f + kZ) << ", hips "
                      << readFloat(rdram, f + kHips) << " " << readFloat(rdram, f + kHips + 4u) << " "
                      << readFloat(rdram, f + kHips + 8u) << ")" << std::endl;
        };
        // the crouch facing the hole, the turn round on the feet (No Mercy's crouched turn on the truss) and over the rim
        // back first into the hang: one clip, 3279. Turned by the clip, not spun by the facing (the user, 2026-12-09:
        // "the rotating still looks not smooth, make more natural"); only the little turn to face the hole squarely is
        // the facing's, eased through the crouch
        const float frameNow = readFloat(rdram, f + 0x110u);
        const float u = h.step == 0 ? 0.0f : h.step == 1 ? std::clamp(frameNow / kHoleCrouchTo, 0.0f, 1.0f) : 1.0f;
        const float eased = u * u * (3.0f - 2.0f * u);
        if (h.step == 0)
        {
            h.face0 = readFloat(rdram, f + kFacing);
            h.turn = std::remainder(facing - h.face0, 360.0f); // (only as far off the hole's way as it walked up)
        }
        const float turned = h.step <= 1 ? std::remainder(h.face0 + h.turn * eased, 360.0f)
                             : h.step == 5 ? std::remainder(facing + 180.0f, 360.0f)
                                           : facing;
        writeFloat(rdram, f + kFacing, turned);
        writeFloat(rdram, f + kClipFacing, turned);
        auto lastFrame = [&](uint32_t clip) {
            float last = 0.0f, rx = 0.0f, rz = 0.0f, at = 0.0f;
            return vendetta_cage::clipReach(rdram, f, clip, rx, rz, at, last) ? last : 0.0f;
        };
        if (h.step == 0)
        {
            // the clip's anchor: its hands at its end on the rim (cell.json's "the hands ahead of the anchor")
            h.cx = h.ex - h.nx * g_numbers.holeHands, h.cz = h.ez - h.nz * g_numbers.holeHands;
            h.fromX = readFloat(rdram, f + kX), h.fromZ = readFloat(rdram, f + kZ);
            writeFloat(rdram, f + kY, vendetta_cell::roofHeight());
            h.step = 1;
            say("climbs down at the hole's rim (the anchor " + std::to_string(h.cx) + " " + std::to_string(h.cz) + ")");
            finish(rdram, ctx, f, kHoleDown, 2u);
            return;
        }
        if (h.step == 1)
        {
            // the anchor eased from where it stood to the clip's through the crouch (only a little: it starts only where
            // it can go straight down, and the clip has the hips where a walker is held from the rim)
            writeFloat(rdram, f + kX, h.fromX + (h.cx - h.fromX) * eased);
            writeFloat(rdram, f + kZ, h.fromZ + (h.cz - h.fromZ) * eased);
            if (!ended || h.pictures < 13)
            {
                ctx->pc = getRegU32(ctx, 31);
                return;
            }
            // the dangle from where the clip's end has the body: the anchor moved by the two clips' roots (the dangle's
            // first frame is the clip's last pose)
            float upM = 0.0f, aheadM = 0.0f, upD = 0.0f, aheadD = 0.0f;
            root(kHoleDown, lastFrame(kHoleDown), upM, aheadM);
            root(kHoleDangle, 0.0f, upD, aheadD);
            writeFloat(rdram, f + kX, h.cx + h.nx * (aheadM - aheadD));
            writeFloat(rdram, f + kZ, h.cz + h.nz * (aheadM - aheadD));
            writeFloat(rdram, f + kY, vendetta_cell::roofHeight() + upM - upD);
            g_onRoof[player] = false; // hanging in the hole: its shadow on the mat below
            h.step = 3, h.pictures = 0;
            say("hangs from the rim");
            finish(rdram, ctx, f, kHoleDangle, 0u);
            return;
        }
        if (h.step == 3)
        {
            // dangling: the clip, and at least cell.json's seconds (its last frame held)
            if (!ended || h.pictures < 2 || h.pictures < static_cast<int>(g_numbers.holeDangle * 60.0f))
            {
                ctx->pc = getRegU32(ctx, 31);
                return;
            }
            h.step = 4, h.pictures = 0, h.speed = 0.0f;
            say("lets go");
            finish(rdram, ctx, f, kHoleDrop, 2u);
            return;
        }
        if (h.step == 4)
        {
            // the drop: by gravity (the cage's "the drop outside, times gravity"), the dropping pose held; when the hips
            // are as high over the mat as the landing's first frame has them, the landing, its anchor on the mat
            const float times = vendetta_cage::cageFile().numbers.dropGravity;
            h.speed += 9.8f * (22.0f / 1.85f) / 3600.0f * (times > 0.0f ? times : 1.0f);
            float upD = 0.0f, aheadD = 0.0f, upL = 0.0f, aheadL = 0.0f;
            root(kHoleDrop, 0.0f, upD, aheadD);
            root(kHoleLand, 0.0f, upL, aheadL);
            const float y = readFloat(rdram, f + kY), landAt = kMatHeight + upL - upD;
            if (y - h.speed > landAt)
            {
                writeFloat(rdram, f + kY, y - h.speed);
                ctx->pc = getRegU32(ctx, 31);
                return;
            }
            // (3266 faces the other way from 3265: played turned half round, its hips where the drop's are)
            const float a = facing * 3.14159265f / 180.0f;
            moveBy(rdram, f, std::sin(a) * (aheadD + aheadL), kMatHeight - y, std::cos(a) * (aheadD + aheadL));
            Ps2FastWrite16(rdram, f + kPlace,
                           static_cast<uint16_t>((Ps2FastRead16(rdram, f + kPlace) & ~(kOnApron | kOnFloor | 0x100u)) | kInRing));
            g_side[player] = 0;
            h.step = 5, h.pictures = 0;
            writeFloat(rdram, f + kFacing, std::remainder(facing + 180.0f, 360.0f));
            writeFloat(rdram, f + kClipFacing, std::remainder(facing + 180.0f, 360.0f));
            say("lands in the ring");
            finish(rdram, ctx, f, kHoleLand, 0u);
            return;
        }
        // the landing: at its end standing in the ring, facing the way the body does (the hips' left to right, turned)
        if (!ended || h.pictures < 2)
        {
            ctx->pc = getRegU32(ctx, 31);
            return;
        }
        auto at = [&](uint32_t k, uint32_t c) { return readFloat(rdram, f + 0x150u + 12u * k + c); };
        const float dx = at(14u, 0u) - at(17u, 0u), dz = at(14u, 8u) - at(17u, 8u);
        const float stands = std::remainder(std::atan2(dx, dz) * 180.0f / 3.14159265f - 90.0f, 360.0f);
        writeFloat(rdram, f + kFacing, stands);
        writeFloat(rdram, f + kClipFacing, stands);
        h = HoleClimb();
        say("stands in the ring, facing " + std::to_string(stands));
        setState(rdram, f, kStanding);
        finish(rdram, ctx, f, 0u);
    }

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
        if (g_holeClimbs[player].on)
        {
            holeClimbState(rdram, ctx, fighter, player);
            return;
        }
        if (g_balance[player].on)
        {
            balanceState(rdram, ctx, fighter, player);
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
                               {"computer: going out to climb, a chance a second", &g_numbers.cpuGoOut, 0.0f, 1.0f},
                               {"computer: going out to climb, more chance a minute of the fight", &g_numbers.cpuGoOutMore, 0.0f, 1.0f},
                               {"computer: going out to climb, a chance a second, most", &g_numbers.cpuGoOutMost, 0.0f, 1.0f},
                               {"computer: going out to climb, a chance a second, every opponent down and hurt",
                                &g_numbers.cpuGoOutHurt, 0.0f, 1.0f},
                               {"computer: a climb by itself: no opponent standing nearer than", &g_numbers.cpuNear, 0.0f, 100.0f},
                               {"computer: seconds before following its opponent up", &g_numbers.cpuFollow, 0.0f, 60.0f},
                               {"computer: seconds before going at its opponent shaking the door", &g_numbers.cpuDoor, 0.0f, 60.0f},
                               {"computer: seconds on the roof before climbing down after its opponent", &g_numbers.cpuAfter,
                                0.0f, 60.0f},
                               {"computer: seconds alone on the roof before climbing down", &g_numbers.cpuAlone, 0.0f, 600.0f},
                               {"computer: seconds after climbing down before climbing by itself again", &g_numbers.cpuDownWait,
                                0.0f, 600.0f},
                               {"computer: climbed over the cell, the chance it stays on the roof", &g_numbers.cpuOverStay, 0.0f, 1.0f},
                               {"computer: a door shaker not close: the chance it goes to the door", &g_numbers.cpuDoorGo, 0.0f, 1.0f},
                               {"computer: a climber: the chance it climbs too, in place of shaking", &g_numbers.cpuClimbToo, 0.0f, 1.0f},
                               {"computer: runs on the roof: the opponent in from the edge", &g_numbers.cpuRunIn, 0.0f, 100.0f},
                               {"computer: runs on the roof: open roof past the opponent", &g_numbers.cpuRunPast, 0.0f, 200.0f},
                               {"computer: runs on the roof: a missed run stops from the edge", &g_numbers.cpuRunStop, 0.0f, 100.0f},
                               {"the roof's panels: slams a stage", &g_numbers.panelSlams, 1.0f, 100.0f},
                               {"the roof's panels: clear air under a body slammed", &g_numbers.panelAir, 0.0f, 100.0f},
                               {"the roof's panels: a fall through, damage", &g_numbers.panelFallDamage, 0.0f, 100.0f},
                               {"the roof's panels: a fall through leaves at least", &g_numbers.panelFallLeaves, 0.0f, 100.0f},
                               {"the roof's edge: a fall off it, damage", &g_numbers.edgeFallDamage, 0.0f, 100.0f},
                               {"the climb down through a hole: the hips this near its rim", &g_numbers.holeReach, 0.0f, 30.0f},
                               {"the climb down through a hole: the hands ahead of the anchor", &g_numbers.holeHands, 0.0f, 20.0f},
                               {"the climb down through a hole: dangling, seconds", &g_numbers.holeDangle, 0.0f, 10.0f},
                               {"the climb down through a hole: kept from a stretch's ends", &g_numbers.holeClear, 0.0f, 30.0f},
                               {"the roof's panels: a move through a hole, the falling pose this far below the roof", &g_numbers.panelMoveFall, 0.0f, 60.0f},
                               {"the roof's panels: a fall through, seconds down", &g_numbers.panelFallDown, 0.0f, 60.0f},
                               {"the balance: a run starts it this near an edge", &g_numbers.balanceRunNear, 0.0f, 60.0f},
                               {"the balance: a stagger starts it this near an edge", &g_numbers.balanceStaggerNear, 0.0f, 60.0f},
                               {"the balance: the feet from the edge", &g_numbers.balanceFeet, 0.0f, 20.0f},
                               {"the balance: facing the drop, the feet from the edge", &g_numbers.balanceFeetFacing, 0.0f, 20.0f},
                               {"the balance: at a hole, kept from its corners", &g_numbers.balanceHoleCorner, 0.0f, 40.0f},
                               {"the balance: a fall off the roof's edge lands this far out", &g_numbers.balanceFallOut, 0.0f, 14.0f},
                               {"the balance: knocked off, up at the start", &g_numbers.balanceFallUp, -5.0f, 5.0f},
                               {"the balance: knocked off, out a picture", &g_numbers.balanceFallOutSpeed, 0.0f, 5.0f},
                               {"the balance: knocked off, the hit before the fall (pictures)", &g_numbers.balanceHit, 0.0f, 120.0f},
                               {"the balance: knocked off, times gravity", &g_numbers.balanceFallGravity, 0.0f, 20.0f},
                               {"the balance: knocked off, easing into the fall (pictures)", &g_numbers.balanceFallEase, 0.0f, 120.0f},
                               {"the balance: the turn to the edge (degrees a picture)", &g_numbers.balanceTurn, 1.0f, 180.0f},
                               {"the balance: lying, the body toward the drop", &g_numbers.lieToward, 0.0f, 40.0f},
                               {"the balance: lying, the body away from the drop", &g_numbers.lieAway, 0.0f, 40.0f},
                               {"the balance: lying, the body across", &g_numbers.lieAcross, 0.0f, 20.0f},
                               {"the balance: lying, kept from the cell and the outside wall", &g_numbers.lieClear, 0.0f, 10.0f},
                               {"the balance: knocked off, the turn in the air (degrees a picture)", &g_numbers.fallTurn, 0.0f, 90.0f}};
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
    vendetta_cell::WallSounds g_wallSounds;  // cell.json's "wall sounds"

    // a list of the cage's recordings by name (names as cage.json's "custom sounds" keeps them: in capitals)
    void readNames(const vendetta_mods::Json &root, const char *key, std::vector<std::string> &names,
                   std::vector<std::string> &skipped, const char *section = "roof sounds")
    {
        const vendetta_mods::Json *list = root.find(key);
        if (!list)
            return;
        if (!list->isArray())
        {
            skipped.push_back(std::string("\"") + section + "\" \"" + key + "\" (not a list)");
            return;
        }
        for (const vendetta_mods::Json &name : list->items)
        {
            if (!name.isString() || name.text.empty())
            {
                skipped.push_back(std::string("\"") + section + "\" \"" + key + "\": an entry that is not a name");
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
    g_wallSounds = WallSounds{};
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
    if (const vendetta_mods::Json *wall = root.find("wall sounds"))
    {
        if (wall->isObject())
            readNames(*wall, "in place of a hit into the wall", g_wallSounds.hit, skipped, "wall sounds");
        else
            skipped.push_back("\"wall sounds\" (not an object)");
    }
    // a name the cage's recordings lack: said once here, never played
    const std::map<std::string, uint32_t> &recorded = vendetta_cage::customSoundIds();
    for (const std::vector<std::string> *list :
         {&g_roofSounds.onStep, &g_roofSounds.onStomp, &g_roofSounds.slam, &g_roofSounds.panelBreaks})
        for (const std::string &name : *list)
            if (recorded.find(name) == recorded.end())
                skipped.push_back("\"roof sounds\": \"" + name + "\" (no such recording in cage.json's \"custom sounds\")");
    for (const std::string &name : g_wallSounds.hit)
        if (recorded.find(name) == recorded.end())
            skipped.push_back("\"wall sounds\": \"" + name + "\" (no such recording in cage.json's \"custom sounds\")");
    for (const std::string &s : skipped)
        std::cerr << "[cell] cell.json: " << s << " not used" << std::endl;
    std::cerr << "[cell] cell.json: its animations' sounds for " << g_clipValues.sounds.size() << ", moments for "
              << g_clipValues.ropeBends.size() << ", speeds for " << g_clipValues.speeds.size() << ", "
              << g_clipValues.loops.size() << " looping; the cage's played with the cell's values: "
              << g_borrowedValues.size() << "; the roof's sounds: " << g_roofSounds.onStep.size() << " on a step, "
              << g_roofSounds.onStomp.size() << " on a stomp, " << g_roofSounds.slam.size() << " for a slam"
              << "; the wall's: " << g_wallSounds.hit.size() << " for a hit into it" << std::endl;
}

const vendetta_cell::RoofSounds &vendetta_cell::roofSounds() { return g_roofSounds; }

const vendetta_cell::WallSounds &vendetta_cell::wallSounds() { return g_wallSounds; }

bool vendetta_cell::hitCellWall(uint8_t *rdram, uint32_t fighter)
{
    using namespace vendetta_cell_walls;
    const uint32_t wall = g_lastWall[Ps2FastRead32(rdram, fighter + kPlayer) & 3u];
    return wall != 0u && wall >= g_firstInner && wall < g_firstRoof; // the inner faces, then the outer, the door's last
}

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
    std::fill(std::begin(g_overRoofSaid), std::end(g_overRoofSaid), false);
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
    std::fill(std::begin(g_holeClimbs), std::end(g_holeClimbs), HoleClimb());
    std::fill(std::begin(g_lastWall), std::end(g_lastWall), 0u);
    std::fill(std::begin(g_wallState), std::end(g_wallState), 0u);
    g_holeBoxes.clear(), g_holeEdges.clear(), g_holeMask = -1;
    std::fill(std::begin(g_balance), std::end(g_balance), Balance());
    std::fill(std::begin(g_runAtEdge), std::end(g_runAtEdge), RunAtEdge());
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

void vendetta_cell_walls::markFall(uint8_t *rdram, uint32_t f, bool slammed, const char *why)
{
    const uint32_t player = Ps2FastRead32(rdram, f + kPlayer) & 3u;
    if (!g_onRoof[player] || g_falls[player].on || g_falls[player].pending)
        return;
    g_falls[player].pending = true;
    g_falls[player].slammed = slammed;
    std::cerr << "[cell] panels: player " << player << " into the hole (" << why << ", state "
              << Ps2FastRead32(rdram, f + kState) << ", hips " << readFloat(rdram, f + kHips) << " "
              << readFloat(rdram, f + kHips + 8u) << ")" << std::endl;
}

const std::vector<std::array<float, 4>> &vendetta_cell::holeBoxes() { return vendetta_cell_walls::g_holeBoxes; }

bool vendetta_cell::overHole(float x, float z, float margin) { return vendetta_cell_walls::inHole(x, z, margin); }

bool vendetta_cell::holeBetween(float ax, float az, float bx, float bz, float margin)
{
    for (const std::array<float, 4> &b : vendetta_cell_walls::g_holeBoxes)
    {
        // the segment against the box grown by margin (slabs)
        const float lo[2] = {b[0] - margin, b[2] - margin}, hi[2] = {b[1] + margin, b[3] + margin};
        const float o[2] = {ax, az}, d[2] = {bx - ax, bz - az};
        float t0 = 0.0f, t1 = 1.0f;
        bool miss = false;
        for (int k = 0; k < 2 && !miss; ++k)
        {
            if (std::fabs(d[k]) < 1e-6f)
            {
                miss = o[k] <= lo[k] || o[k] >= hi[k];
                continue;
            }
            float a = (lo[k] - o[k]) / d[k], c = (hi[k] - o[k]) / d[k];
            if (a > c)
                std::swap(a, c);
            t0 = std::max(t0, a), t1 = std::min(t1, c);
            miss = t0 >= t1;
        }
        if (!miss)
            return true;
    }
    return false;
}

bool vendetta_cell::holeDetour(float x, float z, float gx, float gz, float margin, float &wx, float &wz)
{
    using namespace vendetta_cell_walls;
    // a line this far clear of the hole passes it (the rim holds a body 4.5 out); here and the goal first put just
    // clear of that (one at the rim is reached along it), each out through the nearest side of a box it is near
    constexpr float pass = 5.0f;
    if (g_holeBoxes.empty())
        return false;
    auto clear = [&](float &px, float &pz) {
        for (int round = 0; round < 3; ++round)
            for (const std::array<float, 4> &b : g_holeBoxes)
            {
                const float m = pass + 0.5f;
                if (px <= b[0] - m || px >= b[1] + m || pz <= b[2] - m || pz >= b[3] + m)
                    continue;
                const float out[4] = {px - (b[0] - m), (b[1] + m) - px, pz - (b[2] - m), (b[3] + m) - pz};
                const int k = static_cast<int>(std::min_element(out, out + 4) - out);
                if (k == 0)
                    px = b[0] - m;
                else if (k == 1)
                    px = b[1] + m;
                else if (k == 2)
                    pz = b[2] - m;
                else
                    pz = b[3] + m;
            }
    };
    clear(x, z);
    clear(gx, gz);
    if (!holeBetween(x, z, gx, gz, pass))
        return false;
    // the shortest way round: the broken panels' corners, margin out (those not over the hole), with here and the goal;
    // two in sight of each other joined; the first corner of the shortest way (Dijkstra over at most 34 places)
    std::vector<std::pair<float, float>> at{{x, z}, {gx, gz}};
    for (const std::array<float, 4> &b : g_holeBoxes)
        for (int c = 0; c < 4; ++c)
        {
            const float cx = c & 1 ? b[1] + margin : b[0] - margin, cz = c & 2 ? b[3] + margin : b[2] - margin;
            if (!inHole(cx, cz, pass))
                at.push_back({cx, cz});
        }
    const size_t n = at.size();
    std::vector<float> dist(n, 1e30f);
    std::vector<int> from(n, -1);
    std::vector<bool> done(n, false);
    dist[0] = 0.0f;
    for (size_t round = 0; round < n; ++round)
    {
        size_t u = n;
        for (size_t i = 0; i < n; ++i)
            if (!done[i] && dist[i] < 1e29f && (u == n || dist[i] < dist[u]))
                u = i;
        if (u == n || u == 1)
            break;
        done[u] = true;
        for (size_t v = 0; v < n; ++v)
        {
            if (done[v] || holeBetween(at[u].first, at[u].second, at[v].first, at[v].second, pass))
                continue;
            const float d = dist[u] + std::hypot(at[v].first - at[u].first, at[v].second - at[u].second);
            if (d < dist[v])
                dist[v] = d, from[v] = static_cast<int>(u);
        }
    }
    if (from[1] < 0)
        return false; // no way round: straight on (the rim holds it)
    int step = 1;
    while (from[step] != 0)
        step = from[step];
    wx = at[step].first, wz = at[step].second;
    return true;
}

bool vendetta_cell::balancing(uint8_t *rdram, uint32_t fighter)
{
    using namespace vendetta_cell_walls;
    return g_balance[Ps2FastRead32(rdram, fighter + kPlayer) & 3u].on;
}

void vendetta_cell::fallIntoHole(uint8_t *rdram, uint32_t fighter, const char *why)
{
    vendetta_cell_walls::markFall(rdram, fighter, true, why);
}

bool vendetta_cell::shakingDoor(uint8_t *rdram, uint32_t fighter)
{
    using namespace vendetta_cell_walls;
    return on(rdram) && fighter && g_shakes[Ps2FastRead32(rdram, fighter + kPlayer) & 3u].on &&
           Ps2FastRead32(rdram, fighter + kState) == kShakeState;
}

void vendetta_cell::slamReleased(uint8_t *rdram, uint32_t fighter)
{
    using namespace vendetta_cell_walls;
    const uint32_t player = Ps2FastRead32(rdram, fighter + kPlayer) & 3u;
    SlamAir &s = g_slamAir[player];
    if (s.state && s.state == Ps2FastRead32(rdram, fighter + kState))
        s.released = true;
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
        std::fill(std::begin(g_wasUp), std::end(g_wasUp), false);
        g_wasFighting = false;
        g_on = g_ok && cellMatch(rdram);
        if (g_on)
            build(rdram);
    }
    testPlace(rdram, fighter); // (tests) in any match
    if (!g_on || list == 0u || gameList - kGameFloorLists >= 0x40u)
        return list;
    if (g_onRoof[Ps2FastRead32(rdram, fighter + kPlayer) & 3u] && g_firstRoof)
    {
        // the roof's edge only (nothing else reaches up there), and the hole's rim; not the rim for one receiving a move
        // (a grapple's, a running grab's, a running attack's: their moves ask for the push too), so a slam can land it in
        // once the move has lifted it, no walls at all (the list's own end: empty), so the move can carry it off the edge
        const uint32_t state = Ps2FastRead32(rdram, fighter + kState);
        if (liftedReceiver(rdram, fighter, Ps2FastRead32(rdram, fighter + kPlayer) & 3u))
            return kRoofEdgeList + 4u;
        return state == 38u || state == 42u || state == 18u ? kRoofEdgeList : kRoofList;
    }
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
    {
        std::fill(std::begin(g_side), std::end(g_side), -1);
        std::fill(std::begin(g_wasUp), std::end(g_wasUp), false);
    }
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

    // Where the strip outside is cut: the places round the outline (roundAt's measure: a corner i at i, a side's middle
    // at i + 0.5) where the cell comes so near the outside walls that no body gets by (the body's box off the cell and
    // off the wall). On six sides the two side corners (5.4 to the barricade at 77): the strip is two halves, the door's
    // and the back's; on the square none.
    constexpr float kPass = 9.0f;
    std::vector<float> stripCuts()
    {
        std::vector<float> cuts;
        const size_t n = g_outline.size();
        if (n < 3)
            return cuts;
        auto normal = [&](size_t i, float &nx, float &nz) {
            const auto &a = g_outline[i], &b = g_outline[(i + 1) % n];
            const float dx = b.first - a.first, dz = b.second - a.second, len = std::max(std::sqrt(dx * dx + dz * dz), 1e-6f);
            nx = dz / len, nz = -dx / len;
        };
        for (size_t i = 0; i < n; ++i)
        {
            float ax, az, bx, bz;
            normal((i + n - 1) % n, ax, az);
            normal(i, bx, bz);
            float cx = ax + bx, cz = az + bz;
            const float len = std::max(std::sqrt(cx * cx + cz * cz), 1e-6f);
            cx /= len, cz /= len;
            if (vendetta_walls::pastOutside(g_outline[i].first + cx * kPass, g_outline[i].second + cz * kPass))
                cuts.push_back(static_cast<float>(i));
            const auto &p = g_outline[i], &q = g_outline[(i + 1) % n];
            if (vendetta_walls::pastOutside(0.5f * (p.first + q.first) + bx * kPass, 0.5f * (p.second + q.second) + bz * kPass))
                cuts.push_back(static_cast<float>(i) + 0.5f);
        }
        return cuts;
    }

    // a cut on the way round from s going d further (d > 0 round the outline's order, < 0 back)
    bool cutBetween(const std::vector<float> &cuts, float s, float d, float nf)
    {
        for (float c : cuts)
        {
            const float ahead = d > 0.0f ? std::fmod(c - s + nf, nf) : std::fmod(s - c + nf, nf);
            if (ahead > 0.0f && ahead < std::fabs(d))
                return true;
        }
        return false;
    }

    // two places on the strip outside joined by a walk on it (no cut between them both ways round)
    bool stripJoinedAt(float ax, float az, float bx, float bz)
    {
        const std::vector<float> cuts = stripCuts();
        if (cuts.size() < 2u)
            return true; // none, or one: round the other way
        const float nf = static_cast<float>(g_outline.size()), s = roundAt(ax, az), sg = roundAt(bx, bz);
        const float up = std::fmod(sg - s + nf, nf);
        return !cutBetween(cuts, s, up, nf) || !cutBetween(cuts, s, -(nf - up), nf);
    }

    // the next place on one side of the cell (0 inside, 1 outside) from (x, z) toward (gx, gz) on that side: straight
    // when nothing is in the way, else the next corner of the way in the turn kept (+1 round the outline's order, -1
    // back; 0, or the other way much shorter: the shorter). Outside, never through a cut in the strip (stripCuts):
    // false when the goal is past cuts both ways round (no walk reaches it)
    bool wayOnSide(int side, float x, float z, float gx, float gz, int &turn, float &wx, float &wz)
    {
        const int n = static_cast<int>(g_outline.size());
        const float s = roundAt(x, z), sg = roundAt(gx, gz), nf = static_cast<float>(n);
        const float up = std::fmod(sg - s + nf, nf), down = nf - up;
        bool cutUp = false, cutDown = false;
        if (side)
        {
            const std::vector<float> cuts = stripCuts();
            cutUp = cutBetween(cuts, s, up, nf), cutDown = cutBetween(cuts, s, -down, nf);
            if (cutUp && cutDown)
            {
                wx = x, wz = z;
                return false;
            }
        }
        // (a cut the short way round: never straight, by the body's width past a corner it would catch the wall there)
        const bool clear = side ? !(up <= down ? cutUp : cutDown) && !nearCell(x, z, gx, gz) : !lineHits(x, z, gx, gz, ringBox());
        if (clear)
        {
            wx = gx, wz = gz;
            return true;
        }
        auto way = movedOutline(side ? kWayOutside : -kWayInside);
        if (side)
            for (auto &c : way)
                c.first = std::clamp(c.first, -kWayMost, kWayMost), c.second = std::clamp(c.second, -kWayMost, kWayMost);
        if (turn == 0 || (turn > 0 ? down < 0.6f * up : up < 0.6f * down))
            turn = up <= down ? 1 : -1;
        if (cutUp)
            turn = -1;
        else if (cutDown)
            turn = 1;
        int k = (turn > 0 ? static_cast<int>(std::ceil(s)) : static_cast<int>(std::floor(s))) % n;
        const float dx = way[k].first - x, dz = way[k].second - z;
        if (dx * dx + dz * dz < kReached * kReached)
            k = (k + turn + n) % n;
        // by a corner, the place counted on the side round it: the corner of the way behind first
        else if (side ? nearCell(x, z, way[k].first, way[k].second) : lineHits(x, z, way[k].first, way[k].second, ringBox()))
            k = (k - turn + n) % n;
        wx = way[k].first, wz = way[k].second;
        return true;
    }
}

bool vendetta_cell::stripJoined(float ax, float az, float bx, float bz)
{
    return vendetta_cell_walls::g_outline.size() < 3 || vendetta_cell_walls::stripJoinedAt(ax, az, bx, bz);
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
        // just out through the broken doorway, still nearer the cell than a walker on the strip: out to the door's place
        // on the strip first (from the doorway's mouth every walk along the strip counted as against the mesh, and the
        // corner behind was taken: a few steps the wrong way, walked backward, then back; the user, 2026-12-13)
        if (mine == 1 && g_doorBroken && g_door >= 0 && outsideBy(x, z) < kWayClear)
        {
            const Piece &d = g_pieces[static_cast<size_t>(g_door)];
            const float outX = 0.5f * (d.ax + d.bx) + d.nx * kDoorOut, outZ = 0.5f * (d.az + d.bz) + d.nz * kDoorOut;
            if ((outX - x) * (outX - x) + (outZ - z) * (outZ - z) < 0.36f * g_doorWidth * g_doorWidth + kDoorOut * kDoorOut)
            {
                toX = outX, toZ = outZ;
                return CpuWay::Walk;
            }
        }
        return wayOnSide(mine, x, z, goalX, goalZ, turn, toX, toZ) ? CpuWay::Walk : CpuWay::Over;
    }
    if (g_door < 0)
        return CpuWay::Wait;
    // to the other side: by the door (its place in front of it on this side, then through)
    const Piece &d = g_pieces[static_cast<size_t>(g_door)];
    const float mx = 0.5f * (d.ax + d.bx), mz = 0.5f * (d.az + d.bz);
    const float inX = mx - d.nx * kDoorIn, inZ = mz - d.nz * kDoorIn, outX = mx + d.nx * kDoorOut, outZ = mz + d.nz * kDoorOut;
    const float hereX = mine ? outX : inX, hereZ = mine ? outZ : inZ, thereX = mine ? inX : outX, thereZ = mine ? inZ : outZ;
    const float fx = hereX - x, fz = hereZ - z;
    // the broken doorway: through it only from its middle part (nearer a post the post's corner holds a body, which then
    // walks into it on the spot: seen 2026-12-07 on six sides, 27 s 3.6 from a post); else to the place in front first
    // (once there, 4: the hips' sway standing at 2.5 crossed it back and forth, a step started and dropped every few
    // pictures waiting at the shut door; seen 2026-12-13)
    const float atDoorWithin = leg == 5 ? 4.0f : 2.5f;
    bool atDoor = fx * fx + fz * fz < atDoorWithin * atDoorWithin;
    if (g_doorBroken && inDoorway(x, z))
    {
        float u, v;
        doorPlace(x, z, u, v);
        const float lo = std::min(kFunnel + 1.0f, g_doorWidth * 0.5f), hi = std::max(g_doorWidth - kFunnel - 1.0f, lo);
        atDoor = atDoor || (u >= lo && u <= hi) || std::fabs(v) < 3.0f; // (in its mouth already: on through)
    }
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
        return wayOnSide(mine, x, z, hereX, hereZ, turn, toX, toZ) ? CpuWay::Walk : CpuWay::Over;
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

bool vendetta_cell::holeClimbPlace(float x, float z, float &gx, float &gz, float &nx, float &nz)
{
    using namespace vendetta_cell_walls;
    float best = 1e30f;
    for (const HoleEdge &e : g_holeEdges)
    {
        const float sx = e.bx - e.ax, sz = e.bz - e.az, len2 = sx * sx + sz * sz, len = std::sqrt(len2);
        if (len2 < 1e-6f)
            continue;
        // (a little further in than the climb down asks: the computer presses within 2 of it)
        const float keep = std::min(g_numbers.holeClear + 2.5f, 0.5f * len);
        const float u = std::clamp(((x - e.ax) * sx + (z - e.az) * sz) / len2 * len, keep, len - keep) / len;
        const float px = e.ax + sx * u + e.nx * 4.5f, pz = e.az + sz * u + e.nz * 4.5f; // where a walker is held
        const float d = (px - x) * (px - x) + (pz - z) * (pz - z);
        if (d < best)
            best = d, gx = px, gz = pz, nx = -e.nx, nz = -e.nz;
    }
    return best < 1e30f;
}

bool vendetta_cell::holeClimbDown(uint8_t *rdram, uint32_t fighter)
{
    using namespace vendetta_cell_walls;
    const uint32_t player = Ps2FastRead32(rdram, fighter + kPlayer) & 3u;
    if (!on(rdram) || !g_onRoof[player] || g_holeEdges.empty() || g_falls[player].on || g_falls[player].pending ||
        g_holeClimbs[player].on)
        return false;
    for (uint32_t clip : {kHoleDown, kHoleDangle, kHoleDrop, kHoleLand})
        if (!vendetta_animations_cageClip(clip))
            return false;
    // the hole's rim nearest the hips within cell.json's reach, the stick toward the hole (the way down: -the rim's
    // normal), where the whole body is along the hole (as the balance: kept from the rim's corners)
    const float hx = readFloat(rdram, fighter + kHips), hz = readFloat(rdram, fighter + kHips + 8u);
    const uint32_t held = Ps2FastRead32(rdram, fighter + kHeld) & 0xFu;
    float best = g_numbers.holeReach;
    const HoleEdge *found = nullptr;
    float fx = 0.0f, fz = 0.0f;
    for (const HoleEdge &e : g_holeEdges)
    {
        const float sx = e.bx - e.ax, sz = e.bz - e.az, len2 = sx * sx + sz * sz;
        if (len2 < 1e-6f || !(held & stickInto(e.nx, e.nz)))
            continue;
        const float t = ((hx - e.ax) * sx + (hz - e.az) * sz) / len2, len = std::sqrt(len2);
        if (t < 0.0f || t > 1.0f)
            continue;
        const float in = (e.ax - hx) * -e.nx + (e.az - hz) * -e.nz; // ahead to the rim along the way down
        if (in < -1.0f || in > best)
            continue;
        // only where it can go straight down: clear of the stretch's ends (a panel's corner or the beam between two
        // open panels: the body went down through it at a seam), cell.json's "the climb down through a hole: kept from
        // a stretch's ends"; nearer an end nothing happens (the user: "Why not only allow escaping in the correct area
        // so no glide": moved along to clear it, the body slid sideways)
        const float keep = std::min(g_numbers.holeClear, 0.5f * len);
        if (t * len < keep - 0.5f || t * len > len - keep + 0.5f)
            continue;
        best = in, found = &e;
        const float u = std::clamp(t * len, keep, len - keep) / len;
        fx = e.ax + sx * u, fz = e.az + sz * u;
    }
    if (!found)
        return false;
    HoleClimb &h = g_holeClimbs[player];
    h = HoleClimb();
    h.on = true, h.ex = fx, h.ez = fz, h.nx = -found->nx, h.nz = -found->nz;
    std::cerr << "[cell] hole: player " << player << " climbs down through the hole at (" << fx << ", " << fz
              << "), the way down " << h.nx << " " << h.nz << " (the hips " << best << " from the rim)" << std::endl;
    setState(rdram, fighter, kShakeState); // state 102 runs this picture: the crouch
    return true;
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
            if (!stripJoined(x, z, px, pz))
                break; // past a cut in the strip from (x, z): no walk there (six sides: the other half)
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
        float t = std::clamp(((x - p.first) * dx + (z - p.second) * dz) / (len * len), 0.2f, 0.8f);
        // never over the door (the door's frame stops a climber going lower there): the nearest place along the edge
        // clear of it
        auto overTheDoor = [&](float s) {
            if (g_door < 0)
                return false;
            float u, v;
            doorPlace(p.first + dx * s, p.second + dz * s, u, v);
            return u >= -kDoorBodyRoom - 2.0f && u <= g_doorWidth + kDoorBodyRoom + 2.0f && std::fabs(v) <= 10.0f;
        };
        if (overTheDoor(t))
        {
            float clear = -1.0f;
            for (float s = 0.2f; s <= 0.8f; s += 0.005f)
                if (!overTheDoor(s) && (clear < 0.0f || std::fabs(s - t) < std::fabs(clear - t)))
                    clear = s;
            if (clear < 0.0f)
                continue;
            t = clear;
        }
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
    g_trace = log && (*log == '2' || *log == '3');
    g_traceEvery = log && *log == '3' ? 10u : 1u;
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
