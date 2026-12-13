// Def Jam Vendetta (USA, SLUS-20639) - the cage match's cage, drawn by our own code, as the user's blueprint and picture
// (the classic steel cage): it stands on the apron's outer edge from the apron up (only the ring's own posts reach the
// floor), each side (4 on the game's square, 6 on the six-sided ring) chain-link panels between upright tubes, a box
// truss of tubes round the top, a corner post at each corner, a framed door at one end of one side (only the look: the
// way out is over the top), no roof. Silver; while the fight is played and anyone in the match is inside it, the sides
// facing the camera fainter and the posts near the camera fading as the game's (eased in and out); with nobody in the
// match inside, and in the fly-in, the intros and the victories, all of it solid.
// Copied into ps2xRuntime/src/runner/ by tools/sync_generated.py; edit this file in the repo's overrides/ folder.
//
// When: each match picture, at the start of FUN_001a2cf8 (the ropes' spring, called right after the ring is drawn in
// every venue; vendetta_ring.cpp's hook calls drawCage): the arena, the crowd, the wrestlers and the ring are drawn,
// only the zoom trail and the HUD follow. The camera of the picture is the matrix FUN_001a2de8 (the ring's draw) is
// given in $a0 (the view 0x258000 times the projection 0x258040; vendetta_ring.cpp's hook calls ringDrawing).
// How: as the arena draw draws a post (vendetta_arenas.cpp drawPost, the game's FUN_001b3820): each polygon times the
// matrix, cut at the near limit, divided, cut to the screen, sent as a fan in one GIF packet of ours into the game's
// stream (submitChainGif, in order behind the game's own). Context 2 with the depth test on: the far sides behind the
// wrestlers and the ropes, the near sides over them. The mesh is a texture made here (no file, nothing from any game)
// as a host image of the graphics card renderer, larger than its GS size so paraLLEl-GS samples it with mipmaps and
// repeats it (no shimmer); the steel a second one. Without the graphics card renderer nothing is drawn.
// The pieces are a list (a polygon, its image, solid or see-through, its side) built once per match. A model can fill it:
// cage4.vcage (the square) / cage6.vcage (six sides) in the cage's folder (vendetta_cage::cageFolder: the standard cage
// the setup copies from standard\cage\), made from a Blender model
// (the polygons in the game's units, their texture places, the textures; the textures drawn at 4 times their size so
// paraLLEl-GS samples them with mipmaps). Without the file the cage built here is drawn.
// Hell in a Cell's cell (vendetta_cell.cpp) is drawn the same way from its own model, cell4.vcage / cell6.vcage in the
// cell's folder (no cell is built here: without its file nothing is drawn): each side at the cell's own distance (the
// six-sided cell's slanted sides nearer than its front and back), and its roof (the file's version 3 marks the roof's
// polygons), half see-through as a facing side while everyone in the match is inside the cell, solid once anyone is
// outside it or on the roof (a truss along a wall as see-through as its wall too). Someone on the roof is not inside.
#include "ps2_runtime.h"
#include "ps2_runtime_macros.h"
#include "runtime/gs/gs_gpu.h"
#include "vendetta_cage.h"
#include "vendetta_cage_file.h"
#include "vendetta_cell.h"
#include "vendetta_gsdraw.h"
#include "vendetta_ring.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace vendetta_cage_draw
{
    using vendetta_gsdraw::Packet;

    constexpr uint32_t kRuleWord = 0x2361CCu;
    constexpr uint32_t kArenaColour = 0x1430D60u; // the colour scale every scenery draw is given (floats, 1 = as is)
    constexpr uint32_t kCameraEye = 0x258090u;    // the fight camera's place (x, y, z)

    // the cage's places (the game's units: a wrestler about 22 tall, the mat and the apron at 10.5): its walls
    // (vendetta_cage.cpp) at 43; the frame's middle a little outside, so the posts clear the game's ring posts (to 42.7)
    constexpr float kFrame = 43.5f;
    constexpr float kBase = 10.5f;                   // the apron, where the cage stands
    // its top: cage.json's "the cage's height above the mat" up (the standard cage's 44, 2 wrestlers: the user's choice)
    float topOfCage() { return kBase + vendetta_cage::cageFile().numbers.height; }
    constexpr float kTrussDepth = 4.0f, kTrussHalf = 0.9f; // the top's box truss: 4 high, 1.8 across
    constexpr float kTube = 0.45f, kChord = 0.32f, kBrace = 0.18f, kCornerTube = 0.6f; // tubes' half thickness
    constexpr float kPanelWidth = 28.0f;             // about this wide between upright tubes
    constexpr float kTileUnits = 8.0f;               // the mesh texture repeats every 8 units (8 diamonds across)
    constexpr float kDoorWidth = 12.0f, kDoorHeight = 26.0f, kDoorFromCorner = 4.0f;
    constexpr int kNearAlpha = 0x40, kSolid = 0x80;  // a side facing the camera with someone inside: half as strong
    constexpr float kInsideNear = 8.0f;              // a wall fades as the camera comes this near it from inside
    constexpr float kFadeTime = 0.25f;               // seconds for a side to go see-through or solid again
    constexpr float kWallTrussIn = 3.0f; // a roof truss this near inside one wall all along hangs on that wall (the cell's rim is 2.74 wide)
    // the fighters' records (their body points from +0x150, 12 bytes each: 1 the hips); +0x30 the player (-1 none),
    // +0x5BB bit 0x10 out of the match, +0x5BC bit 2 in play (cleared for a team-mate over the top, waiting outside)
    constexpr uint32_t kFighters = 0x22FE08u, kFighterSize = 0xCD8u, kFighterCount = 0x29AB10u;
    constexpr uint32_t kPlayer = 0x30u, kOut = 0x5BBu, kPlay = 0x5BCu;
    constexpr uint8_t kOutOfMatch = 0x10u, kInPlay = 2u;
    // the match's phase (3 while the fight runs) and its flags (0x1000: the match decided)
    constexpr uint32_t kFightPhase = 0x22FBE4u, kMatchFlags = 0x22FDE4u, kDecided = 0x1000u;

    // the host images (ids 0x52000000 on: free) at their GS addresses; GS size 64 x 64, larger images: the HD path
    constexpr uint32_t kMeshImage = 0x52000001u, kSteelImage = 0x52000002u;
    constexpr uint32_t kMeshTbp = 0x2B00u, kSteelTbp = 0x2B40u;
    constexpr uint32_t kMeshSize = 512u, kSteelSize = 256u;

    enum class Kind { Steel, Mesh };

    struct Point
    {
        float x, y, z, s, t;
    };

    struct Piece
    {
        Point p[8];
        int n = 4;
        int image = 0;       // its picture, in g_images
        Kind kind = Kind::Steel;
        int side = -1;       // the side it belongs to; a corner post has two (faint only when both face the camera)
        int sideB = -1;
        float shade = 1.0f;  // a face's own light
        bool upright = false; // an upright tube: fades as the camera comes near it, as the game's ring posts
        bool door = false;    // part of the door's leaf: turned about the hinges as the door swings
        bool roof = false;    // part of a cell's roof: no side of its own, faded as the camera rises to it
        int8_t panel = -1;    // part of one of the roof's panels that break (the file's version 5): which, and at
        int8_t stage = 0;     // which stage it is drawn (0 whole, 1 and 2 damaged, 3 broken)
        bool broken = false;  // part of a cell's broken door: drawn instead of the leaf once the door is broken
        float cx = 0.0f, cz = 0.0f;
    };

    std::vector<Piece> g_pieces;
    int g_builtSides = -1;
    // how see-through each side is (0 solid .. 1 as see-through as a side gets), and how much of the fades near the camera
    // apply (0 none: nobody inside): eased toward what this picture wants, so a wall never snaps between the two
    float g_fade[16] = {}, g_insideFade = 0.0f, g_roofFade = 0.0f;
    bool g_fadeStarted = false;
    std::chrono::steady_clock::time_point g_fadeLast;
    int g_sides = 0;
    float g_normal[16][2] = {}, g_middle[16][2] = {};
    float g_plane = kFrame; // the walls' plane from the middle: the model's wires at cage.json's walls, our own cage's at kFrame
    float g_planeOf[16] = {}; // each side's own (a cage's all g_plane; the six-sided cell's slanted sides nearer)
    bool g_cell = false;      // the structure being drawn is a cell's (else a cage's)
    float g_roofTop = 0.0f;   // a cell's roof's height
    float g_matrix[16] = {};
    bool g_haveMatrix = false, g_imagesMade = false, g_toldMatch = false;
    // the last picture's camera, kept after the picture (g_matrix is let go once drawn) for the fight's own code, which
    // runs between pictures
    float g_camera[16] = {};
    bool g_haveCamera = false;
    PS2Runtime *g_runtime = nullptr;

    GSGpuRenderer *gpu() { return g_runtime ? g_runtime->gs().gpuRendererForSettings() : nullptr; }
    float readF(uint8_t *rdram, uint32_t a) { float f; std::memcpy(&f, rdram + (a & PS2_RAM_MASK), 4); return f; }
    bool cageMatch(uint8_t *rdram) { return (Ps2FastRead16(rdram, kRuleWord) & vendetta_cage::kRuleCage) != 0u; }
    // a cage or a cell stands in this match: something to draw
    bool drawnMatch(uint8_t *rdram) { return cageMatch(rdram) || vendetta_cell::cellMatch(rdram); }

    // ---- the two pictures, made once a run

    uint32_t rgba(int r, int g, int b, int a)
    {
        auto c = [](int v) { return static_cast<uint32_t>(std::clamp(v, 0, 255)); };
        return c(r) | c(g) << 8 | c(b) << 16 | c(a) << 24;
    }

    // chain-link: wires along both diagonals, 8 diamonds across, the GS's alpha (0x80 the wire, 0 a hole); the holes
    // keep the wire's colour so the mipmaps' averages stay silver
    std::vector<uint32_t> meshPixels()
    {
        const int n = static_cast<int>(kMeshSize), period = n / 8;
        const float half = 2.6f; // a wire's half width in pixels
        std::vector<uint32_t> out(static_cast<size_t>(n) * n);
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x)
            {
                auto distance = [&](int v) {
                    const int m = ((v % period) + period) % period;
                    return std::min(m, period - m) / 1.41421356f;
                };
                const float d = std::min(distance(x + y), distance(x - y));
                const float cover = std::clamp(half + 0.5f - d, 0.0f, 1.0f);
                const float light = 1.0f - std::min(d / half, 1.0f) * 0.35f; // brighter along the wire's middle
                out[static_cast<size_t>(y) * n + x] =
                    rgba(int(196 * light), int(200 * light), int(206 * light), int(0x80 * cover));
            }
        return out;
    }

    // brushed steel: silver with fine streaks along the length (t), solid
    std::vector<uint32_t> steelPixels()
    {
        const int n = static_cast<int>(kSteelSize);
        std::vector<uint32_t> out(static_cast<size_t>(n) * n);
        uint32_t seed = 0x2545F491u;
        std::vector<int> streak(n);
        for (int x = 0; x < n; ++x)
        {
            seed = seed * 1664525u + 1013904223u;
            streak[x] = static_cast<int>((seed >> 24) % 21u) - 10;
        }
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x)
            {
                const float across = std::sin(3.14159265f * (x + 0.5f) / n); // rounded: lighter in the middle
                const int v = int(150 + 55 * across) + streak[x];
                out[static_cast<size_t>(y) * n + x] = rgba(v, v + 3, v + 8, 0x80);
            }
        return out;
    }

    void makeImages(uint8_t *rdram)
    {
        (void)rdram;
        GSGpuRenderer *r = gpu();
        if (g_imagesMade || !r)
            return;
        r->setHostImage(kMeshImage, kMeshSize, kMeshSize, meshPixels());
        r->setHostImage(kSteelImage, kSteelSize, kSteelSize, steelPixels());
        g_imagesMade = true;
        // a register write the graphics card thread answers by making the queued images now, in the loading screen
        Packet packet;
        packet.ad(0x71u, 0x3FFFu);
        packet.end();
        g_runtime->memory().submitChainGif(reinterpret_cast<const uint8_t *>(packet.q.data()),
                                           static_cast<uint32_t>(packet.q.size() * 8u));
    }

    // ---- the pictures a cage is drawn with: the two made here, or a model's

    struct Image
    {
        uint32_t id = 0, tbp = 0;
        uint64_t tex0 = 0;
        bool seeThrough = false; // drawn without writing depth (a mesh, a truss)
    };

    // TEX0_2 for a picture of 2^tw x 2^th at the GS (the host image larger: the HD path), CT32, TCC, MODULATE
    uint64_t tex0(uint32_t tbp, uint32_t tw, uint32_t th)
    {
        const uint64_t tbw = std::max<uint32_t>(1u, (1u << tw) / 64u);
        return uint64_t(tbp) | (tbw << 14) | (uint64_t(tw) << 26) | (uint64_t(th) << 30) | (1ull << 34);
    }

    std::vector<Image> g_images;

    struct Model
    {
        bool ok = false;
        std::vector<Image> images;
        std::vector<Piece> pieces; // their sides set when the cage is built
        std::vector<std::vector<uint32_t>> pixels;
        std::vector<uint32_t> widths, heights;
        bool hasDoor = false;      // the file marks a door: its leaf's pieces, and on the floor plan the hinges' line
        float hinge[2] = {}, latch[2] = {}; // (x, z) and the leaf's other end when shut
        float doorTop = 0.0f;               // the leaf's highest point (a cell's doorway: the frame's top over it)
        int panels = 0;                     // the roof's panels that break, and each one's box (x, z) when whole
        float panelBox[8][4] = {};          // x from, to, z from, to
    };
    Model g_models[2];     // 0 the square, 1 six sides
    Model g_cellModels[2]; // a cell's: the same
    float g_doorOpen = 0.0f; // 0 shut .. 1 open: the leaf turned 90 degrees outward about its hinges
    bool g_doorToOpen = false;  // where it is swinging to, and how much a picture
    float g_doorStep = 1.0f / 30.0f;
    bool g_doorBroken = false; // a cell's door broken: its broken door drawn, the leaf not
    bool g_modelsRead = false, g_cellModelsRead = false, g_modelImagesMade = false, g_cellImagesMade = false;

    uint32_t log2of(uint32_t v)
    {
        uint32_t n = 0;
        while ((1u << n) < v && n < 10u)
            ++n;
        return n;
    }

    // a .vcage file: "VCAG", the version (1 to 3), the pictures {name[32], width, height, flags (1 see-through), RGBA
    // (alpha 0-128)}, the polygons {picture, n, n x (x, y, z, s, t)}; version 2 then has the door: how many of the
    // polygons are its leaf, their numbers, and the hinges' and the latch's (x, z); version 3 then the roof: how many of
    // the polygons are a cell's roof, their numbers; version 4 then the broken door: how many polygons, their numbers;
    // version 5 then the roof's panels that break: how many, then per panel its four stages (whole, damage 1, damage 2,
    // broken), each how many polygons and their numbers (a panel's polygons drawn only at the stage it is at)
    bool readModel(const std::filesystem::path &path, Model &m, uint32_t firstId)
    {
        std::ifstream in(path, std::ios::binary);
        if (!in)
            return false;
        auto u32 = [&]() {
            uint32_t v = 0;
            in.read(reinterpret_cast<char *>(&v), 4);
            return v;
        };
        char magic[4] = {};
        in.read(magic, 4);
        const uint32_t version = std::memcmp(magic, "VCAG", 4) == 0 ? u32() : 0u;
        if (version < 1u || version > 5u)
            return false;
        const uint32_t images = u32();
        if (images == 0u || images > 8u)
            return false;
        for (uint32_t i = 0; i < images; ++i)
        {
            char name[32];
            in.read(name, 32);
            const uint32_t w = u32(), h = u32(), flags = u32();
            if (w == 0u || h == 0u || w > 1024u || h > 1024u || (w & (w - 1u)) || (h & (h - 1u)))
                return false;
            std::vector<uint32_t> px(static_cast<size_t>(w) * h);
            in.read(reinterpret_cast<char *>(px.data()), static_cast<std::streamsize>(px.size() * 4u));
            Image im;
            im.id = firstId + i;
            im.tbp = 0x2B00u + 0x40u * i;
            im.tex0 = tex0(im.tbp, log2of(w), log2of(h));
            im.seeThrough = (flags & 1u) != 0u;
            m.images.push_back(im);
            m.pixels.push_back(std::move(px));
            m.widths.push_back(w);
            m.heights.push_back(h);
        }
        const uint32_t polys = u32();
        if (!in || polys > 100000u)
            return false;
        std::vector<uint32_t> pieceOf; // each piece's polygon
        for (uint32_t i = 0; i < polys; ++i)
        {
            const uint32_t image = u32(), n = u32();
            if (!in || image >= images || n < 3u || n > 64u)
                return false;
            std::vector<Point> loop(n);
            in.read(reinterpret_cast<char *>(loop.data()), static_cast<std::streamsize>(n * sizeof(Point)));
            // a fan of at most 8 points a piece
            for (uint32_t s = 1; s + 1 < n; s += 6)
            {
                Piece piece;
                piece.image = static_cast<int>(image);
                piece.kind = m.images[image].seeThrough ? Kind::Mesh : Kind::Steel;
                piece.p[0] = loop[0];
                piece.n = 1;
                for (uint32_t k = s; k < n && piece.n < 8; ++k)
                    piece.p[piece.n++] = loop[k];
                float x = 0.0f, z = 0.0f;
                for (int k = 0; k < piece.n; ++k)
                    x += piece.p[k].x, z += piece.p[k].z;
                piece.cx = x / piece.n, piece.cz = z / piece.n;
                m.pieces.push_back(piece);
                pieceOf.push_back(i);
                if (piece.n < 8)
                    break;
            }
        }
        if (version >= 2u && in)
        {
            const uint32_t count = u32();
            if (!in || count > polys)
                return false;
            std::vector<uint8_t> leaf(polys, 0);
            for (uint32_t i = 0; i < count; ++i)
                if (const uint32_t n = u32(); n < polys)
                    leaf[n] = 1;
            in.read(reinterpret_cast<char *>(m.hinge), 8);
            in.read(reinterpret_cast<char *>(m.latch), 8);
            m.hasDoor = static_cast<bool>(in) && count > 0u;
            if (m.hasDoor)
                for (size_t k = 0; k < m.pieces.size(); ++k)
                {
                    m.pieces[k].door = leaf[pieceOf[k]] != 0;
                    if (m.pieces[k].door)
                        for (int i = 0; i < m.pieces[k].n; ++i)
                            m.doorTop = std::max(m.doorTop, m.pieces[k].p[i].y);
                }
        }
        if (version >= 3u && in)
        {
            const uint32_t count = u32();
            if (!in || count > polys)
                return false;
            std::vector<uint8_t> roof(polys, 0);
            for (uint32_t i = 0; i < count; ++i)
                if (const uint32_t n = u32(); n < polys)
                    roof[n] = 1;
            for (size_t k = 0; k < m.pieces.size(); ++k)
                m.pieces[k].roof = roof[pieceOf[k]] != 0;
        }
        if (version >= 4u && in)
        {
            const uint32_t count = u32();
            if (!in || count > polys)
                return false;
            std::vector<uint8_t> broken(polys, 0);
            for (uint32_t i = 0; i < count; ++i)
                if (const uint32_t n = u32(); n < polys)
                    broken[n] = 1;
            for (size_t k = 0; k < m.pieces.size(); ++k)
                m.pieces[k].broken = broken[pieceOf[k]] != 0;
        }
        if (version >= 5u && in)
        {
            const uint32_t panels = u32();
            if (!in || panels > 8u)
                return false;
            std::vector<int8_t> panelOf(polys, -1), stageOf(polys, 0);
            for (uint32_t q = 0; q < panels; ++q)
                for (int8_t s = 0; s < 4; ++s)
                {
                    const uint32_t count = u32();
                    if (!in || count > polys)
                        return false;
                    for (uint32_t i = 0; i < count; ++i)
                        if (const uint32_t n = u32(); n < polys)
                            panelOf[n] = static_cast<int8_t>(q), stageOf[n] = s;
                }
            m.panels = static_cast<int>(panels);
            for (int q = 0; q < m.panels; ++q)
                m.panelBox[q][0] = m.panelBox[q][2] = 1e9f, m.panelBox[q][1] = m.panelBox[q][3] = -1e9f;
            for (size_t k = 0; k < m.pieces.size(); ++k)
            {
                Piece &piece = m.pieces[k];
                piece.panel = panelOf[pieceOf[k]], piece.stage = stageOf[pieceOf[k]];
                if (piece.panel >= 0 && piece.stage == 0)
                    for (int i = 0; i < piece.n; ++i)
                    {
                        float *b = m.panelBox[piece.panel];
                        b[0] = std::min(b[0], piece.p[i].x), b[1] = std::max(b[1], piece.p[i].x);
                        b[2] = std::min(b[2], piece.p[i].z), b[3] = std::max(b[3], piece.p[i].z);
                    }
            }
        }
        m.ok = static_cast<bool>(in);
        return m.ok;
    }

    // a cage's models (read once a run), or a cell's (read for every cell match, so a changed file is seen)
    void readModels(bool cell = false)
    {
        bool &read = cell ? g_cellModelsRead : g_modelsRead;
        if (read && !cell)
            return;
        read = true;
        const std::filesystem::path folder = cell ? vendetta_cell::cellFolder() : vendetta_cage::cageFolder();
        const char *cageNames[2] = {"cage4.vcage", "cage6.vcage"}, *cellNames[2] = {"cell4.vcage", "cell6.vcage"};
        for (int i = 0; i < 2; ++i)
        {
            Model &m = cell ? g_cellModels[i] : g_models[i];
            m = Model{};
            const std::filesystem::path path = folder / (cell ? cellNames[i] : cageNames[i]);
            if (readModel(path, m, (cell ? 0x52000030u : 0x52000010u) + 0x10u * i))
            {
                size_t roof = 0, broken = 0, staged = 0;
                for (const Piece &p : m.pieces)
                    roof += p.roof ? 1u : 0u, broken += p.broken ? 1u : 0u, staged += p.panel >= 0 ? 1u : 0u;
                std::cerr << (cell ? "[cell] the cell's" : "[cage] the cage's") << " model for " << (i ? "six sides" : "the square")
                          << ": " << m.images.size() << " pictures, " << m.pieces.size() << " pieces"
                          << (m.hasDoor ? ", a door" : ", no door marked")
                          << (cell ? ", " + std::to_string(roof) + " of the roof, " + std::to_string(broken) +
                                         " of the broken door, " + std::to_string(m.panels) + " panels that break (" +
                                         std::to_string(staged) + " pieces in their stages)"
                                   : std::string())
                          << " (" << path.string() << ")"
                          << std::endl;
            }
            else
            {
                m = Model{};
                if (cell)
                    std::cerr << "[cell] no cell model at " << path.string() << ": that ring's cell isn't drawn" << std::endl;
            }
        }
    }

    // the models' pictures at 4 times their size (the HD path: mipmaps, no shimmer), made once a run in a loading screen
    // a cage's once a run; a cell's for every cell match (its models read again)
    void makeModelImages(bool cell = false)
    {
        GSGpuRenderer *r = gpu();
        bool &made = cell ? g_cellImagesMade : g_modelImagesMade;
        if ((made && !cell) || !r)
            return;
        made = true;
        bool any = false;
        for (Model &m : cell ? g_cellModels : g_models)
            for (size_t i = 0; m.ok && i < m.images.size(); ++i)
            {
                const uint32_t w = m.widths[i], h = m.heights[i], k = 4u;
                std::vector<uint32_t> big(static_cast<size_t>(w) * k * h * k);
                for (uint32_t y = 0; y < h * k; ++y)
                    for (uint32_t x = 0; x < w * k; ++x)
                        big[static_cast<size_t>(y) * w * k + x] = m.pixels[i][static_cast<size_t>(y / k) * w + x / k];
                r->setHostImage(m.images[i].id, w * k, h * k, std::move(big));
                any = true;
            }
        if (any)
        {
            Packet packet;
            packet.ad(0x71u, 0x3FFFu); // the graphics card thread makes them now
            packet.end();
            g_runtime->memory().submitChainGif(reinterpret_cast<const uint8_t *>(packet.q.data()),
                                               static_cast<uint32_t>(packet.q.size() * 8u));
        }
    }

    // ---- the pieces, built for the ring's shape

    struct V3
    {
        float x, y, z;
    };
    V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
    V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
    V3 operator*(V3 a, float k) { return {a.x * k, a.y * k, a.z * k}; }
    float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
    V3 cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
    V3 unit(V3 a)
    {
        const float l = std::sqrt(dot(a, a));
        return l > 0.0f ? a * (1.0f / l) : a;
    }

    // a tube of square cross-section from a to b, `half` each way; `hint` the way one pair of its faces looks (the
    // side's outward normal, or the corner's), so each tube's faces line up with the cage
    void addTube(V3 a, V3 b, V3 hint, float half, int side, int sideB, bool caps = false)
    {
        const V3 d = unit(b - a);
        V3 u = hint - d * dot(hint, d);
        if (dot(u, u) < 1e-6f)
            u = {0.0f, 1.0f, 0.0f};
        u = unit(u);
        const V3 w = cross(d, u);
        const V3 c[4] = {(u + w) * half, (w - u) * half, (u * -1.0f - w) * half, (u - w) * half};
        const float along = std::sqrt(dot(b - a, b - a)) / kTileUnits;
        const V3 light = unit({0.3f, 1.0f, 0.5f});
        Piece f;
        f.kind = Kind::Steel;
        f.side = side;
        f.sideB = sideB;
        f.upright = std::fabs(d.y) > 0.9f;
        f.cx = (a.x + b.x) * 0.5f, f.cz = (a.z + b.z) * 0.5f;
        for (int i = 0; i < 4; ++i)
        {
            const V3 e0 = c[i], e1 = c[(i + 1) % 4];
            const V3 n = unit(e0 + e1);
            f.shade = 0.72f + 0.4f * std::max(0.0f, dot(n, light));
            const V3 p0 = a + e0, p1 = b + e0, p2 = b + e1, p3 = a + e1;
            f.p[0] = {p0.x, p0.y, p0.z, 0.0f, 0.0f};
            f.p[1] = {p1.x, p1.y, p1.z, 0.0f, along};
            f.p[2] = {p2.x, p2.y, p2.z, 0.25f, along};
            f.p[3] = {p3.x, p3.y, p3.z, 0.25f, 0.0f};
            g_pieces.push_back(f);
        }
        if (caps)
            for (const V3 &e : {a, b})
            {
                f.shade = 1.05f;
                for (int i = 0; i < 4; ++i)
                {
                    const V3 q = e + c[i];
                    f.p[i] = {q.x, q.y, q.z, i == 1 || i == 2 ? 0.25f : 0.0f, i >= 2 ? 0.25f : 0.0f};
                }
                g_pieces.push_back(f);
            }
    }

    // a cell: its model's pieces, each given the cell's side it faces (no cell is built here)
    void buildCell(int ringSides)
    {
        const auto outline = vendetta_cell::outline(ringSides);
        g_sides = static_cast<int>(std::min<size_t>(outline.size(), 16u));
        for (int k = 0; k < g_sides; ++k)
        {
            const auto &p = outline[k], &q = outline[(k + 1) % g_sides];
            const float dx = q.first - p.first, dz = q.second - p.second, len = std::sqrt(dx * dx + dz * dz);
            g_normal[k][0] = dz / len, g_normal[k][1] = -dx / len; // anticlockwise: out of the cell
            g_planeOf[k] = p.first * g_normal[k][0] + p.second * g_normal[k][1];
            g_middle[k][0] = (p.first + q.first) * 0.5f, g_middle[k][1] = (p.second + q.second) * 0.5f;
        }
        g_plane = vendetta_cell::numbers().walls;
        g_roofTop = vendetta_cell::numbers().height;
        const Model &model = g_cellModels[ringSides == 6 ? 1 : 0];
        if (!model.ok)
        {
            std::cerr << "[cell] no model for this ring's cell: nothing drawn" << std::endl;
            return;
        }
        g_images = model.images;
        g_pieces = model.pieces;
        for (Piece &p : g_pieces)
        {
            if (p.roof)
            {
                p.side = p.sideB = -1;
                // a truss hanging along the inside of one wall (upright, every corner within kWallTrussIn of that wall):
                // that wall's side too, so it fades with the wall it hangs on (the rest of the roof is always solid).
                // Upright = not flat: the truss's thin pole along its top is a strip of its own, 0.45 tall
                float yLo = 1e9f, yHi = -1e9f;
                for (int i = 0; i < p.n; ++i)
                    yLo = std::min(yLo, p.p[i].y), yHi = std::max(yHi, p.p[i].y);
                if (yHi - yLo > 0.1f)
                    for (int k = 0; k < g_sides && p.side < 0; ++k)
                    {
                        bool along = true;
                        for (int i = 0; i < p.n && along; ++i)
                        {
                            const float by = p.p[i].x * g_normal[k][0] + p.p[i].z * g_normal[k][1] - g_planeOf[k];
                            along = by > -kWallTrussIn && by < 0.5f;
                        }
                        if (along)
                            p.side = k;
                    }
                continue;
            }
            int best = 0, second = 1;
            float by[16];
            for (int k = 0; k < g_sides; ++k)
                by[k] = p.cx * g_normal[k][0] + p.cz * g_normal[k][1] - g_planeOf[k];
            for (int k = 0; k < g_sides; ++k)
                if (by[k] > by[best])
                    best = k;
            second = best == 0 ? 1 : 0;
            for (int k = 0; k < g_sides; ++k)
                if (k != best && by[k] > by[second])
                    second = k;
            p.side = best;
            p.sideB = by[best] - by[second] < 2.0f ? second : -1;
            // a post's face (narrow across the floor, tall): fades as the camera comes near it, as the game's ring posts
            float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f};
            for (int i = 0; i < p.n; ++i)
                for (int a = 0; a < 3; ++a)
                {
                    const float v = a == 0 ? p.p[i].x : a == 1 ? p.p[i].y : p.p[i].z;
                    lo[a] = std::min(lo[a], v), hi[a] = std::max(hi[a], v);
                }
            p.upright = std::hypot(hi[0] - lo[0], hi[2] - lo[2]) < 3.0f && hi[1] - lo[1] > 10.0f;
        }
        const auto wallTrusses = std::count_if(g_pieces.begin(), g_pieces.end(), [](const Piece &p) { return p.roof && p.side >= 0; });
        std::cerr << "[cell] the cell drawn from its model: " << g_sides << " sides, " << g_pieces.size() << " pieces, "
                  << wallTrusses << " trusses along its walls" << std::endl;
    }

    void build()
    {
        g_pieces.clear();
        g_plane = kFrame;
        const int ringSides = vendetta_ring::activeSides();
        g_sides = ringSides > 0 ? ringSides : 4;
        g_builtSides = ringSides;
        if (g_cell)
        {
            buildCell(ringSides);
            return;
        }
        const float firstAngle = ringSides > 0 ? 90.0f : 135.0f, pi = 3.14159265358979f;
        const float toCorner = 1.0f / std::cos(pi / g_sides);
        auto corner = [&](int k, float d, float y) {
            const float rad = (firstAngle - 360.0f * k / g_sides) * pi / 180.0f;
            return V3{std::sin(rad) * d * toCorner, y, std::cos(rad) * d * toCorner};
        };
        int doorSide = 0;
        for (int k = 0; k < g_sides; ++k)
        {
            const float rad = (firstAngle - 360.0f * (k + 0.5f) / g_sides) * pi / 180.0f;
            g_normal[k][0] = std::sin(rad), g_normal[k][1] = std::cos(rad);
            g_middle[k][0] = g_normal[k][0] * kFrame, g_middle[k][1] = g_normal[k][1] * kFrame;
            if (-g_normal[k][1] > -g_normal[doorSide][1])
                doorSide = k; // the side most toward -z: across the ring from where the fight camera starts
        }
        const Model &model = g_models[g_sides == 6 ? 1 : 0];
        if (model.ok && (g_sides == 4 || g_sides == 6))
        {
            // the model's pieces, each given the side it faces (a corner's piece both of its sides)
            g_images = model.images;
            g_pieces = model.pieces;
            for (Piece &p : g_pieces)
            {
                int best = 0, second = 1;
                float dots[16];
                for (int k = 0; k < g_sides; ++k)
                    dots[k] = p.cx * g_normal[k][0] + p.cz * g_normal[k][1];
                for (int k = 0; k < g_sides; ++k)
                    if (dots[k] > dots[best])
                        best = k;
                second = best == 0 ? 1 : 0;
                for (int k = 0; k < g_sides; ++k)
                    if (k != best && dots[k] > dots[second])
                        second = k;
                p.side = best;
                p.sideB = dots[best] - dots[second] < 2.0f ? second : -1;
            }
            g_plane = vendetta_cage::cageFile().numbers.walls;
            std::fill(std::begin(g_planeOf), std::end(g_planeOf), g_plane);
            std::cerr << "[cage] the cage drawn from its model: " << g_sides << " sides, " << g_pieces.size() << " pieces"
                      << std::endl;
            return;
        }
        std::fill(std::begin(g_planeOf), std::end(g_planeOf), g_plane);
        g_images = {{kSteelImage, kSteelTbp, tex0(kSteelTbp, 6, 6), false}, {kMeshImage, kMeshTbp, tex0(kMeshTbp, 6, 6), true}};
        const float meshTop = topOfCage() - kTrussDepth;
        for (int k = 0; k < g_sides; ++k)
        {
            const V3 out = {g_normal[k][0], 0.0f, g_normal[k][1]};
            const V3 a = corner(k, kFrame, kBase), b = corner(k + 1, kFrame, kBase);
            const V3 span = b - a;
            const float length = std::sqrt(dot(span, span));
            const V3 along = span * (1.0f / length);
            auto at = [&](float x, float y, float o) { return a + along * x + V3{0.0f, y - kBase, 0.0f} + out * o; };
            // the mesh: post to post, from the apron to the truss (seen from both faces)
            Piece m;
            m.kind = Kind::Mesh;
            m.image = 1;
            m.side = k;
            m.p[0] = {a.x, kBase, a.z, 0.0f, 0.0f};
            m.p[1] = {b.x, kBase, b.z, length / kTileUnits, 0.0f};
            m.p[2] = {b.x, meshTop, b.z, length / kTileUnits, (meshTop - kBase) / kTileUnits};
            m.p[3] = {a.x, meshTop, a.z, 0.0f, (meshTop - kBase) / kTileUnits};
            g_pieces.push_back(m);
            // the base on the apron, and the upright tubes between the panels
            addTube(at(0.0f, kBase + kTube, 0.0f), at(length, kBase + kTube, 0.0f), out, kTube, k, -1);
            const int panels = std::max(1, static_cast<int>(std::lround(length / kPanelWidth)));
            for (int i = 1; i < panels; ++i)
                addTube(at(length * i / panels, kBase, 0.0f), at(length * i / panels, meshTop, 0.0f), out, kTube, k, -1);
            // the truss: a top and a bottom tube on its outer and inner faces, zig-zag braces between them on each face,
            // cross tubes at the panels' uprights and the ends
            const float low = meshTop + kChord, high = topOfCage() - kChord;
            for (const float face : {kTrussHalf, -kTrussHalf})
            {
                addTube(at(0.0f, high, face), at(length, high, face), out, kChord, k, -1);
                addTube(at(0.0f, low, face), at(length, low, face), out, kChord, k, -1);
                const int braces = std::max(2, static_cast<int>(std::lround(length / 4.5f)));
                for (int j = 0; j < braces; ++j)
                {
                    const float x0 = length * j / braces, x1 = length * (j + 1) / braces;
                    if (j % 2 == 0)
                        addTube(at(x0, low, face), at(x1, high, face), out, kBrace, k, -1);
                    else
                        addTube(at(x0, high, face), at(x1, low, face), out, kBrace, k, -1);
                }
            }
            for (int i = 0; i <= panels; ++i)
                for (const float y : {low, high})
                    addTube(at(length * i / panels, y, -kTrussHalf), at(length * i / panels, y, kTrussHalf), along, kChord, k, -1);
            if (k == doorSide)
            {
                // the door: a framed panel at one end of the side, from the apron up (only the look), with its handle
                const float x0 = kDoorFromCorner, x1 = kDoorFromCorner + kDoorWidth, yTop = kBase + kDoorHeight;
                const float o = 0.25f; // a little outside the mesh
                addTube(at(x0, kBase, o), at(x0, yTop, o), out, kTube, k, -1, true);
                addTube(at(x1, kBase, o), at(x1, yTop, o), out, kTube, k, -1, true);
                addTube(at(x0, yTop, o), at(x1, yTop, o), out, kTube, k, -1);
                addTube(at(x0, kBase + kTube, o), at(x1, kBase + kTube, o), out, kTube, k, -1);
                addTube(at(x0, kBase + kDoorHeight * 0.5f, o), at(x1, kBase + kDoorHeight * 0.5f, o), out, kBrace, k, -1);
                addTube(at(x1 - 2.6f, kBase + kDoorHeight * 0.5f, o + 0.9f), at(x1 - 1.2f, kBase + kDoorHeight * 0.5f, o + 0.9f),
                        out, 0.25f, k, -1, true);
            }
        }
        for (int k = 0; k < g_sides; ++k)
        {
            // a post at each corner, from the apron to the top of the truss, turned to the corner
            const V3 c0 = corner(k, kFrame, kBase), c1 = corner(k, kFrame, topOfCage() + 0.6f);
            addTube(c0, c1, unit({c0.x, 0.0f, c0.z}), kCornerTube, (k + g_sides - 1) % g_sides, k, true);
        }
        std::cerr << "[cage] the cage drawn: " << g_sides << " sides, " << g_pieces.size() << " pieces, the door on side "
                  << doorSide << std::endl;
    }

    // ---- one polygon into the packet, as the post draw does it

    struct Lane
    {
        float f[12]; // s t q 0 | r g b a | x y z w
    };

    float eeDiv(float a, float b) { return b == 0.0f ? std::copysign(INFINITY, a * 0.0f) : a / b; }
    uint32_t toUnsigned(float v)
    {
        if (!(v >= 1.0f))
            return 0u;
        if (v >= 4294967296.0f)
            return 0xFFFFFFFFu;
        return static_cast<uint32_t>(v);
    }

    int clip(const Lane *in, int n, Lane *out, int lane, float plane, bool keepBelow)
    {
        int m = 0;
        for (int i = 0; i < n; ++i)
        {
            const Lane &cur = in[i], &next = in[(i + 1) % n];
            const bool curIn = keepBelow ? cur.f[lane] < plane : plane < cur.f[lane];
            const bool nextIn = keepBelow ? next.f[lane] < plane : plane < next.f[lane];
            if (curIn)
            {
                out[m++] = cur;
                if (nextIn)
                    continue;
            }
            else if (!nextIn)
                continue;
            const float t = eeDiv(plane - cur.f[lane], next.f[lane] - cur.f[lane]);
            Lane &v = out[m++];
            for (int k = 0; k < 12; ++k)
                v.f[k] = cur.f[k] + (next.f[k] - cur.f[k]) * t;
        }
        return m;
    }

    uint32_t g_polygons = 0;
    float g_arenaColour[2][3] = {{128.0f, 128.0f, 128.0f}, {128.0f, 128.0f, 128.0f}}; // the cage's, the cell's (setArenaColours)

    void sendPiece(Packet &packet, const Piece &piece, const float colour[3], int alpha)
    {
        Lane one[24], two[24];
        for (int i = 0; i < piece.n; ++i)
        {
            const Point &p = piece.p[i];
            float c[4];
            for (int j = 0; j < 4; ++j)
                c[j] = ((p.x * g_matrix[j] + p.y * g_matrix[4 + j]) + p.z * g_matrix[8 + j]) + g_matrix[12 + j];
            Lane &l = one[i];
            l.f[0] = p.s, l.f[1] = p.t, l.f[2] = 1.0f, l.f[3] = 0.0f;
            l.f[4] = colour[0] * piece.shade, l.f[5] = colour[1] * piece.shade, l.f[6] = colour[2] * piece.shade;
            l.f[7] = static_cast<float>(alpha);
            std::copy(c, c + 4, l.f + 8);
        }
        int n = clip(one, piece.n, two, 10, 1048574.0f, true); // the near limit, z not yet divided
        for (int i = 0; i < n; ++i)
        {
            Lane &p = two[i];
            const float w = p.f[11];
            p.f[0] = eeDiv(p.f[0], w), p.f[1] = eeDiv(p.f[1], w), p.f[2] = eeDiv(p.f[2], w);
            p.f[8] = eeDiv(p.f[8], w), p.f[9] = eeDiv(p.f[9], w);
        }
        if (n)
            n = clip(two, n, one, 9, 1936.0f, false);
        if (n)
            n = clip(one, n, two, 9, 2160.0f, true);
        if (n)
            n = clip(two, n, one, 8, 1792.0f, false);
        if (n)
            n = clip(one, n, two, 8, 2304.0f, true);
        if (n < 3)
            return;
        // a fan: PRIM 0x25D (fan, Gouraud, textured, blended, context 2), PACKED, ST / RGBAQ / XYZF2
        packet.tag(uint64_t(n) | (uint64_t(0x312EC000u) << 32), 0x412ull);
        for (int i = 0; i < n; ++i)
        {
            const Lane &p = two[i];
            uint32_t s, t, q;
            std::memcpy(&s, &p.f[0], 4);
            std::memcpy(&t, &p.f[1], 4);
            std::memcpy(&q, &p.f[2], 4);
            packet.add(uint64_t(s) | (uint64_t(t) << 32), uint64_t(q));
            packet.add(uint64_t(std::min(toUnsigned(p.f[4]), 255u)) | (uint64_t(std::min(toUnsigned(p.f[5]), 255u)) << 32),
                       uint64_t(std::min(toUnsigned(p.f[6]), 255u)) | (uint64_t(std::min(toUnsigned(p.f[7]), 128u)) << 32));
            packet.add(uint64_t(toUnsigned(p.f[8] * 16.0f)) | (uint64_t(toUnsigned(p.f[9] * 16.0f)) << 32),
                       uint64_t(toUnsigned(p.f[10]) << 4));
        }
        ++g_polygons;
    }

    // ---- long triangles cut before they go to the GS
    // The GS is given each corner's depth as the distance itself (Z = 2^20 - 128 x distance, not divided) and spreads it
    // evenly across the triangle on the screen. The true distance is not even across the screen (1 / distance is), so
    // inside a triangle the depth comes out too far, never too near: the more so the more its far corner is further
    // than its near one. A long strip lying on the floor (the cell's and the cage's bottom bar, 30 to 40 long) then
    // loses to the floor from some angles, a wedge of it missing from a post. So a triangle on the screen is halved at
    // its longest side while that side is longer than max(kCutShort, kCutShare x its nearest corner's distance): near
    // the camera into pieces 8 long, further away longer, in proportion. A piece that needs none is sent as it was.
    // Everything this draw sends comes through here (a model's pieces, the door turned, the roof's shadow layer, which
    // is so cut as the roof under it is).
    constexpr float kCutShort = 8.0f, kCutShare = 0.15f, kCutClose = 2.0f;
    constexpr int kCutMost = 256; // the most pieces one triangle becomes

    struct Corner
    {
        Point at;
        float x, y, w; // in clip space: x and y not divided, the distance
    };

    Corner cornerOf(const Point &p)
    {
        float c[4];
        for (int j = 0; j < 4; ++j)
            c[j] = ((p.x * g_matrix[j] + p.y * g_matrix[4 + j]) + p.z * g_matrix[8 + j]) + g_matrix[12 + j];
        return {p, c[0], c[1], c[3]};
    }

    // longer than its distance allows, and on the screen (a triangle with all its corners past one of the screen's
    // sides, or behind the camera, is sent whole: the clip takes it away; in clip space, so a corner behind the camera
    // counts right)
    bool tooLong(const Corner &a, const Corner &b, const Corner &c)
    {
        // VENDETTA_CUTLONG=0: no cutting (a comparison)
        static const bool cutOn = !(std::getenv("VENDETTA_CUTLONG") && *std::getenv("VENDETTA_CUTLONG") == '0');
        if (!cutOn)
            return false;
        const Corner *const t[3] = {&a, &b, &c};
        bool left = true, right = true, above = true, below = true, behind = true;
        for (const Corner *k : t)
        {
            behind = behind && k->w < kCutClose;
            left = left && k->x < 1792.0f * k->w, right = right && k->x > 2304.0f * k->w;
            above = above && k->y < 1936.0f * k->w, below = below && k->y > 2160.0f * k->w;
        }
        if (behind || left || right || above || below)
            return false;
        auto length = [](const Point &p, const Point &q) {
            const float dx = q.x - p.x, dy = q.y - p.y, dz = q.z - p.z;
            return std::sqrt(dx * dx + dy * dy + dz * dz);
        };
        const float longest = std::max({length(a.at, b.at), length(b.at, c.at), length(c.at, a.at)});
        const float nearest = std::max(std::min({a.w, b.w, c.w}), kCutClose);
        return longest > std::max(kCutShort, kCutShare * nearest);
    }

    uint32_t g_cutPieces = 0; // the triangles cut this picture made (the first picture's line, VENDETTA_CUTLOG)

    void polygon(Packet &packet, const Piece &piece, const float colour[3], int alpha)
    {
        Corner corners[8];
        for (int i = 0; i < piece.n; ++i)
            corners[i] = cornerOf(piece.p[i]);
        bool any = false;
        for (int i = 1; i + 1 < piece.n && !any; ++i)
            any = tooLong(corners[0], corners[i], corners[i + 1]);
        if (!any)
        {
            sendPiece(packet, piece, colour, alpha);
            return;
        }
        Piece one = piece;
        one.n = 3;
        auto send = [&](const Point &a, const Point &b, const Point &c) {
            one.p[0] = a, one.p[1] = b, one.p[2] = c;
            sendPiece(packet, one, colour, alpha);
        };
        auto middle = [](const Point &p, const Point &q) {
            return Point{(p.x + q.x) * 0.5f, (p.y + q.y) * 0.5f, (p.z + q.z) * 0.5f, (p.s + q.s) * 0.5f, (p.t + q.t) * 0.5f};
        };
        std::vector<std::array<Corner, 3>> todo;
        for (int i = 1; i + 1 < piece.n; ++i)
        {
            todo.assign(1, {corners[0], corners[i], corners[i + 1]});
            int made = 0;
            while (!todo.empty())
            {
                const std::array<Corner, 3> t = todo.back();
                todo.pop_back();
                if (made + static_cast<int>(todo.size()) + 1 >= kCutMost || !tooLong(t[0], t[1], t[2]))
                {
                    send(t[0].at, t[1].at, t[2].at);
                    ++made;
                    continue;
                }
                // halved at its longest side, the corners kept in their turn (the face's winding as it was)
                float side[3];
                for (int k = 0; k < 3; ++k)
                {
                    const Point &p = t[k].at, &q = t[(k + 1) % 3].at;
                    side[k] = (q.x - p.x) * (q.x - p.x) + (q.y - p.y) * (q.y - p.y) + (q.z - p.z) * (q.z - p.z);
                }
                const int k = side[0] >= side[1] && side[0] >= side[2] ? 0 : side[1] >= side[2] ? 1 : 2;
                const Corner &a = t[k], &b = t[(k + 1) % 3], &c = t[(k + 2) % 3];
                const Corner m = cornerOf(middle(a.at, b.at));
                todo.push_back({a, m, c});
                todo.push_back({m, b, c});
            }
            g_cutPieces += static_cast<uint32_t>(made);
        }
    }

    // A fighter on the cell's roof casts its shadow there (the user's choice: across the whole top, as the floor's). The
    // silhouettes kept from the game's shadow pass (vendetta_cell::roofSilhouettes: triangles in the shadow picture's
    // pixels, this picture's box) are filled into a 256 x 256 mask (2 x 2 samples a pixel: alpha 0 to 128), a host image
    // of the graphics card renderer made again each picture (bound at the shadow picture's address, 0x2C00, for this
    // draw only: the picture there itself is a render target, which the super-sampling renderer samples from its own
    // copy, not from what is sent into its memory), then laid over the roof's outline just above its top as the floor
    // lays the game's: colour 0, alpha 48, (Cs - Cd) x As + Cd, clamped both ways, linear, a place's spot in the picture the world
    // times the shadow camera 0x2580A0 times the box's projection 0x2580E0 (FUN_001a2930 leaves it so). Not written to
    // depth; under the fighters (drawn before), over the roof.
    constexpr float kRoofShadowLift = 0.25f; // over the roof's top (its joints 0.2 over the height)
    constexpr uint32_t kShadowCamera = 0x2580A0u, kShadowBox = 0x2580E0u, kShadowPictureTbp = 0x2C00u;
    constexpr int kMask = 256;
    constexpr uint32_t kRoofShadowImage = 0x52000060u; // after the cage's (0x52000010 on) and the cell's (0x52000030 on)
    void roofShadow(uint8_t *rdram, Packet &packet)
    {
        // VENDETTA_CELLTEST_ROOFSHADOW (tests): =full the whole mask red, over the whole roof (the layer and the image);
        // =red the shadows themselves red and strong (where they fall); in either, with VENDETTA_CELLLOG the first mask is saved
        // as roof-shadow-mask.ppm in the current folder
        static const int test = []() {
            const char *v = std::getenv("VENDETTA_CELLTEST_ROOFSHADOW");
            return !v ? 0 : std::strcmp(v, "full") == 0 ? 1 : std::strcmp(v, "red") == 0 ? 2 : 0;
        }();
        const bool full = test == 1, red = test == 2;
        const std::vector<float> &tris = vendetta_cell::roofSilhouettes();
        if (tris.size() < 6u && !full)
            return;
        GSGpuRenderer *renderer = gpu();
        if (!renderer)
            return;
        // the mask: each pixel's four samples (a grid twice as fine) inside any triangle, filled a row of samples at a
        // time between the triangle's edges
        constexpr int kSamples = 2 * kMask;
        static std::vector<uint8_t> grid;
        grid.assign(static_cast<size_t>(kSamples) * kSamples, 0u);
        for (size_t i = 0; i + 6u <= tris.size(); i += 6)
        {
            const float px[3] = {2.0f * tris[i], 2.0f * tris[i + 2], 2.0f * tris[i + 4]};
            const float py[3] = {2.0f * tris[i + 1], 2.0f * tris[i + 3], 2.0f * tris[i + 5]};
            const int ya = std::max(0, static_cast<int>(std::ceil(std::min({py[0], py[1], py[2]}) - 0.5f)));
            const int yb = std::min(kSamples - 1, static_cast<int>(std::floor(std::max({py[0], py[1], py[2]}) - 0.5f)));
            for (int sy = ya; sy <= yb; ++sy)
            {
                const float yc = sy + 0.5f;
                float lo = 1e30f, hi = -1e30f;
                for (int k = 0; k < 3; ++k)
                {
                    const int m = (k + 1) % 3;
                    if ((py[k] <= yc && py[m] > yc) || (py[m] <= yc && py[k] > yc))
                    {
                        const float x = px[k] + (yc - py[k]) * (px[m] - px[k]) / (py[m] - py[k]);
                        lo = std::min(lo, x), hi = std::max(hi, x);
                    }
                }
                if (lo > hi)
                    continue;
                const int xs = std::max(0, static_cast<int>(std::ceil(lo - 0.5f)));
                const int xe = std::min(kSamples - 1, static_cast<int>(std::floor(hi - 0.5f)));
                if (xe >= xs)
                    std::memset(grid.data() + static_cast<size_t>(sy) * kSamples + xs, 1, static_cast<size_t>(xe - xs + 1));
            }
        }
        static std::vector<uint8_t> hits;
        hits.resize(static_cast<size_t>(kMask) * kMask);
        for (int y = 0; y < kMask; ++y)
            for (int x = 0; x < kMask; ++x)
            {
                const uint8_t *s = grid.data() + static_cast<size_t>(2 * y) * kSamples + 2 * x;
                hits[static_cast<size_t>(y) * kMask + x] = uint8_t(s[0] + s[1] + s[kSamples] + s[kSamples + 1]);
            }
        // the mask as a host image: black, alpha a quarter of 128 a sample inside
        std::vector<uint32_t> rgba(hits.size());
        for (size_t i = 0; i < hits.size(); ++i)
        {
            const uint32_t n = full ? 4u : hits[i]; // samples inside, 0 to 4
            rgba[i] = ((n * 32u) << 24) | (full || red ? 0x00FFFFFFu : 0u);
        }
        static bool saved = false;
        if (!saved && test != 0 && !tris.empty() && std::getenv("VENDETTA_CELLLOG"))
        {
            saved = true;
            std::ofstream out("roof-shadow-mask.ppm", std::ios::binary);
            out << "P5\n" << kMask << " " << kMask << "\n255\n";
            for (uint32_t px : rgba)
                out.put(static_cast<char>(std::min(255u, (px >> 24) * 2u)));
        }
        renderer->setHostImage(kRoofShadowImage, kMask, kMask, std::move(rgba));
        packet.ad(0x71u, 0x3FFFu);                                                        // made now
        packet.ad(0x71u, uint64_t(kShadowPictureTbp) | (uint64_t(kRoofShadowImage) << 32)); // bound at 0x2C00
        // the layer: the roof's outline, less the hole a broken panel left (nothing to lie on there): the outline cut by
        // the holes' sides into pieces (each convex: the outline clipped to a box between two cuts each way), each laid
        // unless it is over the hole
        float a[16], e[16];
        for (int i = 0; i < 16; ++i)
            a[i] = readF(rdram, kShadowCamera + 4u * i), e[i] = readF(rdram, kShadowBox + 4u * i);
        const std::vector<std::pair<float, float>> corners = vendetta_cell::outline(g_sides);
        if (corners.size() < 3u)
            return;
        const float y = vendetta_cell::roofHeight() + kRoofShadowLift;
        auto pointAt = [&](float x, float z) {
            float q[4], r[4];
            for (int j = 0; j < 4; ++j)
                q[j] = ((x * a[j] + y * a[4 + j]) + z * a[8 + j]) + a[12 + j];
            for (int j = 0; j < 4; ++j)
                r[j] = ((q[0] * e[j] + q[1] * e[4 + j]) + q[2] * e[8 + j]) + q[3] * e[12 + j];
            const float w = r[3] != 0.0f ? r[3] : 1.0f;
            return Point{x, y, z, r[0] / w, r[1] / w};
        };
        std::vector<float> cutsX{-1e6f, 1e6f}, cutsZ{-1e6f, 1e6f};
        for (const std::array<float, 4> &b : vendetta_cell::holeBoxes())
            cutsX.push_back(b[0]), cutsX.push_back(b[1]), cutsZ.push_back(b[2]), cutsZ.push_back(b[3]);
        std::sort(cutsX.begin(), cutsX.end()), std::sort(cutsZ.begin(), cutsZ.end());
        std::vector<Piece> layer;
        for (size_t i = 0; i + 1 < cutsX.size(); ++i)
            for (size_t k = 0; k + 1 < cutsZ.size(); ++k)
            {
                const float x0 = cutsX[i], x1 = cutsX[i + 1], z0 = cutsZ[k], z1 = cutsZ[k + 1];
                if (x1 - x0 < 0.01f || z1 - z0 < 0.01f || vendetta_cell::overHole((x0 + x1) * 0.5f, (z0 + z1) * 0.5f))
                    continue;
                // the outline clipped to the box, one side at a time
                std::vector<std::pair<float, float>> poly = corners;
                for (int side = 0; side < 4 && poly.size() >= 3u; ++side)
                {
                    auto inside = [&](const std::pair<float, float> &p) {
                        return side == 0 ? p.first >= x0 : side == 1 ? p.first <= x1 : side == 2 ? p.second >= z0 : p.second <= z1;
                    };
                    auto meet = [&](const std::pair<float, float> &p, const std::pair<float, float> &q) {
                        const float at = side == 0 ? x0 : side == 1 ? x1 : side == 2 ? z0 : z1;
                        const float pv = side < 2 ? p.first : p.second, qv = side < 2 ? q.first : q.second;
                        const float t = (at - pv) / (qv - pv);
                        return std::pair<float, float>{p.first + (q.first - p.first) * t, p.second + (q.second - p.second) * t};
                    };
                    std::vector<std::pair<float, float>> next;
                    for (size_t c = 0; c < poly.size(); ++c)
                    {
                        const auto &p = poly[c], &q = poly[(c + 1) % poly.size()];
                        if (inside(p))
                            next.push_back(p);
                        if (inside(p) != inside(q))
                            next.push_back(meet(p, q));
                    }
                    poly = std::move(next);
                }
                if (poly.size() < 3u)
                    continue;
                // up to 8 corners a piece: a larger one laid as a fan
                for (size_t start = 1; start + 1 < poly.size(); start += 6)
                {
                    Piece piece;
                    piece.roof = true;
                    piece.n = 0;
                    piece.p[piece.n++] = pointAt(poly[0].first, poly[0].second);
                    for (size_t c = start; c < poly.size() && piece.n < 8; ++c)
                        piece.p[piece.n++] = pointAt(poly[c].first, poly[c].second);
                    if (piece.n >= 3)
                        layer.push_back(piece);
                }
            }
        if (layer.empty())
            return;
        const Piece &piece = layer.front();
        constexpr uint64_t kShadowPicture = uint64_t(kShadowPictureTbp) | (4ull << 14) | (8ull << 26) | (8ull << 30) |
                                            (1ull << 34); // TEX0: TBW 4, PSMCT32, 256 x 256, TCC, MODULATE
        packet.ad(0x4Fu, 0x1'00000080ull); // ZBUF_2: not written
        packet.ad(0x09u, 5ull);            // CLAMP_2: clamped both ways, as the floor's
        packet.ad(0x15u, 0x60ull);         // TEX1_2: linear
        packet.ad(0x07u, kShadowPicture);  // TEX0_2
        const float black[3] = {full || red ? 128.0f : 0.0f, 0.0f, 0.0f};
        for (const Piece &p : layer)
            polygon(packet, p, black, full ? 96 : red ? 128 : 48);
        packet.ad(0x71u, uint64_t(kShadowPictureTbp)); // unbound: the game's own picture there again
        packet.ad(0x09u, 0ull);                         // CLAMP_2: repeat, as this draw had it
        static int told = 0;
        if (told < 3 && std::getenv("VENDETTA_CELLLOG"))
        {
            ++told;
            float lo = 1e9f, hi = -1e9f;
            for (size_t i = 0; i < tris.size(); ++i)
                lo = std::min(lo, tris[i]), hi = std::max(hi, tris[i]);
            std::cerr << "[cell] the roof's shadow: " << tris.size() / 6u << " triangles, in the picture from " << lo
                      << " to " << hi << "; the roof's corners at (" << piece.p[0].s << ", " << piece.p[0].t << ")"
                      << std::endl;
        }
    }

    void draw(uint8_t *rdram)
    {
        if (!drawnMatch(rdram) || !g_haveMatrix || !gpu())
            return;
        if (!g_imagesMade)
            makeImages(rdram);
        if (g_builtSides != vendetta_ring::activeSides() || (g_pieces.empty() && !g_cell))
            build();
        g_haveMatrix = false;
        if (g_pieces.empty())
            return;

        // which sides face the camera (across the floor): the camera outside the walls' plane. off: how far outside it
        const float eyeX = readF(rdram, kCameraEye), eyeY = readF(rdram, kCameraEye + 4u), eyeZ = readF(rdram, kCameraEye + 8u);
        bool facing[16] = {};
        float off[16] = {};
        for (int k = 0; k < g_sides; ++k)
        {
            off[k] = eyeX * g_normal[k][0] + eyeZ * g_normal[k][1] - g_planeOf[k];
            facing[k] = off[k] > 0.0f;
        }
        // which sides are see-through: while the fight is played and anyone in the match is inside the cage or the cell,
        // every side facing the camera (the camera outside its line) is half see-through, the far ones solid; with nobody
        // in the match inside (everyone outside on the floor, on the cell's roof, or climbing a wall's outside) all of it is
        // solid, and so are the fly-in, the intros and everything from the match decided on (the finish, the victories).
        // The fades near the camera (a post, a mesh the camera is close to, a wall just behind it) only while someone is
        // inside too. A cell's roof (with its trusses) is half see-through while everyone in the match is inside the cell
        // (in the ring or on the floor within the walls), solid once anyone is outside it or on the roof; a truss along a
        // wall as see-through as its wall too.
        // In the match: a fighter taking part (a player), not out of the match, in play (a team-mate over the top, waiting
        // outside, is not), not out by a fall. Inside: the hips within every side's line, not on the cell's roof.
        const bool fightShown = Ps2FastRead32(rdram, kFightPhase) == 3u && !(Ps2FastRead16(rdram, kMatchFlags) & kDecided);
        const int32_t fighters = std::clamp(static_cast<int32_t>(Ps2FastRead32(rdram, kFighterCount)), 0, 4);
        bool anyoneInside = false, anyoneOut = false;
        char where[4] = {'-', '-', '-', '-'}; // for the log: i inside, o outside, r on the roof, x not in the match
        for (int32_t f = 0; f < fighters; ++f)
        {
            const uint32_t at = kFighters + kFighterSize * static_cast<uint32_t>(f);
            if (static_cast<int32_t>(Ps2FastRead32(rdram, at + kPlayer)) == -1 || (Ps2FastRead8(rdram, at + kOut) & kOutOfMatch) ||
                !(Ps2FastRead8(rdram, at + kPlay) & kInPlay) || vendetta_cage::outByFall(rdram, at))
            {
                where[f] = 'x';
                continue;
            }
            if (g_cell && vendetta_cell::onRoof(rdram, at))
            {
                where[f] = 'r';
                anyoneOut = true;
                continue;
            }
            const float hx = readF(rdram, at + 0x150u + 12u), hz = readF(rdram, at + 0x158u + 12u);
            bool in = std::isfinite(hx) && std::isfinite(hz);
            for (int k = 0; k < g_sides && in; ++k)
                in = hx * g_normal[k][0] + hz * g_normal[k][1] - g_planeOf[k] <= 0.0f;
            where[f] = in ? 'i' : 'o';
            anyoneInside = anyoneInside || in;
            anyoneOut = anyoneOut || !in;
        }
        const bool seeThrough = fightShown && anyoneInside;
        const bool roofSeeThrough = g_cell && seeThrough && !anyoneOut;
        // VENDETTA_SEELOG=1: once a second, what is see-through and why (the camera, the fight, each fighter, the sides)
        static const bool seeLog = std::getenv("VENDETTA_SEELOG") && *std::getenv("VENDETTA_SEELOG") != '0';
        static uint32_t seePictures = 0;
        if (seeLog && ++seePictures % 60u == 0u)
        {
            std::cerr << (g_cell ? "[cell]" : "[cage]") << " see-through: camera " << eyeX << " " << eyeY << " " << eyeZ
                      << (fightShown ? ", the fight" : ", not the fight (all solid)") << "; fighters "
                      << std::string(where, where + std::max(fighters, 1)) << " (i inside, o outside, r on the roof, x not in the match)"
                      << (seeThrough ? "; sides" : "; nobody inside or not the fight: all solid; sides");
            for (int k = 0; k < g_sides; ++k)
                std::cerr << ' ' << (seeThrough && facing[k] ? '1' : '0');
            if (g_cell)
                std::cerr << "; the roof " << (roofSeeThrough ? "see-through (everyone inside)" : "solid");
            std::cerr << std::endl;
        }
        {
            const auto now = std::chrono::steady_clock::now();
            const float step = g_fadeStarted
                                   ? std::clamp(std::chrono::duration<float>(now - g_fadeLast).count(), 0.0f, 0.1f) / kFadeTime
                                   : 1.0f; // the match's first picture: as it is at once
            g_fadeLast = now, g_fadeStarted = true;
            auto ease = [&](float &v, bool want) { v = want ? std::min(v + step, 1.0f) : std::max(v - step, 0.0f); };
            for (int k = 0; k < g_sides; ++k)
                ease(g_fade[k], seeThrough && facing[k]);
            ease(g_insideFade, seeThrough);
            ease(g_roofFade, roofSeeThrough);
        }
        auto alphaOf = [&](const Piece &p) {
            auto faded = [](float amount) { return static_cast<int>(kSolid - (kSolid - kNearAlpha) * amount + 0.5f); };
            if (p.roof) // the cell's roof: as see-through as its own rule says, a truss along a wall at least as its wall
                return faded(p.side >= 0 ? std::max(g_roofFade, g_fade[p.side]) : g_roofFade);
            const bool towardCamera = p.sideB < 0 ? facing[p.side] : facing[p.side] && facing[p.sideB];
            // a corner's piece (two sides): see-through as the more see-through of its two
            const int a = faded(p.sideB < 0 ? g_fade[p.side] : std::max(g_fade[p.side], g_fade[p.sideB]));
            float nearCam = 1.0f; // the fades near the camera, applied as far as g_insideFade
            if (p.upright) // as the game fades its ring posts near the camera: 0.4 of it at the camera, all of it from 50 away
            {
                const float dx = p.cx - eyeX, dz = p.cz - eyeZ, d2 = dx * dx + dz * dz;
                if (d2 < 2500.0f)
                    nearCam *= 0.4f + 0.6f * d2 / 2500.0f;
            }
            if (p.kind == Kind::Mesh && towardCamera && off[p.side] < 30.0f)
                // the mesh facing a camera close to it: its wires would fill the picture, so it fades away, to a tenth
                // of its strength 4 units off it, all of it from 30 away
                nearCam *= std::clamp((off[p.side] - 4.0f) / 26.0f, 0.1f, 1.0f);
            if (!facing[p.side] && off[p.side] > -kInsideNear)
                // the close fight camera just inside a wall (a fight against that side): the wall beside it, wires and
                // tubes, would fill the picture's edge, so it fades away, gone within 1.5 of it, all of it from 8 inside
                nearCam *= std::clamp((-off[p.side] - 1.5f) / (kInsideNear - 1.5f), 0.0f, 1.0f);
            return static_cast<int>(a * (1.0f - (1.0f - nearCam) * g_insideFade));
        };
        const float *const own = g_arenaColour[g_cell ? 1 : 0]; // the arena's own colour for it (128 as it is)
        const float c[3] = {own[0] * readF(rdram, kArenaColour), own[1] * readF(rdram, kArenaColour + 4u),
                            own[2] * readF(rdram, kArenaColour + 8u)};

        Packet packet;
        packet.ad(0x48u, 0x5001Bull);   // TEST_2: the alpha test (the mesh's holes), the depth test
        packet.ad(0x43u, 0x44ull);      // ALPHA_2: blended by the source's alpha
        packet.ad(0x09u, 0ull);         // CLAMP_2: repeat
        packet.ad(0x15u, 0x60ull);      // TEX1_2
        g_polygons = 0;
        g_cutPieces = 0;
        std::vector<int> alphas(g_pieces.size());
        for (size_t i = 0; i < g_pieces.size(); ++i)
            alphas[i] = alphaOf(g_pieces[i]);
        // the door swung: its leaf's pieces turned about the hinges' upright line, outward
        g_doorOpen = std::clamp(g_doorOpen + (g_doorToOpen ? g_doorStep : -g_doorStep), 0.0f, 1.0f);
        // VENDETTA_CAGETEST_DOOR=<0 to 1> (tests): the door held that far open
        static const float held = []() {
            const char *v = std::getenv("VENDETTA_CAGETEST_DOOR");
            return v && *v ? std::clamp(static_cast<float>(std::atof(v)), 0.0f, 1.0f) : -1.0f;
        }();
        if (held >= 0.0f)
            g_doorOpen = held;
        const Model &doorModel = (g_cell ? g_cellModels : g_models)[g_sides == 6 ? 1 : 0];
        const bool swing = doorModel.ok && doorModel.hasDoor && g_doorOpen > 0.0f;
        float hingeX = 0.0f, hingeZ = 0.0f, alongX = 1.0f, alongZ = 0.0f, outX = 0.0f, outZ = 1.0f, swingCos = 1.0f,
              swingSin = 0.0f;
        if (swing)
        {
            hingeX = doorModel.hinge[0], hingeZ = doorModel.hinge[1];
            alongX = doorModel.latch[0] - hingeX, alongZ = doorModel.latch[1] - hingeZ;
            const float len = std::max(std::sqrt(alongX * alongX + alongZ * alongZ), 0.001f);
            alongX /= len, alongZ /= len;
            outX = -alongZ, outZ = alongX;
            if (outX * hingeX + outZ * hingeZ < 0.0f)
                outX = -outX, outZ = -outZ;
            const float angle = g_doorOpen * 1.5707963f;
            swingCos = std::cos(angle), swingSin = std::sin(angle);
        }
        // far first, then near (the faded); in each the solid pictures (the depth written, far only), then the
        // see-through ones (not written, as the game's see-through parts); a picture bound once for its pieces
        for (int pass = 0; pass < 2; ++pass)
            for (const bool seeThrough : {false, true})
            {
                const bool nearPass = pass == 1;
                packet.ad(0x4Fu, nearPass || seeThrough ? 0x1'00000080ull : 0x80ull);
                for (size_t im = 0; im < g_images.size(); ++im)
                {
                    if (g_images[im].seeThrough != seeThrough)
                        continue;
                    bool bound = false;
                    for (size_t i = 0; i < g_pieces.size(); ++i)
                    {
                        const Piece &p = g_pieces[i];
                        if (p.image != static_cast<int>(im) || (alphas[i] < kSolid) != nearPass || alphas[i] <= 0 ||
                            (p.broken && !g_doorBroken) || (p.door && g_doorBroken) ||
                            (p.panel >= 0 && p.stage != vendetta_cell::panelStage(p.panel)))
                            continue;
                        if (!bound)
                        {
                            packet.ad(0x07u, g_images[im].tex0);
                            packet.ad(0x71u, uint64_t(g_images[im].tbp) | (uint64_t(g_images[im].id) << 32));
                            bound = true;
                        }
                        if (p.door && swing)
                        {
                            Piece turned = p;
                            for (int k = 0; k < turned.n; ++k)
                            {
                                const float rx = turned.p[k].x - hingeX, rz = turned.p[k].z - hingeZ;
                                const float along = rx * alongX + rz * alongZ, out = rx * outX + rz * outZ;
                                const float a = along * swingCos - out * swingSin, o = along * swingSin + out * swingCos;
                                turned.p[k].x = hingeX + alongX * a + outX * o;
                                turned.p[k].z = hingeZ + alongZ * a + outZ * o;
                            }
                            polygon(packet, turned, c, alphas[i]);
                        }
                        else
                            polygon(packet, p, c, alphas[i]);
                    }
                }
            }
        if (g_cell)
            roofShadow(rdram, packet); // the shadows of those on the roof, on it
        // the state as the ring left it (both contexts' ZBUF not written, TEST off, ALPHA 0x44), the pictures unbound
        packet.ad(0x4Fu, 0x1'00000080ull);
        packet.ad(0x48u, 0ull);
        packet.ad(0x43u, 0x44ull);
        for (const Image &im : g_images)
            packet.ad(0x71u, uint64_t(im.tbp));
        packet.end();
        g_runtime->memory().submitChainGif(reinterpret_cast<const uint8_t *>(packet.q.data()),
                                           static_cast<uint32_t>(packet.q.size() * 8u));
        if (!g_toldMatch)
        {
            g_toldMatch = true;
            std::cerr << (g_cell ? "[cell] the cell's" : "[cage] the cage's") << " first picture: " << g_polygons << " polygons ("
                      << g_cutPieces << " of them cut from long ones), " << packet.q.size() * 8u << " bytes, colour "
                      << c[0] << ' ' << c[1] << ' ' << c[2] << std::endl;
        }
        // VENDETTA_CUTLOG=1: every 300 pictures the long triangles' cutting (this picture's, and the most in one)
        static const bool cutLog = std::getenv("VENDETTA_CUTLOG") && *std::getenv("VENDETTA_CUTLOG") != '0';
        if (cutLog)
        {
            static uint32_t pictures = 0, most = 0, mostBytes = 0;
            most = std::max(most, g_polygons), mostBytes = std::max(mostBytes, static_cast<uint32_t>(packet.q.size() * 8u));
            if (++pictures % 300u == 1u)
                std::cerr << (g_cell ? "[cell]" : "[cage]") << " cut: " << g_polygons << " polygons (" << g_cutPieces
                          << " cut from long ones), " << packet.q.size() * 8u << " bytes; the most in a picture so far "
                          << most << " polygons, " << mostBytes << " bytes" << std::endl;
        }
    }
}

void vendetta_cage::ringDrawing(uint8_t *rdram, uint32_t cameraMatrix)
{
    using namespace vendetta_cage_draw;
    if (!drawnMatch(rdram))
        return;
    std::memcpy(g_matrix, rdram + (cameraMatrix & PS2_RAM_MASK), sizeof(g_matrix));
    g_haveMatrix = true;
    std::memcpy(g_camera, g_matrix, sizeof(g_camera));
    g_haveCamera = true;
}

std::filesystem::path vendetta_cage::cageFolder()
{
    return PS2Runtime::getIoPaths().elfDirectory / "standard" / "cage";
}

bool vendetta_cage::screenSide(float x, float y, float z, float dx, float dz, float &sign)
{
    using namespace vendetta_cage_draw;
    if (!g_haveCamera)
        return false;
    // the screen's x of a point, as polygon() projects the cage (x and w; the matrix carries the screen's middle, so
    // its first column alone isn't the screen's right)
    auto across = [](float px, float py, float pz, float &sx, float &w) {
        const float cx = ((px * g_camera[0] + py * g_camera[4]) + pz * g_camera[8]) + g_camera[12];
        w = ((px * g_camera[3] + py * g_camera[7]) + pz * g_camera[11]) + g_camera[15];
        if (!(std::fabs(w) > 1e-4f))
            return false;
        sx = cx / w;
        return true;
    };
    float from = 0.0f, to = 0.0f, wFrom = 0.0f, wTo = 0.0f;
    if (!across(x, y, z, from, wFrom) || !across(x + dx, y, z + dz, to, wTo) || (wFrom > 0.0f) != (wTo > 0.0f) ||
        std::fabs(to - from) < 1e-4f)
        return false;
    sign = to > from ? 1.0f : -1.0f;
    return true;
}

bool vendetta_cage::intoScreen(float dx, float dz, float &into)
{
    using namespace vendetta_cage_draw;
    if (!g_haveCamera)
        return false;
    // the matrix's w column is the depth along the camera's look: its floor part the look's way
    const float lx = g_camera[3], lz = g_camera[11], look = std::sqrt(lx * lx + lz * lz), way = std::sqrt(dx * dx + dz * dz);
    if (!(look > 1e-6f) || !(way > 1e-6f))
        return false;
    into = std::fabs(lx * dx + lz * dz) / (look * way);
    return true;
}

bool vendetta_cage::screenPan(float x, float y, float z, float &pan)
{
    using namespace vendetta_cage_draw;
    if (!g_haveCamera)
        return false;
    // the screen's x as polygon() projects the cage: its middle 2048, its half-width 256 (the x clip at 1792 / 2304)
    const float cx = ((x * g_camera[0] + y * g_camera[4]) + z * g_camera[8]) + g_camera[12];
    const float w = ((x * g_camera[3] + y * g_camera[7]) + z * g_camera[11]) + g_camera[15];
    if (!(w > 1e-4f))
        return false;
    pan = std::clamp((cx / w - 2048.0f) / 256.0f, -1.0f, 1.0f);
    return true;
}

bool vendetta_cage::door(float &hingeX, float &hingeZ, float &latchX, float &latchZ)
{
    using namespace vendetta_cage_draw;
    readModels();
    const Model &m = g_models[vendetta_ring::activeSides() == 6 ? 1 : 0];
    if (!m.ok || !m.hasDoor)
        return false;
    hingeX = m.hinge[0], hingeZ = m.hinge[1], latchX = m.latch[0], latchZ = m.latch[1];
    return true;
}

bool vendetta_cage::cellDoor(float &hingeX, float &hingeZ, float &latchX, float &latchZ)
{
    using namespace vendetta_cage_draw;
    const Model &m = g_cellModels[vendetta_ring::activeSides() == 6 ? 1 : 0];
    if (!m.ok || !m.hasDoor)
        return false;
    hingeX = m.hinge[0], hingeZ = m.hinge[1], latchX = m.latch[0], latchZ = m.latch[1];
    return true;
}

float vendetta_cage::cellDoorTop()
{
    using namespace vendetta_cage_draw;
    const Model &m = g_cellModels[vendetta_ring::activeSides() == 6 ? 1 : 0];
    return m.ok && m.hasDoor ? m.doorTop : 0.0f;
}

int vendetta_cage::cellPanelAt(float x, float z)
{
    using namespace vendetta_cage_draw;
    const Model &m = g_cellModels[vendetta_ring::activeSides() == 6 ? 1 : 0];
    for (int q = 0; m.ok && q < m.panels; ++q)
        if (x >= m.panelBox[q][0] && x <= m.panelBox[q][1] && z >= m.panelBox[q][2] && z <= m.panelBox[q][3])
            return q;
    return -1;
}

bool vendetta_cage::cellPanelBox(int q, float &x0, float &x1, float &z0, float &z1)
{
    using namespace vendetta_cage_draw;
    const Model &m = g_cellModels[vendetta_ring::activeSides() == 6 ? 1 : 0];
    if (!m.ok || q < 0 || q >= m.panels || q >= 8)
        return false;
    x0 = m.panelBox[q][0], x1 = m.panelBox[q][1], z0 = m.panelBox[q][2], z1 = m.panelBox[q][3];
    return x1 > x0 && z1 > z0;
}

void vendetta_cage::cellDoorBroken(bool broken)
{
    using namespace vendetta_cage_draw;
    g_doorBroken = broken;
    if (broken)
        g_doorOpen = 0.0f, g_doorToOpen = false;
}

void vendetta_cage::doorRattle(float amount, float pictures)
{
    using namespace vendetta_cage_draw;
    g_doorOpen = std::max(g_doorOpen, std::clamp(amount, 0.0f, 1.0f));
    g_doorToOpen = false;
    g_doorStep = g_doorOpen / std::max(pictures, 1.0f);
}

void vendetta_cage::doorTo(bool open, float pictures)
{
    vendetta_cage_draw::g_doorToOpen = open;
    vendetta_cage_draw::g_doorStep = 1.0f / std::max(pictures, 1.0f);
}

float vendetta_cage::doorOpen() { return vendetta_cage_draw::g_doorOpen; }

void vendetta_cage::drawCage(uint8_t *rdram, PS2Runtime &runtime)
{
    vendetta_cage_draw::g_runtime = &runtime;
    vendetta_cage_draw::draw(rdram);
}

void vendetta_cage::setArenaColours(const float *cage, const float *cell)
{
    using namespace vendetta_cage_draw;
    const float *const given[2] = {cage, cell};
    for (int k = 0; k < 2; ++k)
        for (int i = 0; i < 3; ++i)
            g_arenaColour[k][i] = given[k] ? given[k][i] : 128.0f;
}

void vendetta_cage::prepareDraw(uint8_t *rdram, PS2Runtime &runtime)
{
    using namespace vendetta_cage_draw;
    g_runtime = &runtime;
    g_toldMatch = false;
    g_builtSides = -2; // built again at the first picture (the ring's shape is set later in the match's start)
    g_fadeStarted = false;
    g_pieces.clear();
    g_cell = vendetta_cell::cellMatch(rdram);
    if (cageMatch(rdram))
    {
        readModels();
        makeModelImages();
        makeImages(rdram);
    }
    else if (g_cell)
    {
        readModels(true);
        makeModelImages(true);
        makeImages(rdram);
    }
}
