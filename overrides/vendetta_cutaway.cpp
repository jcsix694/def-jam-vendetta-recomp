// Def Jam Vendetta (USA, SLUS-20639) - the arena's own pieces hidden while they stand in the camera's way.
// Copied into ps2xRuntime/src/runner/ by tools/sync_generated.py; edit this file in the repo's overrides/ folder.
//
// The "nomercy" and "wk2" cameras stand further back and higher than the game's own, and every camera rises when someone
// is up on a cage or a cell: behind a wall, above a ceiling, up among the beams. The cameras stay where they are; the
// piece between the camera and the fight fades away and comes back when the camera is well past it. One rule, worked out
// from the arena's own triangles, the same for the game's arenas and a mod's (nothing about any one arena is in here):
//
// - At the arena's load its triangles are joined into surfaces: corners shared, facing within 35 degrees of the surface's
//   largest triangle (a wall, a ceiling); a small or a long thin joined body (a beam, a lamp) is one surface. What is
//   fixed to a surface (a railing on its balcony, a poster on a wall) is noted.
// - Every picture, lines from the camera to each fighter (feet to head, side to side) and to the ring's floor and edge: a
//   solid surface one of them goes through is in the way. A glow or a light's beam never starts it. What is fixed to a
//   surface in the way goes with it, if it is nearer the camera than the fighters.
// - Never in the way: anything lower than kLow, or around the ring (kAround) lower than kAroundTop. The ring, a cage, a
//   cell and the fighters aren't the arena's scenery at all. The shadow floor is never touched.
// - A hidden surface comes back when no line to the whole fight area, in a wider picture, touches it, and kHold s later
//   (so it doesn't blink while the fighters move about). Every change fades over kFade s; a cut of the camera is at once.
//
// When: the fight camera is the one in use (not the intros, the moves' close-ups, the victories), with the "wk2" style in
// every match, with the other styles in a cell match only. Outside a cell a light hanging over the ring is never in the
// way by itself (only with the ceiling or the beam it hangs on).
//
// In a cell match, whatever the camera: what hangs over the cell lower than two Large wrestlers standing one on the other on
// its roof (a lamp, a candle light, a bowl of fire, with its cord, its flame and its glow) is gone for the whole match, the
// intro too, and so is the beam that comes out of it: a see-through piece, or a card turned to the camera, whose top is in
// the light. What hangs higher stays with its beam, however far down that shines, hidden only while it is in the way.
//
// VENDETTA_CUTAWAY=0: off. VENDETTA_CUTAWAYLOG=1: the surfaces at each load, each change, and once a second the time it
// takes; =2: each surface hidden or back, with its box. VENDETTA_CUTAWAY_HALF=0.5: a hidden piece stays this far faded
// (tests: the fade itself looked at).
#include "vendetta_cutaway.h"

#include "ps2_runtime.h"
#include "ps2_runtime_macros.h"
#include "runtime/ps2_widescreen.h"
#include "vendetta_cage.h"
#include "vendetta_camera.h"
#include "vendetta_cell.h"
#include "vendetta_ring.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <unordered_map>

namespace vendetta_cutaway
{
    namespace
    {
        constexpr uint32_t kFighters = 0x22FE08u, kFighterStride = 0xCD8u;
        constexpr uint32_t kCamera = 0x22FD18u; // position x, y, z; direction x, y, z
        constexpr uint32_t kFov = 0x22B468u;    // degrees, up and down

        constexpr float kLow = 14.0f;                         // the floor, the barrier, the front row
        constexpr float kAround = 66.0f, kAroundTop = 45.0f;  // the ring and the ground a cell stands on
        constexpr float kSameWay = 0.819152f;                 // cos 35 degrees
        constexpr float kOneBodyLong = 30.0f, kOneBodyWide = 12.0f; // a body smaller than either is one surface
        constexpr float kFixed = 1.5f;                        // a corner this near a surface: fixed to it
        constexpr float kFixedMost = 60.0f;                   // a piece wider than this is never taken along
        constexpr int kFixedSteps = 4;                        // fixed to something fixed to something ...
        constexpr float kHold = 1.5f, kFade = 0.3f;
        constexpr float kCut = 25.0f;                         // the camera moved this far in one picture: a cut
        constexpr float kOverRing = 80.0f;                    // over the ring and the floor round it
        constexpr float kHangingMost = 40.0f;                 // a hanging light is at most this wide (a ceiling, a beam isn't)
        constexpr float kTwoLarge = 2.0f * 23.0f * 1.05f;     // two wrestlers of the Large size, standing

