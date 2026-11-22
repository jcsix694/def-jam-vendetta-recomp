// Def Jam Vendetta (USA, SLUS-20639) - an arena's walls: arena.json's "walls" run in the fight.
// Copied into ps2xRuntime/src/runner/ by tools/sync_generated.py; edit this file in the repo's overrides/ folder.
//
// The game has one outside wall for every arena: four edge records (edges 30-33, at 0x29B5D0 back, 0x29B580 right,
// 0x29B530 front, 0x29B4E0 left, 77 from the middle, y 0-10.5, flags 0x81 / 0x82 / 0x84 / 0x88, permissions 0xA1) built
// once at start-up and found by the fight's two wall searches (the edge push FUN_0012acc8 and the probe FUN_0012b600)
// in the floor's lists, which hold them with the ring's outer side. An arena's "walls" gives its own:
//   "walls": { "outside": { "front": 77, "back": 77, "left": 77, "right": 77 }   (or { "corners": [[x, z], ...] }),
//              "extra": [ { "name": "WALL 1", "line": [[50, 72], [72, 50]] },
//                         { "name": "WALL 2", "corners": [[-68, -54], [-54, -54], [-54, -68], [-68, -68]] } ] }
// The outside walls are a rectangle (each side its own distance; front is +z, the fight camera's side) or a shape of 3 or
// more corners round the middle (each side a wall facing in; what knows only a rectangle gets the box round it). How near
// the ring a wall comes is the modder's: the game puts fighters down on the floor at 46.5 from the middle and, in two
// story fights, at 55 / 58 in front, and a wall nearer than that pushes them out from it the first picture; an extra wall is
// a line (built as a thin box, 2 x kLineHalf thick: a game wall stops a body from its front only, so a line is two faces
// back to back) or a closed shape of corners, each side a wall facing out. They are built at each match's start in the
// game's own record format, in the store's fixed area, and every list the two searches take that holds the game's
// outside wall gets them in its place (vendetta_ring.cpp's two hooks in the searches call floorList, after a ring
// shape's own lists and before a cage match's walls). Every record copies the game's outside wall's words (its kind
// 0x80: a runner whipped into it crashes, state 66; permissions 0xA1), an extra wall with its own direction bits (the
// stick directions that walk into it) and its own number (200 on: never one of the ropes' 1-4 or the ring's sides'
// 34-45, which the throws against an edge read).
//
// What holds the outside wall's place as a number, rather than finding it through the searches, follows the arena's:
//   FUN_0012b7a0  a dive's landing outside (the body kept off the ring's side and inside the wall on its quarter's two
//                 sides, without the searches): replaced by its port with the arena's numbers when they are moved
//                 (one register held 77 for x and z, so its numbers can't be patched apart)
//   FUN_00105c60  the move cameras' arc, from the fighter to the wall's two front corners: replaced the same way
//   FUN_00137b38  state 119, a tag partner's spots round the far corner on the wall's line: its four luis patched to
//                 read the numbers at kNumbers (config/patches.toml), the game's 77s there when the walls aren't moved
//   FUN_001039e0  the fight camera's limits (x 75, the view's floor z 100): vendetta_camera.cpp's port with the arena's
//   0x1055CC      the Blazin' taunt's close-up eye: vendetta_ring.cpp's hook asks pastOutside
// The computer opponent never reads the wall: it only finds out it is blocked. VENDETTA_WALLSLOG=1: the walls built at
// each match and the lists given them.
#include "ps2_runtime.h"
#include "ps2_runtime_macros.h"
#include "vendetta_mods.h"
#include "vendetta_ring.h"
#include "vendetta_store.h"
#include "vendetta_walls.h"
#include "vendetta_wallkeep.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <unordered_map>

namespace vendetta_walls
{
    namespace
    {
        // the store's fixed area: the numbers state 119 reads, the dive landing's push, the lists, the records
        constexpr uint32_t kOffset = 0x05420000u, kArea = 0x07420000u, kAreaSize = 0x10000u;
        constexpr uint32_t kNumbers = kArea;          // right, -left, front, -back (floats; the patched luis read them)
        constexpr uint32_t kPush = kArea + 0x40u;     // the dive landing's push {x, y, z}
        constexpr uint32_t kLists = kArea + 0x100u, kListBytes = 0x40u, kMaxLists = 56u;
        constexpr uint32_t kRecords = kArea + 0x1000u, kRecordBytes = 0x50u;
        constexpr uint32_t kMaxRecords = (kAreaSize - 0x1000u) / kRecordBytes;
        static_assert(kLists + kMaxLists * kListBytes <= kRecords, "the walls' lists past their records");

