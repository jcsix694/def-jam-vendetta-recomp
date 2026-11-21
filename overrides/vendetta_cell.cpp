// Def Jam Vendetta (USA, SLUS-20639) - Hell in a Cell: the cell round the floor, its walls in the fight.
// Copied into ps2xRuntime/src/runner/ by tools/sync_generated.py; edit this file in the repo's overrides/ folder.
//
// A match is Hell in a Cell when its rule word carries kRuleCell (vendetta_cage.h; Battle's match set-up puts it there
// for Choose Match's HELL IN A CELL, a test match for "match type": "cell"). It is a normal match in every other way:
// fighters leave the ring to the floor as the game lets them (nothing of the cage's keep-inside code tests this bit).
// The cell stands on the floor round the ring: its sides at cell.json's "the cell's walls from the middle" (62), from
// the floor to "the cell's height" (72); on the six-sided ring six sides, the front and back at the same distance, the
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
// The door (not yet: stage 3 of the plan) will be the only way between the two sides. VENDETTA_CELLLOG=1: the cell's
// walls built, the lists given them, each fighter's side as it changes. VENDETTA_CELLTEST_PLACE=<player>:<x>,<z>,<facing>
// [;...] (tests): once a match, when the fight starts, those players put on the floor there (to start one outside).
#include "ps2_runtime.h"
#include "ps2_runtime_macros.h"
#include "vendetta_cage.h"
#include "vendetta_cell.h"
#include "vendetta_mods.h"
#include "vendetta_ring.h"
#include "vendetta_store.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <unordered_map>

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
    constexpr float kSticky = 6.0f; // within this of the cell's line a fighter keeps its side

    bool g_ok = false, g_log = false;
    Numbers g_numbers;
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
                 uint16_t flags, uint32_t more)
    {
        uint8_t *record = vendetta_store::host(at);
        std::memset(record, 0, kRecordBytes);
        for (int attempt = 0; attempt < 2; ++attempt)
        {
            const V c[4] = {{ax, g_numbers.height, az}, {bx, g_numbers.height, bz}, {bx, 0.0f, bz}, {ax, 0.0f, az}};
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
        g_firstInner = kRecords;
        g_firstOuter = kRecords + static_cast<uint32_t>(n) * kRecordBytes;
        for (size_t i = 0; i < n; ++i)
        {
            const auto &p = g_outline[i], &q = g_outline[(i + 1) % n];
            const float dx = q.first - p.first, dz = q.second - p.second, len = std::sqrt(dx * dx + dz * dz);
            // the outline goes anticlockwise round the middle: (dz, -dx) points out of it
            const float ox = dz / len, oz = -dx / len;
            const uint32_t inner = g_firstInner + static_cast<uint32_t>(i) * kRecordBytes;
            const uint32_t outer = g_firstOuter + static_cast<uint32_t>(i) * kRecordBytes;
            putFace(rdram, inner, p.first, p.second, q.first, q.second, -ox, -oz, static_cast<uint16_t>(kFirstNumber + i),
                    static_cast<uint16_t>(kind | stickInto(-ox, -oz)), more);
            putFace(rdram, outer, p.first, p.second, q.first, q.second, ox, oz, static_cast<uint16_t>(kFirstNumber + 20 + i),
                    static_cast<uint16_t>(kind | stickInto(ox, oz)), more);
            Ps2FastWrite32(rdram, inner + 0x48u, i + 1 < n ? inner + kRecordBytes : 0u);
            Ps2FastWrite32(rdram, outer + 0x48u, i + 1 < n ? outer + kRecordBytes : 0u);
        }
        g_end = g_firstOuter + static_cast<uint32_t>(n) * kRecordBytes;
        Ps2FastWrite32(rdram, kPairs, g_firstInner);
        Ps2FastWrite32(rdram, kPairs + 4u, g_firstInner + static_cast<uint32_t>(n - 1) * kRecordBytes);
        Ps2FastWrite32(rdram, kPairs + 8u, g_firstOuter);
        Ps2FastWrite32(rdram, kPairs + 12u, g_firstOuter + static_cast<uint32_t>(n - 1) * kRecordBytes);
        std::cerr << "[cell] Hell in a Cell: " << n << " sides at " << g_numbers.walls << " round the "
                  << (vendetta_ring::activeSides() > 0 ? "six-sided ring" : "square ring") << ", " << g_numbers.height
                  << " high" << std::endl;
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

    // the fighter's side this search: where it is, but kept within kSticky of the line
    int sideOf(uint8_t *rdram, uint32_t fighter)
    {
        const uint32_t player = Ps2FastRead32(rdram, fighter + kPlayer) & 3u;
        const float x = readFloat(rdram, fighter + kX), z = readFloat(rdram, fighter + kZ);
        const float by = outsideBy(x, z);
        int &side = g_side[player];
        const int now = by > 0.0f ? 1 : 0;
        if (side < 0 || (std::fabs(by) > kSticky && now != side))
        {
            if (g_log || side >= 0)
                std::cerr << "[cell] player " << player << (side < 0 ? " starts " : " found ") << (now ? "outside" : "inside")
                          << " the cell at (" << x << ", " << z << ")" << std::endl;
            side = now;
        }
        return side;
    }

    // VENDETTA_CELLTEST_PLACE (tests): a player put on the floor at the fight's start, standing, as the cage's door leaves
    // a fighter on the floor (the place, the height 0, the place flags the floor's)
    bool g_placed[4] = {};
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
            float x = 0.0f, z = 0.0f, facing = 0.0f;
            if (std::sscanf(at, "%u:%f,%f,%f", &who, &x, &z, &facing) >= 3 && who == player)
            {
                writeFloat(rdram, fighter + kX, x);
                writeFloat(rdram, fighter + kY, 0.0f);
                writeFloat(rdram, fighter + kZ, z);
                writeFloat(rdram, fighter + kFacing, facing);
                writeFloat(rdram, fighter + kClipFacing, facing);
                Ps2FastWrite16(rdram, fighter + kPlace, static_cast<uint16_t>(
                                                            (Ps2FastRead16(rdram, fighter + kPlace) & ~(kInRing | kOnApron)) | kOnFloor));
                g_side[player] = -1;
                std::cerr << "[cell] test: player " << player << " put on the floor at (" << x << ", " << z << ")" << std::endl;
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

    // cell.json, beside the cell's model
    void readFile()
    {
        g_numbers = Numbers{};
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
                               {"six sides, the side corners from the middle", &g_numbers.sixCorner, 42.0f, 76.0f}};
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
        std::cerr << "[cell] " << path.string() << ": walls " << g_numbers.walls << ", height " << g_numbers.height
                  << ", six sides' side corners " << g_numbers.sixCorner << std::endl;
    }
}

bool vendetta_cell::cellMatch(uint8_t *rdram)
{
    return (Ps2FastRead16(rdram, vendetta_cell_walls::kRuleWord) & vendetta_cage::kRuleCell) != 0u;
}

std::filesystem::path vendetta_cell::cellFolder() { return PS2Runtime::getIoPaths().elfDirectory / "standard" / "cell"; }

const vendetta_cell::Numbers &vendetta_cell::numbers() { return vendetta_cell_walls::g_numbers; }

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
    if (cellMatch(rdram))
        readFile();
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
        g_on = g_ok && cellMatch(rdram);
        if (g_on)
            build(rdram);
    }
    if (g_on)
        testPlace(rdram, fighter);
    if (!g_on || list == 0u || gameList - kGameFloorLists >= 0x40u)
        return list;
    return sideList(rdram, list, sideOf(rdram, fighter));
}

bool vendetta_cell::slanted(uint8_t *rdram, uint32_t wall)
{
    using namespace vendetta_cell_walls;
    return g_on && wall >= g_firstInner && wall < g_end && std::fabs(readFloat(rdram, wall + 0x30u)) > 0.01f &&
           std::fabs(readFloat(rdram, wall + 0x38u)) > 0.01f;
}

void installVendettaCell(PS2Runtime &runtime)
{
    (void)runtime;
    using namespace vendetta_cell_walls;
    const char *log = std::getenv("VENDETTA_CELLLOG");
    g_log = log && *log && *log != '0';
    g_ok = vendetta_store::fixed(kOffset, kAreaSize, "the cell's walls") == kArea;
    if (!g_ok)
        std::cerr << "[cell] no room for the cell's walls: a Hell in a Cell match has none" << std::endl;
}