        struct V3
        {
            float x, y, z;
        };
        V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
        V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
        V3 operator*(V3 a, float k) { return {a.x * k, a.y * k, a.z * k}; }
        float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
        V3 cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
        float length(V3 a) { return std::sqrt(dot(a, a)); }
        float axis(const V3 &v, int k) { return k == 0 ? v.x : k == 1 ? v.y : v.z; }

        struct Tri
        {
            V3 a, b, c, normal; // unit normal (0: no area)
            V3 lo, hi;
            float area;
            bool solid;
        };

        struct Surface
        {
            std::vector<uint32_t> solid; // its solid triangles that can be in the way (some of it where it counts)
            std::vector<uint32_t> all;
            V3 lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f};
            std::vector<int32_t> carries; // what is fixed to it
            float middle = 0.0f;          // its second longest side
            bool low = false;             // all of it lower than kLow
            bool hanging = false;         // small, over the ring or the cell, off the ground: a light, its cord
            bool gone = false;            // a cell match's low light: not drawn all match
            // now
            bool wanted = false;
            float amount = 0.0f, clearFor = 0.0f;
        };

        std::vector<Tri> g_tris;
        std::vector<Surface> g_surfaces;
        bool g_any = false;

        bool g_cell = false;                   // the cell's low lights are taken out (worked out once a match)
        bool g_view = false;                   // the last picture was the fight camera's
        V3 g_eye{}, g_dir{0.0f, 0.0f, -1.0f};  // its camera
        float g_near = 0.0f;                   // how far the nearest fighter is along the view, and a little more
        std::chrono::steady_clock::time_point g_last;

        int logLevel()
        {
            static const int level = []() {
                const char *v = std::getenv("VENDETTA_CUTAWAYLOG");
                return v && *v ? std::atoi(v) : 0;
            }();
            return level;
        }

        // how far a hidden piece fades: all the way
        float furthest()
        {
            static const float value = []() {
                const char *v = std::getenv("VENDETTA_CUTAWAY_HALF");
                const float f = v && *v ? static_cast<float>(std::atof(v)) : 1.0f;
                return f > 0.0f && f < 1.0f ? f : 1.0f;
            }();
            return value;
        }

        float readF(const uint8_t *rdram, uint32_t address)
        {
            const uint32_t bits = Ps2FastRead32(rdram, address);
            float value;
            std::memcpy(&value, &bits, sizeof(value));
            return value;
        }

        // where the line from `from` (by `d`) meets a triangle: the share of the way, or -1
        float meet(const Tri &t, V3 from, V3 d)
        {
            const V3 e1 = t.b - t.a, e2 = t.c - t.a, p = cross(d, e2);
            const float det = dot(e1, p);
            if (std::fabs(det) < 1e-9f)
                return -1.0f;
            const float inv = 1.0f / det;
            const V3 s = from - t.a;
            const float u = dot(s, p) * inv;
            if (u < 0.0f || u > 1.0f)
                return -1.0f;
            const V3 q = cross(s, e1);
            const float v = dot(d, q) * inv;
            if (v < 0.0f || u + v > 1.0f)
                return -1.0f;
            return dot(e2, q) * inv;
        }

        bool lineMeetsBox(V3 from, V3 d, const Surface &s)
        {
            float t0 = 0.0f, t1 = 1.0f;
            for (int k = 0; k < 3; ++k)
            {
                const float o = axis(from, k), w = axis(d, k), lo = axis(s.lo, k) - 0.01f, hi = axis(s.hi, k) + 0.01f;
                if (std::fabs(w) < 1e-9f)
                {
                    if (o < lo || o > hi)
                        return false;
                    continue;
                }
                float a = (lo - o) / w, b = (hi - o) / w;
                if (a > b)
                    std::swap(a, b);
                t0 = std::max(t0, a), t1 = std::min(t1, b);
                if (t0 > t1)
                    return false;
            }
            return true;
        }

        // a place where nothing is ever in the way: low, or around the ring
        bool neverCounts(V3 at)
        {
            return at.y < kLow || (at.y < kAroundTop && std::fabs(at.x) < kAround && std::fabs(at.z) < kAround);
        }