        // the game's outside wall: back (-z), right (+x), front (+z), left (-x)
        constexpr uint32_t kGameRecords[4] = {0x29B5D0u, 0x29B580u, 0x29B530u, 0x29B4E0u};
        constexpr uint32_t kAreaScale = 0x294A84u;  // the float (0.1) a wall's +0x3C is scaled by
        constexpr uint32_t kDiveLanding = 0x12B7A0u, kMoveCameraArc = 0x105C60u, kMoveBy = 0x13E130u;
        constexpr uint32_t kBodyPoints = 0x235DD0u; // the 9 body points the dive landing boxes
        constexpr uint32_t kPushScale = 0x294A28u;  // 0.2: the landing's push eased in
        constexpr uint32_t kFov = 0x22B468u;
        constexpr float kPi = 3.14159274f;
        constexpr float kLineHalf = 3.0f;           // a line wall's half thickness
        constexpr int kFirstNumber = 200;

        bool g_ok = false, g_log = false;
        Walls g_pending, g_walls;
        bool g_hasPending = false;
        bool g_on = false;    // this match has its own walls in the searches
        bool g_moved = false; // and its outside walls are not the game's 77
        uint32_t g_first = 0u, g_last = 0u, g_end = 0u;
        std::unordered_map<uint32_t, uint32_t> g_lists;
        uint32_t g_listsUsed = 0u;
        PS2Runtime::RecompiledFunction g_diveLanding = nullptr, g_moveCameraArc = nullptr, g_moveBy = nullptr;

        float readFloat(uint8_t *rdram, uint32_t address) { return std::bit_cast<float>(Ps2FastRead32(rdram, address)); }
        void writeFloat(uint8_t *rdram, uint32_t address, float value) { Ps2FastWrite32(rdram, address, std::bit_cast<uint32_t>(value)); }

        struct V
        {
            float x, y, z;
        };
        V sub(V a, V b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
        V cross(V a, V b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
        float length(V a) { return std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z); }

        // A wall's +0x30 normal and +0x3C size, as FUN_00130ba8 works them out
        void finish(uint8_t *rdram, uint8_t *record)
        {
            V c[4];
            std::memcpy(c, record, sizeof(c));
            V n = cross(sub(c[3], c[0]), sub(c[2], c[0]));
            const float size = length(n);
            if (size > 0.0f)
                n = {n.x / size, n.y / size, n.z / size};
            const float area = (length(cross(sub(c[1], c[0]), sub(c[2], c[0]))) + length(cross(sub(c[2], c[0]), sub(c[3], c[0])))) *
                               readFloat(rdram, kAreaScale);
            std::memcpy(record + 0x30u, &n, sizeof(n));
            std::memcpy(record + 0x3Cu, &area, sizeof(area));
        }

        // One wall from a to b between two heights, its front facing {fx, fz}: top(a), top(b), bottom(b), bottom(a)
        void putWall(uint8_t *rdram, uint32_t at, float ax, float az, float bx, float bz, float top, float bottom, float fx,
                     float fz, uint16_t number, uint16_t flags, uint32_t more)
        {
            uint8_t *record = vendetta_store::host(at);
            for (int attempt = 0; attempt < 2; ++attempt)
            {
                const V c[4] = {{ax, top, az}, {bx, top, bz}, {bx, bottom, bz}, {ax, bottom, az}};
                std::memcpy(record, c, sizeof(c));
                finish(rdram, record);
                V n;
                std::memcpy(&n, record + 0x30u, sizeof(n));
                if (n.x * fx + n.z * fz >= 0.0f)
                    break;
                std::swap(ax, bx);
                std::swap(az, bz);
            }
            const uint32_t next = 0u, tag = 0u;
            std::memcpy(record + 0x40u, &number, 2);
            std::memcpy(record + 0x42u, &flags, 2);
            std::memcpy(record + 0x44u, &more, 4);
            std::memcpy(record + 0x48u, &next, 4);
            std::memcpy(record + 0x4Cu, &tag, 4);
        }

        // The stick directions that walk into a wall whose front faces {fx, fz} (1 up -z, 2 right +x, 4 down +z, 8 left -x)
        uint16_t stickInto(float fx, float fz)
        {
            const float ix = -fx, iz = -fz, slant = 0.38f; // sin 22.5: a wall within it of an axis gets that axis's bit only
            uint16_t bits = 0u;
            if (iz < -slant)
                bits |= 1u;
            if (ix > slant)
                bits |= 2u;
            if (iz > slant)
                bits |= 4u;
            if (ix < -slant)
                bits |= 8u;
            if (bits == 0u) // (a probe never finds a wall with no bits)
                bits = std::fabs(ix) > std::fabs(iz) ? (ix > 0.0f ? 2u : 8u) : (iz > 0.0f ? 4u : 1u);
            return bits;
        }

        // A point inside a shape of corners (even-odd)
        bool insideShape(const std::vector<std::pair<float, float>> &pts, float x, float z)
        {
            bool hit = false;
            for (size_t i = 0, j = pts.size() - 1; i < pts.size(); j = i++)
                if ((pts[i].second > z) != (pts[j].second > z) &&
                    x < (pts[j].first - pts[i].first) * (z - pts[i].second) / (pts[j].second - pts[i].second) + pts[i].first)
                    hit = !hit;
            return hit;
        }

        bool crosses(std::pair<float, float> p1, std::pair<float, float> p2, std::pair<float, float> q1, std::pair<float, float> q2)
        {
            auto side = [](std::pair<float, float> a, std::pair<float, float> b, std::pair<float, float> c) {
                return (b.first - a.first) * (c.second - a.second) - (b.second - a.second) * (c.first - a.first);
            };
            const float d1 = side(q1, q2, p1), d2 = side(q1, q2, p2), d3 = side(p1, p2, q1), d4 = side(p1, p2, q2);
            return ((d1 > 0 && d2 < 0) || (d1 < 0 && d2 > 0)) && ((d3 > 0 && d4 < 0) || (d3 < 0 && d4 > 0));
        }

        // A shape of corners the outside walls can be: round the middle, no two sides crossing (how near the ring it comes
        // is the modder's choice)
        bool holdsRing(const std::vector<std::pair<float, float>> &pts)
        {
            if (!insideShape(pts, 0.0f, 0.0f))
                return false;
            const size_t n = pts.size();
            for (size_t i = 0; i < n; ++i)
            {
                const auto &a = pts[i], &b = pts[(i + 1) % n];
                for (size_t j = i + 2; j < n; ++j)
                    if (!(i == 0 && j == n - 1) && crosses(a, b, pts[j], pts[(j + 1) % n]))
                        return false;
            }
            return true;
        }

        // The box round a shape of corners: what knows only a rectangle (the camera, the move cameras, state 119) gets it
        void boxRound(Walls &w)
        {
            if (w.corners.empty())
                return;
            float minX = 1e9f, maxX = -1e9f, minZ = 1e9f, maxZ = -1e9f;
            for (const auto &p : w.corners)
            {
                minX = std::min(minX, p.first);
                maxX = std::max(maxX, p.first);
                minZ = std::min(minZ, p.second);
                maxZ = std::max(maxZ, p.second);
            }
            w.left = -minX;
            w.right = maxX;
            w.back = -minZ;
            w.front = maxZ;
        }

        // The game's outside wall's corners on the line of each of the rectangle's four sides
        void outsideCorners(const Walls &w, float out[4][4])
        {
            const float b = -w.back, f = w.front, l = -w.left, r = w.right;
            const float c[4][4] = {{l, b, r, b}, {r, b, r, f}, {r, f, l, f}, {l, f, l, b}}; // back, right, front, left
            std::memcpy(out, c, sizeof(c));
        }

        void build(uint8_t *rdram)
        {
            // the game's own outside wall's words: heights, number, kind, permissions
            const uint32_t game = kGameRecords[0];
            const float top = readFloat(rdram, game + 4u), bottom = readFloat(rdram, game + 0x1Cu);
            uint32_t at = kRecords;
            g_first = at;
            const uint16_t kind = static_cast<uint16_t>(Ps2FastRead16(rdram, game + 0x42u) & 0xFFF0u);
            const uint32_t more = Ps2FastRead32(rdram, game + 0x44u);
            if (g_walls.corners.empty())
            {
                float corners[4][4];
                outsideCorners(g_walls, corners);
                const float facing[4][2] = {{0.0f, 1.0f}, {-1.0f, 0.0f}, {0.0f, -1.0f}, {1.0f, 0.0f}};
                for (int side = 0; side < 4; ++side, at += kRecordBytes)
                    putWall(rdram, at, corners[side][0], corners[side][1], corners[side][2], corners[side][3], top, bottom, facing[side][0],
                            facing[side][1], Ps2FastRead16(rdram, kGameRecords[side] + 0x40u),
                            Ps2FastRead16(rdram, kGameRecords[side] + 0x42u), Ps2FastRead32(rdram, kGameRecords[side] + 0x44u));
            }
            else // a shape of corners: each side a wall facing in (numbered as the game's 30-33, then from 100)
            {
                const auto &pts = g_walls.corners;
                float area = 0.0f;
                for (size_t i = 0; i < pts.size(); ++i)
                    area += pts[i].first * pts[(i + 1) % pts.size()].second - pts[(i + 1) % pts.size()].first * pts[i].second;
                for (size_t i = 0; i < pts.size(); ++i, at += kRecordBytes)
                {
                    const auto &p = pts[i], &q = pts[(i + 1) % pts.size()];
                    const float dx = q.first - p.first, dz = q.second - p.second, n = std::sqrt(dx * dx + dz * dz);
                    const float fx = (area > 0.0f ? -dz : dz) / n, fz = (area > 0.0f ? dx : -dx) / n;
                    putWall(rdram, at, p.first, p.second, q.first, q.second, top, bottom, fx, fz,
                            static_cast<uint16_t>(i < 4u ? 30u + i : 100u + i), static_cast<uint16_t>(kind | stickInto(fx, fz)), more);
                }
            }
            int number = kFirstNumber;
            for (const Extra &e : g_walls.extras)
            {
                std::vector<std::pair<float, float>> pts = e.points;
                if (e.line) // two faces back to back, kLineHalf either side of the line
                {
                    const float dx = pts[1].first - pts[0].first, dz = pts[1].second - pts[0].second;
                    const float n = std::sqrt(dx * dx + dz * dz), nx = -dz / n * kLineHalf, nz = dx / n * kLineHalf;
                    pts = {{pts[0].first + nx, pts[0].second + nz}, {pts[1].first + nx, pts[1].second + nz},
                           {pts[1].first - nx, pts[1].second - nz}, {pts[0].first - nx, pts[0].second - nz}};
                }
                float area = 0.0f;
                for (size_t i = 0; i < pts.size(); ++i)
                {
                    const auto &p = pts[i], &q = pts[(i + 1) % pts.size()];
                    area += p.first * q.second - q.first * p.second;
                }
                for (size_t i = 0; i < pts.size() && (at - kRecords) / kRecordBytes < kMaxRecords; ++i, at += kRecordBytes)
                {
                    const auto &p = pts[i], &q = pts[(i + 1) % pts.size()];
                    const float dx = q.first - p.first, dz = q.second - p.second, n = std::sqrt(dx * dx + dz * dz);
                    // the front faces out of the shape (the side away from its inside)
                    const float fx = (area > 0.0f ? dz : -dz) / n, fz = (area > 0.0f ? -dx : dx) / n;
                    putWall(rdram, at, p.first, p.second, q.first, q.second, top, bottom, fx, fz, static_cast<uint16_t>(number++),
                            static_cast<uint16_t>(kind | stickInto(fx, fz)), more);
                }
            }
            g_end = at;
            g_last = at - kRecordBytes;
            for (uint32_t r = g_first; r < g_last; r += kRecordBytes)
                Ps2FastWrite32(rdram, r + 0x48u, r + kRecordBytes);
            if (g_log)
            {
                std::cerr << "[walls] outside: " << (g_walls.corners.empty() ? "" : std::to_string(g_walls.corners.size()) + " corners, the box round them ")
                          << "front " << g_walls.front << ", back " << g_walls.back << ", left " << g_walls.left
                          << ", right " << g_walls.right << "; " << g_walls.extras.size() << " extra walls, " << (g_end - g_first) / kRecordBytes
                          << " walls built" << std::endl;
                for (uint32_t r = g_first; r < g_end; r += kRecordBytes)
                    std::cerr << "[walls]   wall " << Ps2FastRead16(rdram, r + 0x40u) << " flags 0x" << std::hex << Ps2FastRead16(rdram, r + 0x42u)
                              << std::dec << " from (" << readFloat(rdram, r) << ", " << readFloat(rdram, r + 8u) << ") to (" << readFloat(rdram, r + 12u)
                              << ", " << readFloat(rdram, r + 20u) << ") facing (" << readFloat(rdram, r + 0x30u) << ", " << readFloat(rdram, r + 0x38u)
                              << ")" << std::endl;
            }
        }

        void writeNumbers(uint8_t *rdram)
        {
            const Walls &w = g_moved ? g_walls : Walls{};
            writeFloat(rdram, kNumbers, w.right);
            writeFloat(rdram, kNumbers + 4u, -w.left);
            writeFloat(rdram, kNumbers + 8u, w.front);
            writeFloat(rdram, kNumbers + 12u, -w.back);
        }

        // The game's angle wrap (FUN_0012f1c0)
        float wrapAngle(float a)
        {
            a = a - static_cast<float>(static_cast<int>(a / 360.0f)) * 360.0f;
            if (180.0f < a)
                a -= 360.0f;
            if (a < -180.0f)
                a += 360.0f;
            return a;
        }

        // The body's box kept inside a shape of corners: each side whose stretch the box is beside pushes it in along the
        // side's inward normal when the box reaches past the side's line (the box moved on for the next side); the push
        // replaces the ring's on an axis it moves, as the game's own wall numbers do
        void keepInsideShape(float xmin, float xmax, float zmin, float zmax, float &ox, float &oz)
        {
            const auto &pts = g_walls.corners;
            float area = 0.0f;
            for (size_t i = 0; i < pts.size(); ++i)
                area += pts[i].first * pts[(i + 1) % pts.size()].second - pts[(i + 1) % pts.size()].first * pts[i].second;
            float sx = 0.0f, sz = 0.0f;
            for (size_t i = 0; i < pts.size(); ++i)
            {
                const auto &a = pts[i], &b = pts[(i + 1) % pts.size()];
                const float dx = b.first - a.first, dz = b.second - a.second, len = std::sqrt(dx * dx + dz * dz);
                if (len <= 0.0f)
                    continue;
                const float tx = dx / len, tz = dz / len;
                const float nx = area > 0.0f ? -tz : tz, nz = area > 0.0f ? tx : -tx; // in
                // the box beside this side's stretch
                const float t0 = a.first * tx + a.second * tz, t1 = t0 + len;
                const float bt0 = std::min(xmin * tx, xmax * tx) + std::min(zmin * tz, zmax * tz);
                const float bt1 = std::max(xmin * tx, xmax * tx) + std::max(zmin * tz, zmax * tz);
                if (bt1 < t0 || bt0 > t1)
                    continue;
                const float line = nx * a.first + nz * a.second;
                const float least = nx * (nx > 0.0f ? xmin : xmax) + nz * (nz > 0.0f ? zmin : zmax);
                if (least < line)
                {
                    const float push = line - least;
                    sx += nx * push;
                    sz += nz * push;
                    xmin += nx * push;
                    xmax += nx * push;
                    zmin += nz * push;
                    zmax += nz * push;
                }
            }
            if (sx != 0.0f)
                ox = sx;
            if (sz != 0.0f)
                oz = sz;
        }

        // FUN_0012b7a0, a dive's landing outside, with the arena's outside walls (the game's own when they aren't moved).
        // The body's box (the hips +-4.5 and the 9 body points of 0x235DD0) is kept off the ring's side by the side its
        // middle is nearest (FUN_00130438) and inside the outside walls of its quarter (FUN_001304d0), the push eased in by
        // 0x294A28 and applied by FUN_0013e130, the one game routine called, as the last step.
        void diveLanding(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            if (!g_moved)
            {
                g_diveLanding(rdram, ctx, runtime);
                return;
            }
            const uint32_t fighter = getRegU32(ctx, 4);
            const float hx = readFloat(rdram, fighter + 0x15Cu), hz = readFloat(rdram, fighter + 0x164u);
            float xmin = hx - 4.5f, xmax = hx + 4.5f, zmin = hz - 4.5f, zmax = hz + 4.5f;
            for (uint32_t i = 0; i < 9u; ++i)
            {
                const int32_t index = static_cast<int32_t>(Ps2FastRead32(rdram, kBodyPoints + 4u * i));
                const uint32_t point = fighter + 0x150u + static_cast<uint32_t>(index * 12);
                const float x = readFloat(rdram, point), z = readFloat(rdram, point + 8u);
                xmin = std::min(xmin, x);
                xmax = std::max(xmax, x);
                zmin = std::min(zmin, z);
                zmax = std::max(zmax, z);
            }
            const float half = std::max((xmax - xmin) * 0.5f, (zmax - zmin) * 0.5f);
            const float cx = (xmin + xmax) * 0.5f, cz = (zmin + zmax) * 0.5f;
            float ox = 0.0f, oz = 0.0f;
            const float side = half + 41.0f;
            switch (vendetta_ring::nearestBand(cx, cz))
            {
            case 0: // back
                if (cx < side && -side < cx && -side < cz)
                    oz = -side - cz;
                break;
            case 1: // right
                if (cz < side && -side < cz && cx < side)
                    ox = side - cx;
                break;
            case 2: // front
                if (cx < side && -side < cx && cz < side)
                    oz = side - cz;
                break;
            default: // left
                if (cz < side && -side < cz && -side < cx)
                    ox = -side - cx;
                break;
            }
            if (!g_walls.corners.empty())
                keepInsideShape(xmin, xmax, zmin, zmax, ox, oz);
            const float right = g_walls.right, left = -g_walls.left, front = g_walls.front, back = -g_walls.back;
            const bool plusX = 0.0f <= cx;
            const bool plusZ = plusX ? 0.0f < cz : 0.0f <= cz;
            if (g_walls.corners.empty())
            {
                if (plusX && right < xmax)
                    ox = right - xmax;
                if (!plusX && xmin < left)
                    ox = left - xmin;
                if (plusZ && front < zmax)
                    oz = front - zmax;
                if (!plusZ && zmin < back)
                    oz = back - zmin;
            }
            if (ox == 0.0f && oz == 0.0f)
            {
                ctx->pc = getRegU32(ctx, 31);
                return;
            }
            const float ease = readFloat(rdram, kPushScale);
            writeFloat(rdram, kPush, ox * ease);
            writeFloat(rdram, kPush + 4u, 0.0f);
            writeFloat(rdram, kPush + 8u, oz * ease);
            SET_GPR_U32(ctx, 5, kPush);
            g_moveBy(rdram, ctx, runtime);
        }

        // FUN_00105c60(point, out): the arc the move cameras may turn in, from the point to the outside walls' two front
        // corners, widened by half the view + 10 (out[1] the left end, out[0] the right), with the arena's walls
        void moveCameraArc(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            if (!g_moved)
            {
                g_moveCameraArc(rdram, ctx, runtime);
                return;
            }
            const uint32_t point = getRegU32(ctx, 4), out = getRegU32(ctx, 5);
            const float wide = readFloat(rdram, kFov) * 0.5f + 10.0f;
            const float x = readFloat(rdram, point), z = readFloat(rdram, point + 8u);
            const float toLeft = std::atan2(-g_walls.left - x, g_walls.front - z) / kPi * 180.0f;
            const float toRight = std::atan2(g_walls.right - x, g_walls.front - z) / kPi * 180.0f;
            writeFloat(rdram, out + 4u, wrapAngle(toLeft - wide + 180.0f));
            writeFloat(rdram, out, wrapAngle(toRight + wide + 180.0f));
            ctx->pc = getRegU32(ctx, 31);
        }

        bool number(const vendetta_mods::Json *j, float &to)
        {
            if (!j || j->type != vendetta_mods::Json::Type::Number || !std::isfinite(j->number))
                return false;
            to = static_cast<float>(j->number);
            return true;
        }

        bool point(const vendetta_mods::Json &j, std::pair<float, float> &to)
        {
            return j.isArray() && j.items.size() == 2u && number(&j.items[0], to.first) && number(&j.items[1], to.second);
        }
    }