        // the box the lines to these points lie in, against a surface's or a triangle's: a quick no
        template <class Boxed>
        bool boxesMeet(V3 lo, V3 hi, const Boxed &s)
        {
            return s.lo.x <= hi.x && s.hi.x >= lo.x && s.lo.y <= hi.y && s.hi.y >= lo.y && s.lo.z <= hi.z && s.hi.z >= lo.z;
        }

        // a solid triangle of the surface between the camera and one of the points, where it counts (lo, hi: the box all
        // the lines lie in)
        bool inTheWay(const Surface &s, V3 eye, const std::vector<V3> &points, V3 lo, V3 hi)
        {
            static std::vector<uint32_t> facing;
            facing.clear();
            for (uint32_t i : s.solid)
                if (boxesMeet(lo, hi, g_tris[i]))
                    facing.push_back(i);
            if (facing.empty())
                return false;
            for (const V3 &point : points)
            {
                const V3 d = point - eye;
                if (!lineMeetsBox(eye, d, s))
                    continue;
                for (uint32_t i : facing)
                {
                    const float t = meet(g_tris[i], eye, d);
                    if (t <= 0.0f || t >= 0.995f)
                        continue;
                    if (!neverCounts(eye + d * t))
                        return true;
                }
            }
            return false;
        }

        struct View
        {
            V3 eye, dir, right, up;
            float tanX, tanY;
            bool sees(V3 p, float margin) const
            {
                const V3 d = p - eye;
                const float z = dot(d, dir);
                return z > 1.0f && std::fabs(dot(d, right)) < z * tanX * margin && std::fabs(dot(d, up)) < z * tanY * margin;
            }
        };