    bool parse(const vendetta_mods::Json &json, const std::string &what, Walls &out)
    {
        auto bad = [&](const std::string &why) {
            vendetta_mods::problem() << "[arenas] " << what << ": arena.json's \"walls\" " << why << ": the game's own walls" << std::endl;
            return false;
        };
        if (!json.isObject())
            return bad("is not a list of the walls");
        Walls w;
        const vendetta_mods::Json *outsideAt = json.find("outside");
        const vendetta_mods::Json *shape = outsideAt && outsideAt->isObject() ? outsideAt->find("corners") : nullptr;
        if (shape)
        {
            if (!shape->isArray() || shape->items.size() < 3u)
                return bad("has outside walls of corners with fewer than 3 corners");
            if (shape->items.size() > kMaxRecords / 2u)
                return bad("has more outside corners than this version builds");
            for (const vendetta_mods::Json &p : shape->items)
            {
                std::pair<float, float> at;
                if (!point(p, at))
                    return bad("has an outside corner that is not two numbers");
                w.corners.push_back(at);
            }
            if (!holdsRing(w.corners))
                return bad("has outside walls of corners that don't go round the middle, or whose sides cross");
            boxRound(w);
        }
        else if (const vendetta_mods::Json *outside = json.find("outside"))
        {
            if (!outside->isObject())
                return bad("has an \"outside\" that is not the four walls' distances");
            struct Side
            {
                const char *name;
                float *to;
            } sides[] = {{"front", &w.front}, {"back", &w.back}, {"left", &w.left}, {"right", &w.right}};
            for (const Side &s : sides)
            {
                if (!number(outside->find(s.name), *s.to))
                    return bad(std::string("has no number for the outside wall \"") + s.name + "\"");
                if (*s.to <= 0.0f) // (how near the ring is the modder's choice; a wall must stand off the middle)
                    return bad(std::string("has the ") + s.name + " outside wall at " + std::to_string(*s.to) + ", not off the middle");
            }
        }
        if (const vendetta_mods::Json *extra = json.find("extra"))
        {
            if (!extra->isArray())
                return bad("has an \"extra\" that is not a list of walls");
            size_t records = 4u;
            for (size_t i = 0; i < extra->items.size(); ++i)
            {
                const vendetta_mods::Json &e = extra->items[i];
                Extra x;
                x.name = "extra wall " + std::to_string(i + 1);
                if (const vendetta_mods::Json *name = e.isObject() ? e.find("name") : nullptr; name && name->isString())
                    x.name = name->text;
                const vendetta_mods::Json *line = e.isObject() ? e.find("line") : nullptr;
                const vendetta_mods::Json *corners = e.isObject() ? e.find("corners") : nullptr;
                const vendetta_mods::Json *pts = line ? line : corners;
                if (!pts || !pts->isArray())
                    return bad("has " + x.name + " with no \"line\" or \"corners\"");
                x.line = line != nullptr;
                for (const vendetta_mods::Json &p : pts->items)
                {
                    std::pair<float, float> at;
                    if (!point(p, at))
                        return bad("has " + x.name + " with a point that is not two numbers");
                    x.points.push_back(at);
                }
                if (x.line && (x.points.size() != 2u || (x.points[0] == x.points[1])))
                    return bad("has " + x.name + ", a line, without two different points");
                if (!x.line && x.points.size() < 3u)
                    return bad("has " + x.name + " with fewer than 3 corners");
                records += x.line ? 4u : x.points.size();
                w.extras.push_back(std::move(x));
            }
            records += w.corners.size();
            if (records > kMaxRecords)
                return bad("has more walls than this version builds (" + std::to_string(kMaxRecords) + " sides in all)");
        }
        out = std::move(w);
        return true;
    }

    void setArena(const Walls *walls)
    {
        g_hasPending = walls != nullptr;
        if (walls)
            g_pending = *walls;
    }

    void matchStart(uint8_t *rdram)
    {
        g_lists.clear();
        g_listsUsed = 0u;
        g_on = g_ok && g_hasPending;
        g_moved = false;
        if (g_on)
        {
            g_walls = g_pending;
            g_moved = !g_walls.corners.empty() || g_walls.front != kGameWall || g_walls.back != kGameWall || g_walls.left != kGameWall ||
                      g_walls.right != kGameWall;
            g_on = g_moved || !g_walls.extras.empty();
        }
        if (g_ok)
            writeNumbers(rdram);
        if (g_on)
            build(rdram);
    }

    uint32_t floorList(uint8_t *rdram, uint32_t list)
    {
        if (!g_on || list == 0u)
            return list;
        if (const auto found = g_lists.find(list); found != g_lists.end())
            return found->second;
        // the list's pairs, the game's outside wall's left out
        std::vector<uint32_t> pairs;
        bool hadWall = false;
        for (uint32_t p = list; pairs.size() < 12u; p += 4u)
        {
            const uint32_t pair = Ps2FastRead32(rdram, p);
            if (pair == 0u)
                break;
            const uint32_t first = Ps2FastRead32(rdram, pair);
            if (std::find(std::begin(kGameRecords), std::end(kGameRecords), first) != std::end(kGameRecords))
                hadWall = true;
            else
                pairs.push_back(pair);
        }
        uint32_t mapped = list;
        if (hadWall && g_listsUsed < kMaxLists)
        {
            mapped = kLists + g_listsUsed++ * kListBytes;
            const uint32_t pairAt = mapped + kListBytes - 8u; // the arena's walls' {first, last}, in the list's own slot
            uint32_t w = mapped;
            for (const uint32_t pair : pairs)
            {
                Ps2FastWrite32(rdram, w, pair);
                w += 4u;
            }
            Ps2FastWrite32(rdram, w, pairAt);
            Ps2FastWrite32(rdram, w + 4u, 0u);
            Ps2FastWrite32(rdram, pairAt, g_first);
            Ps2FastWrite32(rdram, pairAt + 4u, g_last);
            if (g_log)
                std::cerr << "[walls] the list at 0x" << std::hex << list << " given the arena's walls (0x" << mapped << ")" << std::dec
                          << std::endl;
        }
        g_lists[list] = mapped;
        return mapped;
    }