        void boxOf(V3 eye, const std::vector<V3> &points, V3 &lo, V3 &hi)
        {
            lo = hi = eye;
            for (const V3 &p : points)
            {
                lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)};
                hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)};
            }
        }

        void showAll()
        {
            if (!g_any)
                return;
            g_any = false;
            for (Surface &s : g_surfaces)
            {
                s.amount = s.gone ? furthest() : 0.0f;
                s.clearFor = 0.0f, s.wanted = false;
                g_any = g_any || s.gone;
            }
        }

        // at a low light that is taken out (in its box, or right by it)
        bool inLowLight(const Surface &s, V3 p)
        {
            return s.gone && !s.solid.empty() && p.x > s.lo.x - 3.0f && p.x < s.hi.x + 3.0f && p.y > s.lo.y - 3.0f &&
                   p.y < s.hi.y + 3.0f && p.z > s.lo.z - 3.0f && p.z < s.hi.z + 3.0f;
        }

        // the middle of a surface's upper end (its corners in the top tenth of its height)
        V3 topOf(const Surface &s)
        {
            const float from = s.hi.y - 0.1f * (s.hi.y - s.lo.y) - 0.01f;
            V3 sum{0.0f, 0.0f, 0.0f};
            float n = 0.0f;
            for (uint32_t i : s.all)
                for (const V3 &v : {g_tris[i].a, g_tris[i].b, g_tris[i].c})
                    if (v.y >= from)
                        sum = sum + v, n += 1.0f;
            return n > 0.0f ? sum * (1.0f / n) : s.hi;
        }

        // A cell match: what hangs over the cell lower than two Large wrestlers on its roof, each with all it is made of
        // (what it is fixed to or is fixed to it, as long as that hangs too: its cord up to the ceiling, its glow)
        void takeLowLights()
        {
            float halfX = 0.0f, halfZ = 0.0f;
            for (const auto &[x, z] : vendetta_cell::outline(vendetta_ring::activeSides()))
                halfX = std::max(halfX, std::fabs(x)), halfZ = std::max(halfZ, std::fabs(z));
            const float line = vendetta_cell::roofHeight() + kTwoLarge;
            std::vector<std::vector<int32_t>> joined(g_surfaces.size());
            for (int32_t a = 0; a < static_cast<int32_t>(g_surfaces.size()); ++a)
                for (int32_t b : g_surfaces[a].carries)
                    joined[a].push_back(b), joined[b].push_back(a);
            std::vector<int32_t> todo;
            for (int32_t k = 0; k < static_cast<int32_t>(g_surfaces.size()); ++k)
            {
                Surface &s = g_surfaces[k];
                // 4: a light at the cell's edge counts
                if (s.hanging && !s.solid.empty() && s.lo.y < line && s.lo.x < halfX + 4.0f && s.hi.x > -halfX - 4.0f &&
                    s.lo.z < halfZ + 4.0f && s.hi.z > -halfZ - 4.0f)
                    s.gone = true, todo.push_back(k);
            }
            while (!todo.empty())
            {
                const int32_t k = todo.back();
                todo.pop_back();
                for (int32_t j : joined[k])
                    if (g_surfaces[j].hanging && !g_surfaces[j].gone)
                        g_surfaces[j].gone = true, todo.push_back(j);
            }
            // a light's beam: see-through, its top in the light, reaching down out of it
            for (Surface &beam : g_surfaces)
            {
                if (beam.gone || !beam.solid.empty())
                    continue;
                const V3 top = topOf(beam);
                beam.gone = std::any_of(g_surfaces.begin(), g_surfaces.end(), [&](const Surface &light)
                                        { return beam.lo.y < light.lo.y && inLowLight(light, top); });
            }
            uint32_t count = 0;
            for (Surface &s : g_surfaces)
                if (s.gone)
                {
                    ++count;
                    s.amount = furthest();
                    g_any = true;
                    if (logLevel() > 1)
                        std::cerr << "[cutaway] a low light: " << s.all.size() << " triangles, " << s.lo.x << " " << s.lo.y << " "
                                  << s.lo.z << " to " << s.hi.x << " " << s.hi.y << " " << s.hi.z << std::endl;
                }
            if (logLevel())
                std::cerr << "[cutaway] a cell match: " << count << " pieces hang over the cell lower than " << line
                          << ", gone all match" << std::endl;
        }

        // The fight camera made this picture's view: it ran since the last picture, or the view is still the one it left
        // (the pause menu holds it)
        bool fightView(V3 eye, V3 dir)
        {
            const bool ran = vendetta_camera::fightCameraRan();
            return ran || (g_view && length(eye - g_eye) < 1e-3f && length(dir - g_dir) < 1e-3f);
        }

        float distanceTo(const Tri &t, V3 p)
        {
            // the plane inside the triangle, else the nearest edge
            const V3 q = p - t.normal * dot(p - t.a, t.normal);
            const V3 corner[3] = {t.a, t.b, t.c};
            bool in = t.area > 0.0f;
            float best = 1e9f;
            for (int k = 0; k < 3; ++k)
            {
                const V3 a = corner[k], e = corner[(k + 1) % 3] - a;
                if (dot(cross(e, q - a), t.normal) < 0.0f)
                    in = false;
                const float u = std::clamp(dot(p - a, e) / std::max(dot(e, e), 1e-9f), 0.0f, 1.0f);
                best = std::min(best, length(p - (a + e * u)));
            }
            return in ? std::fabs(dot(p - t.a, t.normal)) : best;
        }
    }

    bool on()
    {
        static const bool value = []() {
            const char *v = std::getenv("VENDETTA_CUTAWAY");
            return !(v && *v == '0');
        }();
        return value;
    }

    void build(const std::vector<Triangle> &triangles, std::vector<int32_t> &surfaceOf)
    {
        const auto t0 = std::chrono::steady_clock::now();
        const size_t count = triangles.size();
        surfaceOf.assign(count, -1);
        g_surfaces.clear();
        g_tris.clear();
        g_tris.reserve(count);
        g_any = g_view = g_cell = false;
        for (const Triangle &t : triangles)
        {
            Tri o;
            o.a = {t.p[0][0], t.p[0][1], t.p[0][2]};
            o.b = {t.p[1][0], t.p[1][1], t.p[1][2]};
            o.c = {t.p[2][0], t.p[2][1], t.p[2][2]};
            const V3 n = cross(o.b - o.a, o.c - o.a);
            const float twice = length(n);
            o.area = twice * 0.5f;
            o.normal = twice > 1e-6f ? n * (1.0f / twice) : V3{0.0f, 0.0f, 0.0f};
            o.solid = t.solid;
            o.lo = {std::min({o.a.x, o.b.x, o.c.x}), std::min({o.a.y, o.b.y, o.c.y}), std::min({o.a.z, o.b.z, o.c.z})};
            o.hi = {std::max({o.a.x, o.b.x, o.c.x}), std::max({o.a.y, o.b.y, o.c.y}), std::max({o.a.z, o.b.z, o.c.z})};
            g_tris.push_back(o);
        }

        // the corners numbered by their place (within 0.05), and each corner's triangles
        struct Key
        {
            int64_t x, y, z;
            bool operator==(const Key &o) const { return x == o.x && y == o.y && z == o.z; }
        };
        struct Hash
        {
            size_t operator()(const Key &k) const
            {
                return static_cast<size_t>((k.x * 73856093) ^ (k.y * 19349663) ^ (k.z * 83492791));
            }
        };
        std::unordered_map<Key, uint32_t, Hash> numbers;
        std::vector<std::vector<uint32_t>> at;
        std::vector<std::array<uint32_t, 3>> corners(count);
        for (uint32_t i = 0; i < count; ++i)
        {
            const V3 p[3] = {g_tris[i].a, g_tris[i].b, g_tris[i].c};
            for (int k = 0; k < 3; ++k)
            {
                const Key key{std::llround(p[k].x / 0.05f), std::llround(p[k].y / 0.05f), std::llround(p[k].z / 0.05f)};
                const auto [found, added] = numbers.emplace(key, static_cast<uint32_t>(at.size()));
                if (added)
                    at.emplace_back();
                corners[i][k] = found->second;
                at[found->second].push_back(i);
            }
        }

        auto addTo = [&](Surface &s, uint32_t i, int32_t number) {
            surfaceOf[i] = number;
            s.all.push_back(i);
            const Tri &t = g_tris[i]; // around the ring is a box: a triangle with its corners in it lies in it
            const bool never = t.hi.y < kLow || (t.hi.y < kAroundTop && t.lo.x > -kAround && t.hi.x < kAround &&
                                                 t.lo.z > -kAround && t.hi.z < kAround);
            if (t.solid && t.area > 1e-6f && !never)
                s.solid.push_back(i);
            for (const V3 &p : {g_tris[i].a, g_tris[i].b, g_tris[i].c})
            {
                s.lo = {std::min(s.lo.x, p.x), std::min(s.lo.y, p.y), std::min(s.lo.z, p.z)};
                s.hi = {std::max(s.hi.x, p.x), std::max(s.hi.y, p.y), std::max(s.hi.z, p.z)};
            }
        };
        std::vector<char> seen(count, 0);
        std::vector<uint32_t> body, todo;
        for (uint32_t first = 0; first < count; ++first)
        {
            if (seen[first])
                continue;
            // a joined body
            body.clear();
            todo.assign(1, first);
            seen[first] = 1;
            V3 lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f};
            while (!todo.empty())
            {
                const uint32_t i = todo.back();
                todo.pop_back();
                body.push_back(i);
                for (const V3 &p : {g_tris[i].a, g_tris[i].b, g_tris[i].c})
                {
                    lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)};
                    hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)};
                }
                for (uint32_t corner : corners[i])
                    for (uint32_t j : at[corner])
                        if (!seen[j])
                        {
                            seen[j] = 1;
                            todo.push_back(j);
                        }
            }
            std::array<float, 3> side{hi.x - lo.x, hi.y - lo.y, hi.z - lo.z};
            std::sort(side.begin(), side.end());
            if (side[2] < kOneBodyLong || side[1] < kOneBodyWide)
            {
                const int32_t number = static_cast<int32_t>(g_surfaces.size());
                g_surfaces.emplace_back();
                for (uint32_t i : body)
                    addTo(g_surfaces.back(), i, number);
                continue;
            }
            // a large one: from its largest triangle on, what is joined and faces the same way
            std::sort(body.begin(), body.end(), [](uint32_t a, uint32_t b) {
                return g_tris[a].area != g_tris[b].area ? g_tris[a].area > g_tris[b].area : a < b;
            });
            for (uint32_t start : body)
            {
                if (surfaceOf[start] >= 0)
                    continue;
                const int32_t number = static_cast<int32_t>(g_surfaces.size());
                g_surfaces.emplace_back();
                const V3 way = g_tris[start].normal;
                addTo(g_surfaces.back(), start, number);
                todo.assign(1, start);
                while (!todo.empty())
                {
                    const uint32_t i = todo.back();
                    todo.pop_back();
                    for (uint32_t corner : corners[i])
                        for (uint32_t j : at[corner])
                            if (surfaceOf[j] < 0 && std::fabs(dot(g_tris[j].normal, way)) > kSameWay)
                            {
                                addTo(g_surfaces.back(), j, number);
                                todo.push_back(j);
                            }
                }
            }
        }

        // what is fixed to what: a corner of one within kFixed of the other's face
        for (Surface &s : g_surfaces)
        {
            std::array<float, 3> side{s.hi.x - s.lo.x, s.hi.y - s.lo.y, s.hi.z - s.lo.z};
            std::sort(side.begin(), side.end());
            s.middle = side[1];
            s.low = s.hi.y < kLow;
            s.hanging = s.lo.y >= kAroundTop && s.hi.x - s.lo.x <= kHangingMost && s.hi.z - s.lo.z <= kHangingMost &&
                        s.lo.x < kOverRing && s.hi.x > -kOverRing && s.lo.z < kOverRing && s.hi.z > -kOverRing;
        }
        for (int32_t b = 0; b < static_cast<int32_t>(g_surfaces.size()); ++b)
        {
            const Surface &piece = g_surfaces[b];
            if (piece.low || piece.middle >= kFixedMost)
                continue;
            std::vector<uint32_t> own;
            for (uint32_t i : piece.all)
                own.insert(own.end(), corners[i].begin(), corners[i].end());
            std::sort(own.begin(), own.end());
            own.erase(std::unique(own.begin(), own.end()), own.end());
            std::vector<V3> points;
            for (size_t k = 0, step = own.size() / 60u + 1u; k < own.size(); k += step)
            {
                const uint32_t i = at[own[k]].front();
                const int c = corners[i][0] == own[k] ? 0 : corners[i][1] == own[k] ? 1 : 2;
                points.push_back(c == 0 ? g_tris[i].a : c == 1 ? g_tris[i].b : g_tris[i].c);
            }
            const V3 room{kFixed, kFixed, kFixed};
            const V3 lo = piece.lo - room, hi = piece.hi + room;
            for (int32_t a = 0; a < static_cast<int32_t>(g_surfaces.size()); ++a)
            {
                Surface &holder = g_surfaces[a];
                if (a == b || holder.low || !boxesMeet(lo, hi, holder))
                    continue;
                bool fixed = false;
                for (size_t k = 0; k < holder.all.size() && !fixed; ++k)
                {
                    const Tri &t = g_tris[holder.all[k]];
                    if (t.area <= 1e-6f)
                        continue;
                    for (const V3 &p : points)
                        if (std::fabs(dot(p - t.a, t.normal)) < kFixed && distanceTo(t, p) < kFixed)
                        {
                            fixed = true;
                            break;
                        }
                }
                if (fixed)
                    holder.carries.push_back(b);
            }
        }
        if (logLevel())
            std::cerr << "[cutaway] the arena: " << count << " triangles, " << g_surfaces.size() << " surfaces, "
                      << std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count()
                      << " ms" << std::endl;
    }

    void update(uint8_t *rdram)
    {
        const auto now = std::chrono::steady_clock::now();
        const V3 eye{readF(rdram, kCamera), readF(rdram, kCamera + 4u), readF(rdram, kCamera + 8u)};
        V3 dir{readF(rdram, kCamera + 12u), readF(rdram, kCamera + 16u), readF(rdram, kCamera + 20u)};
        const bool fight = fightView(eye, dir);
        const bool cell = on() && !g_surfaces.empty() && vendetta_cell::cellMatch(rdram);
        if (cell != g_cell)
        {
            g_cell = cell;
            for (Surface &s : g_surfaces)
                s.gone = false;
            showAll();
            if (cell)
                takeLowLights();
        }
        const bool wanted = on() && !g_surfaces.empty() && fight && std::isfinite(eye.x + eye.y + eye.z) && length(dir) > 0.1f &&
                            (cell || vendetta_camera::style() == vendetta_camera::kWk2);
        std::vector<V3> fighters;
        if (wanted)
            for (uint32_t i = 0; i < 4u; ++i)
            {
                const uint32_t f = kFighters + i * kFighterStride;
                if (static_cast<int32_t>(Ps2FastRead32(rdram, f + 0x30u)) == -1 || (Ps2FastRead8(rdram, f + 0x5BBu) & 0x10u) != 0u ||
                    vendetta_cage::waitingOutside(rdram, f))
                    continue;
                const V3 hips{readF(rdram, f + 0x15Cu), readF(rdram, f + 0x160u), readF(rdram, f + 0x164u)};
                if (std::isfinite(hips.x + hips.y + hips.z))
                    fighters.push_back(hips);
            }
        if (fighters.empty())
        {
            showAll();
            g_view = fight;
            g_eye = eye, g_dir = dir;
            return;
        }
        const bool cut = !g_view || length(eye - g_eye) > kCut;
        const float passed = std::clamp(std::chrono::duration<float>(now - g_last).count(), 0.0f, 0.1f);
        g_view = true;
        g_eye = eye, g_dir = dir;
        g_last = now;

        View view;
        view.eye = eye;
        view.dir = dir * (1.0f / length(dir));
        view.right = cross(view.dir, {0.0f, 1.0f, 0.0f});
        const float across = length(view.right);
        view.right = across > 1e-4f ? view.right * (1.0f / across) : V3{1.0f, 0.0f, 0.0f};
        view.up = cross(view.right, view.dir);
        view.tanY = std::tan(std::clamp(readF(rdram, kFov), 5.0f, 120.0f) * 0.5f * 3.14159265f / 180.0f);
        const float shape = ps2_widescreen::targetAspect();
        view.tanX = view.tanY * (shape > 0.0f ? shape : 4.0f / 3.0f);

        // what must be seen: the fighters, the ring's floor and edge where the picture has them
        static std::vector<V3> points;
        points.clear();
        float top = -1e9f;
        g_near = 1e9f;
        for (const V3 &h : fighters)
        {
            top = std::max(top, h.y + 12.0f);
            g_near = std::min(g_near, dot(h - eye, view.dir) + 12.0f);
            for (const float up : {-10.0f, -6.0f, -2.0f, 2.0f, 6.0f, 11.0f})
                for (const float side : {-5.0f, 0.0f, 5.0f})
                    points.push_back(V3{h.x, h.y + up, h.z} + view.right * side);
        }
        for (int i = 0; i < 9; ++i)
            for (int j = 0; j < 9; ++j)
            {
                const V3 p{-56.0f + 14.0f * i, 12.0f, -56.0f + 14.0f * j};
                if (view.sees(p, 1.0f))
                    points.push_back(p);
            }
        V3 lo, hi;
        boxOf(eye, points, lo, hi);
        static std::vector<std::pair<int32_t, int>> todo;
        todo.clear();
        static std::vector<char> found;
        found.assign(g_surfaces.size(), 0);
        for (size_t k = 0; k < g_surfaces.size(); ++k)
        {
            const Surface &s = g_surfaces[k];
            if (!s.low && !s.gone && (cell || !s.hanging) && !s.solid.empty() && boxesMeet(lo, hi, s) && inTheWay(s, eye, points, lo, hi))
            {
                found[k] = 1;
                todo.emplace_back(static_cast<int32_t>(k), 0);
            }
        }
        // a hidden one stays while any line to the whole fight area touches it, the picture taken a quarter wider
        if (g_any)
        {
            static std::vector<V3> area;
            area.clear();
            for (int i = 0; i < 8; ++i)
                for (int j = 0; j < 8; ++j)
                    for (const float y : {2.0f, 30.0f, top})
                    {
                        const V3 p{-74.0f + 148.0f / 7.0f * i, y, -74.0f + 148.0f / 7.0f * j};
                        if ((y != 30.0f || top >= 40.0f) && view.sees(p, 1.25f))
                            area.push_back(p);
                    }
            V3 areaLo, areaHi;
            boxOf(eye, area, areaLo, areaHi);
            for (size_t k = 0; k < g_surfaces.size(); ++k)
            {
                const Surface &s = g_surfaces[k];
                if (s.wanted && !found[k] && !s.solid.empty() && boxesMeet(areaLo, areaHi, s) && inTheWay(s, eye, area, areaLo, areaHi))
                {
                    found[k] = 1;
                    todo.emplace_back(static_cast<int32_t>(k), 0);
                }
            }
        }
        // and what is fixed to them, nearer the camera than the fight
        while (!todo.empty())
        {
            const auto [k, step] = todo.back();
            todo.pop_back();
            if (step >= kFixedSteps)
                continue;
            for (int32_t j : g_surfaces[k].carries)
            {
                const Surface &s = g_surfaces[j];
                if (found[j] || dot((s.lo + s.hi) * 0.5f - eye, view.dir) >= g_near)
                    continue;
                found[j] = 1;
                todo.emplace_back(j, step + 1);
            }
        }

        uint32_t gone = 0, back = 0, hidden = 0;
        g_any = false;
        for (size_t k = 0; k < g_surfaces.size(); ++k)
        {
            Surface &s = g_surfaces[k];
            if (s.gone)
            {
                g_any = true;
                continue;
            }
            const bool before = s.wanted;
            if (found[k])
                s.wanted = true, s.clearFor = 0.0f;
            else if (s.wanted && (cut || (s.clearFor += passed) >= kHold))
                s.wanted = false;
            if (cut)
                s.amount = s.wanted ? furthest() : 0.0f;
            else
                s.amount = s.wanted ? std::min(furthest(), s.amount + passed / kFade) : std::max(0.0f, s.amount - passed / kFade);
            g_any = g_any || s.wanted || s.amount > 0.0f;
            hidden += s.wanted;
            if (s.wanted != before)
            {
                ++(s.wanted ? gone : back);
                if (logLevel() > 1)
                    std::cerr << "[cutaway] surface " << k << (s.wanted ? " hidden" : " back") << " (" << s.all.size()
                              << " triangles, " << s.lo.x << " " << s.lo.y << " " << s.lo.z << " to " << s.hi.x << " "
                              << s.hi.y << " " << s.hi.z << ")" << std::endl;
            }
        }
        if (logLevel())
        {
            static uint32_t pictures = 0;
            static float most = 0.0f, sum = 0.0f;
            static auto told = now;
            const float ms = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - now).count();
            most = std::max(most, ms), sum += ms, ++pictures;
            if (gone || back)
                std::cerr << "[cutaway] " << gone << " hidden, " << back << " back (" << hidden << " hidden now"
                          << (cut ? ", a cut" : "") << "), the camera at " << eye.x << " " << eye.y << " " << eye.z << std::endl;
            if (now - told >= std::chrono::seconds(1))
            {
                std::cerr << "[cutaway] " << hidden << " of " << g_surfaces.size() << " hidden; " << sum / pictures
                          << " ms a picture, the most " << most << std::endl;
                told = now, pictures = 0, most = sum = 0.0f;
            }
        }
    }

    float amount(int32_t surface)
    {
        return surface >= 0 && surface < static_cast<int32_t>(g_surfaces.size()) ? g_surfaces[surface].amount : 0.0f;
    }

    bool any() { return g_any; }

    bool atLowLight(float x, float y, float z)
    {
        return g_cell && std::any_of(g_surfaces.begin(), g_surfaces.end(),
                                     [&](const Surface &s) { return inLowLight(s, {x, y, z}); });
    }

    bool placeHidden(float x, float y, float z)
    {
        if (!g_any || y < kLow - 4.0f)
            return false;
        const V3 p{x, y, z};
        if (g_cell) // a low light's flame or flare: in it or at it, wherever the camera is
            for (const Surface &s : g_surfaces)
                if (s.gone && x > s.lo.x - 3.0f && x < s.hi.x + 3.0f && y > s.lo.y - 3.0f && y < s.hi.y + 3.0f &&
                    z > s.lo.z - 3.0f && z < s.hi.z + 3.0f)
                    return true;
        if (!g_view || dot(p - g_eye, g_dir) >= g_near)
            return false;
        for (const Surface &s : g_surfaces)
        {
            if (s.gone || s.amount < 0.5f || x < s.lo.x - 3.0f || x > s.hi.x + 3.0f || z < s.lo.z - 3.0f || z > s.hi.z + 3.0f ||
                y < s.lo.y - 3.0f || y > s.hi.y + 14.0f)
                continue;
            for (uint32_t i : s.all)
            {
                const float down = meet(g_tris[i], p + V3{0.0f, 3.0f, 0.0f}, {0.0f, -17.0f, 0.0f});
                if ((down > 0.0f && down <= 1.0f) || distanceTo(g_tris[i], p) < 3.0f)
                    return true;
            }
        }
        return false;
    }
}