    bool slanted(uint8_t *rdram, uint32_t wall)
    {
        return g_on && wall >= g_first && wall < g_end && std::fabs(readFloat(rdram, wall + 0x30u)) > 0.01f &&
               std::fabs(readFloat(rdram, wall + 0x38u)) > 0.01f;
    }

    bool moved() { return g_moved; }

    bool pastOutside(float x, float z)
    {
        const Walls &w = g_moved ? g_walls : Walls{};
        if (!w.corners.empty())
            return !insideShape(w.corners, x, z);
        return x > w.right || x < -w.left || z > w.front || z < -w.back;
    }

    bool cameraLimits(float &left, float &right, float &front)
    {
        if (!g_moved)
            return false;
        // the game's own: the view's sides at 75 and its floor at 100 for the wall at 77
        left = -(g_walls.left - 2.0f);
        right = g_walls.right - 2.0f;
        front = g_walls.front + 23.0f;
        return true;
    }

    void install(PS2Runtime &runtime)
    {
        const char *log = std::getenv("VENDETTA_WALLSLOG");
        g_log = log && *log && *log != '0';
        g_ok = vendetta_store::fixed(kOffset, kAreaSize, "the arena's walls") == kArea;
        if (!g_ok)
        {
            std::cerr << "[walls] no room for the arena's walls: every arena has the game's" << std::endl;
            return;
        }
        uint8_t *numbers = vendetta_store::host(kNumbers); // the game's own until a match says otherwise
        const float game[4] = {kGameWall, -kGameWall, kGameWall, -kGameWall};
        std::memcpy(numbers, game, sizeof(game));
        g_moveBy = runtime.lookupFunction(kMoveBy);
        g_diveLanding = runtime.lookupFunction(kDiveLanding);
        g_moveCameraArc = runtime.lookupFunction(kMoveCameraArc);
        if (g_moveBy && g_diveLanding)
            runtime.replaceFunction(kDiveLanding, diveLanding);
        if (g_moveCameraArc)
            runtime.replaceFunction(kMoveCameraArc, moveCameraArc);
        if (!g_moveBy || !g_diveLanding || !g_moveCameraArc)
            std::cerr << "[walls] a routine isn't recompiled: dives and move cameras keep the game's wall at 77" << std::endl;
    }
}

void installVendettaWalls(PS2Runtime &runtime) { vendetta_walls::install(runtime); }

// vendetta_wallkeep.cpp, each picture while the fight runs, when this arena has walls of its own: every fighter kept
// inside the outside walls (only when they are moved: the game's own at 77 is the game's), outside each closed shape, and
// on its own side of each line: the side its hips were on when last held by the walls' own push (or first seen), so a
// move that carries it doesn't take it through
void vendetta_walls_keepWalls(uint8_t *rdram, std::vector<vendetta_wallkeep::Fighter> &out)
{
    using namespace vendetta_walls;
    static std::vector<int> lineSide[4]; // each fighter's side of each extra wall (+1 the left of its first to second point)
    const bool fighting = Ps2FastRead32(rdram, 0x22FBE4u) == 3u;
    if (!fighting || !g_on)
    {
        for (auto &sides : lineSide)
            sides.clear();
        return;
    }
    // the outside walls (kept inside) and each closed shape (kept outside), each as a whole
    std::vector<vendetta_wallkeep::Solid> shapes;
    if (g_moved)
        shapes.push_back({g_walls.corners.size() >= 3
                              ? g_walls.corners
                              : std::vector<std::pair<float, float>>{{g_walls.right, -g_walls.back}, {g_walls.right, g_walls.front},
                                                                     {-g_walls.left, g_walls.front}, {-g_walls.left, -g_walls.back}},
                          true, 1e9f, 4.0f});
    for (const Extra &e : g_walls.extras)
        if (!e.line && e.points.size() >= 3)
            shapes.push_back({e.points, false, 1e9f, 4.0f});
    for (uint32_t i = 0; i < 4u; ++i)
    {
        const uint32_t f = 0x22FE08u + 0xCD8u * i;
        if (Ps2FastRead32(rdram, f + 0x30u) == 0xFFFFFFFFu)
            continue;
        vendetta_wallkeep::Fighter kept{f, {}, shapes};
        const float hx = std::bit_cast<float>(Ps2FastRead32(rdram, f + 0x15Cu));
        const float hz = std::bit_cast<float>(Ps2FastRead32(rdram, f + 0x164u));
        const bool held = Ps2FastRead32(rdram, f + 0x764u) != 0u;
        std::vector<int> &sides = lineSide[i];
        sides.resize(g_walls.extras.size(), 0);
        for (size_t k = 0; k < g_walls.extras.size(); ++k)
        {
            const Extra &e = g_walls.extras[k];
            if (!e.line || e.points.size() < 2)
                continue;
            const auto &a = e.points[0], &b = e.points[1];
            const float dx = b.first - a.first, dz = b.second - a.second, len = std::max(std::sqrt(dx * dx + dz * dz), 1e-6f);
            const float d = ((hx - a.first) * -dz + (hz - a.second) * dx) / len; // on the left of a to b: positive
            if (sides[k] == 0 || (held && std::fabs(d) > 1.0f))
                sides[k] = d >= 0.0f ? 1 : -1;
            kept.walls.push_back({a.first, a.second, b.first, b.second, sides[k] * -dz / len, sides[k] * dx / len, 1e9f, 4.0f});
        }
        if (!kept.walls.empty() || !kept.solids.empty())
            out.push_back(std::move(kept));
    }
}
