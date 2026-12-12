// Def Jam Vendetta (USA, SLUS-20639) - the arena drawn by our own code (VENDETTA_ARENADRAW).
// Copied into ps2xRuntime/src/runner/ by tools/sync_generated.py; edit this file in the repo's overrides/ folder.
//
// The game draws an arena object with FUN_001b8bf8(object, matrix, colour) (the scrolled ones with FUN_001b9bb0, the
// same plus a (u, v) offset in f12 / f13): it copies the matrix to object + 0xD0 and the colour to + 0x110, then sends
// the object's VIF1 stream (object + 0x80, QWC = object + 0) to the VU1 kernel at entry 0xC, which transforms the
// vertices and sends them to the GS. With VENDETTA_ARENADRAW on, our code reads that stream itself (once, then kept:
// batches of {bounding box, counts, vertices (s, t) / colour / position, strips, loose triangles}) and draws it as GS
// triangles in the game's GS stream, at the same moment, with the same maths:
//   p' = (x, y, z, w) x matrix (row vectors; the matrix already holds the camera: view 0x258000 x projection 0x258040)
//   XY = p'.xy / p'.w in 12.4, Z = p'.z (not divided: 2^20 - 128 x distance), STQ = (s, t, 1) / p'.w, colour x scale
// and each triangle drawn, skipped or cut exactly as the kernel's own clipper does (see "the game's VU1 kernel" below:
// strips with the ADC bit, cut triangles as fans to the screen's edges). The GS
// state (context 2, TEST, ALPHA, ZBUF) is what the game set before the draw; the primitive's bits come from the
// object's own GIF tags (VU 0x39 / 0x3A), the texture from its material slots (VU 0x40 + k = object + 0x120 + 16k, where
// the game's picture cards write each frame's TEX0), so everything the venue routines decide stays theirs. The shadow
// floor (object 99, FUN_001b9880 from FUN_001a2930, the VU1 kernel at 0x10) is drawn the same way: positions by the
// camera matrix, the shadow picture's coordinates by the shadow matrix the game builds, its colour (0, 0, 0, 48).
//
// The ring and the 3-D crowd are drawn by our code too. The ring draw FUN_001a2de8 (each match picture, after the shadow
// floor) keeps its own work: the fade near the camera (FIX by distance, the faded pieces sorted far to near), its GS
// register writes, the ropes' bend and the bones' posing. Its leaves are ours:
//   the posts, pads and turnbuckles (ids 81-92, the High Poly venues): FUN_001b3820(object, matrix, colour), the game's
//   own draw on the main processor, copied step for step: each vertex x the matrix ((x m0 + y m4) + z m8) + m12, kept
//   at vertex + 0x20; per triangle the back faces skipped, then cut at the near limit (z < 1048574), divided by w and
//   cut to the screen (y 1936-2160, x 1792-2304) in the game's order, sent as a fan: PRIM 0x5D (context 1, blended:
//   the fade's ALPHA_1), ST / RGBAQ / XYZ2, the float to integer conversions of FUN_0020aa90 (below 1 or NaN: 0);
//   the ropes (object 2, three to a side) and the crowd's people (one model part each, posed by the crowd's code):
//   FUN_001b93a0(part, light matrix, colour matrix) from 0x1A3240 / 0x1A34C0 / 0x1A36F4 (ropes) and 0x1978F8 (crowd),
//   the wrestlers' routine and VU1 program, drawn by the wrestlers' code (drawGamePart). The crowd's logic (its
//   clips, moods and rand()), its poses and light sets stay the game's.
//
// The textures: the arena's part 1 (FUN_001b85c0 from the arena set-up FUN_00165bd8) is read when the game uploads it,
// replayed into our own copy of GS memory, and each texture a draw uses is decoded from it into a host image of the
// GS texture's size (GS register 0x71 binds it around our primitives: paraLLEl-GS, a local addition). The game's own
// upload still happens (the game's own draws use it, in the test modes). Without host images (the CPU renderer, or
// VENDETTA_ARENADRAW=vram / abvram) our draw samples the GS's own memory: a mod arena's part 1 is then sent to the GS in
// place of the venue's (the routine masks its source to 32 MB, so it can't be handed the store), the model file's own
// textures (a PNG at any size needs host images).
//
// VENDETTA_ARENADRAW=1      our draw, textures as host images (decoded from the game's files)
// VENDETTA_ARENADRAW=vram   our draw, sampling the textures the game uploaded (the geometry alone)
// VENDETTA_ARENADRAW=ab[:N] the game's draw and ours in turn, N seconds each (default 2): pictures compared
// VENDETTA_ARENADRAW=abvram[:N] the same, ours sampling the game's uploaded textures
// VENDETTA_ARENADRAW=flip   ours, and F9 (with the game's window in front) swaps between the game's draw and ours; the
//                           window title says which ("Arena: ours" / "Arena: the game's")
// VENDETTA_ARENADRAW=check  the game draws; for each object its GS packets (tapped in the GS front end) are compared
//                           with the packet ours would send, triangle by triangle ([arenas] check lines; needs
//                           VENDETTA_CHAIN_ASYNC=0 and VENDETTA_GS_ASYNC=0, so the game's packets arrive in the call)
// VENDETTA_ARENALOG=1       each arena's objects, textures and a count of what was drawn every 5 s
// VENDETTA_ARENA_FULLSTANDIN=1  a mod arena's stand-in keeps its triangles (a test: with VENDETTA_ARENADRAW=check the game
//                           draws the mod's arena and ours, read from the mod's file, is compared with it)
// VENDETTA_ARENA_GAMEIDS=<ids, comma separated>  those scene objects left to the game (finding a difference)
// VENDETTA_ARENA_STRESS=<N> each object drawn N times over itself, VENDETTA_ARENA_SPLIT=<N> each triangle drawn as N
//                           smaller ones over the same area (N times the detail), VENDETTA_ARENA_TEXSCALE=<k> each
//                           texture made k times larger (speed tests: a bigger arena, HD textures)
// VENDETTA_CUTLONG=0         a mod arena's long triangles not cut (see kCutShort; the cage's and the cell's too)
#include "ps2_runtime.h"
#include "ps2_runtime_macros.h"
#include "runtime/gs/gs_gpu.h"
#include "runtime/gs/ps2_gs_memory.h"
#include "vendetta_callthen.h"
#include "vendetta_cage.h"
#include "vendetta_cutaway.h"
#include "vendetta_gsdraw.h"
#include "vendetta_mods.h"
#include "vendetta_pictures.h"
#include "vendetta_ring.h"
#include "vendetta_walls.h"
#include "vendetta_store.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cfenv>
#include <cmath>
#include <limits>
#include <cstdlib>
#include <cstring>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
#include <vector>

// The VU rounds every multiply and every add on its own, toward zero (the recomp's VU1 runs with FE_TOWARDZERO, as the
// PS2's VU rounds): no fused multiply-adds here, and the rounding mode is read at run time.
#if defined(_MSC_VER)
#pragma fp_contract(off)
#pragma fenv_access(on)
#endif

namespace vendetta_arenas
{
    namespace
    {
        using namespace vendetta_gsdraw;

        constexpr uint32_t kDraw = 0x1B8BF8u;         // FUN_001b8bf8(object, matrix, colour): an object through VU1
        constexpr uint32_t kDrawScrolled = 0x1B9BB0u; // FUN_001b9bb0: the same, (u, v) in f12 / f13 into VU 0x40
        constexpr uint32_t kDrawShadow = 0x1B9880u;   // FUN_001b9880(object, camera, shadow): the shadow floor (99)
        constexpr uint32_t kDrawPost = 0x1B3820u;     // FUN_001b3820(object, matrix, colour): a post / pad / turnbuckle
        constexpr uint32_t kDrawPart = 0x1B93A0u;     // FUN_001b93a0(part, light matrix, colour matrix): a model part
        constexpr uint32_t kFromCrowd = 0x1978F8u;    // its return addresses: a crowd person (FUN_00197830),
        constexpr uint32_t kFromRope = 0x1A3240u, kFromRopeFaded = 0x1A34C0u, kFromRopeLowPoly = 0x1A36F4u; // a rope
        constexpr uint32_t kSetUp = 0x1A1C38u;        // FUN_001a1c38(venue, scene): a venue's set-up, at each venue load
        constexpr uint32_t kMatchSetUp = 0x140298u;   // FUN_00140298(front end, match): Battle's stage -> the match's venue
        constexpr uint32_t kSounds = 0x1B0958u;       // FUN_001b0958(venue, ...): the match's sounds, the set 0x2598C8[venue]
        // The arenas' sound sets: 13 records of 0x30 bytes (+4 Flex's welcome line, a selector bit of FLEX group Q1; +0x10
        // engine variable 6; +0x14 read by nothing in the game, now the "NU" test's word (config/patches.toml); +0x18 the
        // crowd bank's name, char[10]; +0x22 the effects bank's; +0x2C the floor off the ring), picked by the venue
        // through 0x2598C8 (29 venues, then a spare 0 word: venue 29 gives set 0, which no venue uses)
        constexpr uint32_t kSoundSets = 0x260228u, kSoundSetBytes = 0x30u, kSoundSetCount = 13u;
        constexpr uint32_t kVenueSets = 0x2598C8u;
        constexpr uint32_t kSpareVenue = 29u;
        constexpr uint32_t kCommentaryOff = 0x554E0000u; // a set's +0x14 with "NU" as letters 3-4: Flex's commentary off
        constexpr uint32_t kCommentary = 0x29AC24u;    // Flex's commentary on (1) or off (0), set by the sound set-up
        constexpr uint32_t kFlexLine = 0x1C2B08u;      // FUN_001c2b08(player or -1, event): one of Flex's lines, none while
                                                       // the commentary 0x29AC24 is off (0x1C2B34)
        constexpr uint32_t kWelcomeLine = 0x11u;       // its event 0x11: the welcome line, at the fight's start (FUN_001c5960)
        constexpr uint32_t kChants = 0x1C3750u;        // FUN_001c3750: the crowd's chants (none in sets 11 / 12, 0x1C3798)
        // Where a match's venue comes from in each mode. Battle: FUN_00140298 (matchSetUp below) writes the load list and
        // the match block. Story: the fight block (story + 0x330) holds it at + 0x9C (written only by FUN_00170360, the
        // next fight); FUN_00187e28 copies it into its load list before the load and into the match block after it.
        // Survival: FUN_00145630 writes the match block's venue (+0xC), then its load list's (-1 keeps the arena), then
        // loads (0x145CA8). The match block's venue is read only in the match (0x119FF4 the sounds, 0x124388 / 0x1243E8
        // the fly-in, 0x124540 Survival's intro flag), after the match init.
        constexpr uint32_t kLoader = 0x165838u;        // FUN_00165838(load list): a match's loads (list + 0 = the venue)
        constexpr uint32_t kFromBattle = 0x13FED0u;    // its return address in Battle (the call at 0x13FEC8)
        constexpr uint32_t kFromSurvival = 0x145CB0u;  // in Survival (the call at 0x145CA8)
        constexpr uint32_t kMatchInit = 0x119D70u;     // FUN_00119d70: the match init, every match
        constexpr uint32_t kMatchVenue = 0x2361D4u;    // the match block's venue
        // The ring draw's 16 pieces' spots on the floor {x, 0, z} (posts, pads, turnbuckles 0-11 = ids 81-92, the rope sides
        // 12-15): read only by the ring draw FUN_001a2de8, for the fade near the camera (0x1A2F8C) and the far-to-near
        // order (0x1A3284)
        constexpr uint32_t kPieceSpots = 0x258950u;
        constexpr uint32_t kGameScene = 0xB1C500u;    // the loader's scene buffer (the venue behind a mod arena, loaded)
        constexpr uint32_t kGameSceneBytes = 0xB9000u; // its size
        constexpr uint32_t kFlyInPaths = 0x234A00u;   // the venue's fly-in: its camera path's number
        constexpr uint32_t kCameraPaths = 0x140FD0Cu; // the camera paths (PAK 0): path n's self-relative offset at + 4n
        // Choose Stage's pictures: FUN_00157570(pack, index) uploads pack 0xC's big picture n (stage n) to 0x3621, pack
        // 0xD's thumbnail n to 0x36A5, before each draw; the names are rows of two sheets uploaded once at boot (the
        // upload returning to 0x1A0FD0): stage n = sheet n >> 3, row n & 7 (32 texels each)
        constexpr uint32_t kPicture = 0x157570u;
        constexpr uint32_t kBigSlot = 0x3621u, kThumbSlot = 0x36A5u;
        constexpr uint32_t kUploadNames = 0x1A0FD0u;
        constexpr uint32_t kNameScale = 4u;           // a mod's name drawn at 4 times the sheet's texels
        // Choose Stage FUN_0014e7c8 (front end in a0) with any number of places: its tables and flags in the store
        // (patched), the window's last start and Random's count at front end + 0xF78 / + 0xF7C, its four helpers here
        constexpr uint32_t kChooseStage = 0x14E7C8u;
        constexpr uint32_t kGameOrder = 0x239AB8u, kGamePictures = 0x239AE8u, kGameThumbs = 0x239B18u; // 12 each
        constexpr uint32_t kLeft = 0x14F078u, kRight = 0x14F0E0u, kAnyLeft = 0x14F150u, kAnyRight = 0x14F1A0u;
        constexpr uint32_t kPictureAndName = 0x157A70u; // FUN_00157A70(ctx, {x, y, id}): the big picture (id 26 + stage), its name
        constexpr uint32_t kStandInStage = 8u;          // a new stage's draw borrows stage 8's id: its name at sheet 1, row 0
        constexpr uint32_t kGameCrowd = 0xBD5500u;    // the loader's buffers: the 3-D crowd's people (AUD: "AUD ", size,
        constexpr uint32_t kGameClips = 0xD1A500u;    // count, people of 0x70 from + 0x10) and their clips (PAK)
        constexpr uint32_t kGameCrowdBytes = 0x145000u, kGameClipsBytes = 0xC8000u;
        constexpr uint32_t kCrowd = vendetta_store::kCrowdPeople; // where the game's crowd code reads them (patched)
        constexpr uint32_t kCrowdBytes = vendetta_store::kCrowdRoom;
        constexpr uint32_t kUpload = 0x1B85C0u;       // FUN_001b85c0(p): one GIF DMA from p + p[0], p[1] bytes
        constexpr uint32_t kUploadFromArena = 0x165C70u; // the return address of its call in the arena set-up
        constexpr uint32_t kIntros = 0x1245C8u;          // FUN_001245c8(a0): the match's intros by match kind (a log line)
        constexpr uint32_t kMatchKind = 0x2361CEu;       // the match kind byte
        constexpr uint32_t kScenePointer = 0x29A930u;    // gp - 0x1C40: the scene (part 0), 0xB1C500 in the game
        constexpr uint32_t kSceneBytes = 0xB9000u;       // the scene buffer's size
        constexpr uint32_t kVenue = 0x296600u;           // the renderer's venue
        constexpr uint32_t kImageIdBase = 0x40000000u;   // our host image ids (the mods' pictures use small ones)

        enum class Mode
        {
            Off,
            Host, // our draw, host images
            Vram, // our draw, the game's uploaded textures
            Ab,   // the game's and ours in turn
            Check, // the game's draw, ours worked out and compared
            Flip, // ours or the game's, F9 swaps
        };

        Mode g_mode = Mode::Off;
        bool g_vramTextures = false; // ours samples the game's uploaded textures, not host images
        // the marked check (VENDETTA_ARENADRAW=check with VENDETTA_ARENA_FULLSTANDIN=1 on a marked arena): our marked
        // block's triangles with their state, and the game's from its scenery draws, compared as two sets
        bool g_markCollecting = false, g_sceneryTap = false;
        uint64_t g_markEarly = 0; // scenery draws the scheduler left early (their rest read when it runs)
        std::vector<GsTriangle> g_markOurs, g_markGame;
        std::vector<int32_t> g_markOursPart; // the part each of ours came from
        GsReader g_markOurReader, g_markGameReader;
        double g_abSeconds = 2.0;
        bool g_log = false;
        PS2Runtime *g_runtime = nullptr;
        PS2Runtime::RecompiledFunction g_originalDraw = nullptr;
        PS2Runtime::RecompiledFunction g_originalDrawScrolled = nullptr;
        PS2Runtime::RecompiledFunction g_originalDrawShadow = nullptr;
        PS2Runtime::RecompiledFunction g_originalDrawPost = nullptr;
        PS2Runtime::RecompiledFunction g_originalDrawPart = nullptr;
        PS2Runtime::RecompiledFunction g_originalUpload = nullptr;
        PS2Runtime::RecompiledFunction g_originalIntros = nullptr;
        using Clock = std::chrono::steady_clock;
        const Clock::time_point g_start = Clock::now();

        struct Vertex
        {
            float s, t, sz;  // the file's ST quadword (s, t, 1, 1): its z goes through as Q's factor
            float rgba[4];
            float pos[4];
        };

        struct Batch
        {
            uint32_t material = 0;           // the VU address of its material slot {TEX0, register}
            uint32_t top = 0, data = 0, nq = 0; // where it is unpacked in VU memory; its data's guest address, size
            uint32_t slot = 0;               // the guest address of what the kernel reads at `material` (0: nothing)
            float boxMin[4] = {}, boxMax[4] = {}; // its first two quadwords: the bounding box the kernel tests first
            std::vector<Vertex> vertices;
            std::vector<uint16_t> strips;    // the strips' vertices, one strip after another (into vertices)
            std::vector<uint16_t> lengths;   // each strip's length (3 or more)
            std::vector<uint16_t> loose;     // 3 per loose triangle
            std::vector<int32_t> surface;    // each triangle's surface (the strips' first, then the loose; -1 none), for
                                             // what is hidden in the camera's way (vendetta_cutaway.cpp); empty: none
            size_t triangles() const
            {
                size_t n = loose.size() / 3u;
                for (uint16_t length : lengths)
                    n += length - 2u;
                return n;
            }
        };

        struct Mesh
        {
            bool ours = false;               // meshes of the textured kernel (entry 0xC) or the shadow floor's (0x10)
            uint32_t kernel = 0;             // 0xC or 0x10
            uint32_t qwc = 0;
            std::array<uint8_t, 32> head{};  // the stream's first bytes: a changed object is read again
            uint32_t table = 0;              // the guest address of VU 0x39's data (the GIF tags, then the slots)
            uint32_t slots = 0;              // material slots after the 7 quadwords at VU 0x39-0x3F
            uint32_t fanTag = 0;             // the guest address of VU 0x002's data: the clipped triangles' fan tag
            std::vector<Batch> batches;
        };

        std::unordered_map<uint32_t, Mesh> g_meshes; // by object address
        std::vector<int32_t> g_gameIds;              // VENDETTA_ARENA_GAMEIDS: objects left to the game (a test)
        uint32_t g_stress = 1, g_texScale = 1;       // VENDETTA_ARENA_STRESS / _TEXSCALE (speed tests)
        uint32_t g_checker = 0;                      // VENDETTA_ARENA_TESTTEX=checker[:N]: N-texel squares (a shimmer test)
        uint32_t g_split = 1;                        // VENDETTA_ARENA_SPLIT: each drawn triangle as N (a speed test)

        // Our copy of GS memory: the arena's part 1 replayed into it.
        GsScratch g_scratch; // the arena's uploads replayed (the blocks they wrote: low, high)
        std::unordered_map<uint64_t, uint32_t> g_images; // TEX0 (texture bits) -> host image id
        uint32_t g_nextImage = kImageIdBase;

        // ------------------------------------------------------------------ the mods' arenas (their data)

        // A mod arena replacing a game arena (mod.json "replace": {"arenas": {"Def Jam": "arenas/Ring"}}): its folder
        // holds model.arena (the game's arena format as the mod kit writes it: "DJARENA1", then the offsets and lengths of
        // the scene, its textures, the crowd's people and their clips, each part as the game keeps it) and an optional
        // textures\ folder (PNGs at any size; pictures.json names each one's GS address, else a PNG named "@<address>",
        // the address in hexadecimal). It keeps every part of the arena it was made from (it may empty one).
        // A piece's marks (the file's part -3, "DRAW"): how our code draws it, whatever the venue it was made from.
        // Every clock follows the match's step (0 paused, 0.45 in the slow motion), as the venues' own do.
        struct MarkFrame
        {
            uint32_t picture = 0, palette = 0; // its GS addresses (TBP, CBP)
            int32_t steps = 1;                 // how many steps it shows (the first frame one more, as the game's)
        };
        struct MarkCopy
        {
            float at[3] = {};        // a camera-facing piece's place for this copy
            float start = 0.0f;      // its flip clock's first value
            float clock = 0.0f;
        };
        // One material slot of a piece showing pictures in turn (a piece can have several: a big screen's)
        struct MarkFlip
        {
            uint32_t slot = 0, width = 0, height = 0, bpp = 0;
            float length = 0.0f, start = 0.0f, clock = 0.0f;
            std::vector<MarkFrame> frames;
            bool shown = false;     // a frame patched in (from the second picture on, as the game's)
            uint64_t shownTex0 = 0;
        };
        struct Mark
        {
            int32_t part = 0;
            enum class Blend { Solid, SeeThrough, Glow } blend = Blend::Solid;
            bool writesDepth = false;                // see-through with depth written (the Warehouse's way)
            bool scrolls = false;                    // its texture moves: (u, v) a step, wrapped 0-1
            float speed[2] = {}, counter[2] = {};
            bool slides = false;                     // it slides there and back along `unit` up to `distance`
            float unit[3] = {}, distance = 0.0f, slideSpeed = 0.0f, travelled = 0.0f;
            bool faces = false;                      // camera-facing: drawn at each copy, turned about y to the camera
            std::vector<MarkCopy> copies;
            std::vector<MarkFlip> flips;             // slots showing pictures in turn (camera-facing: the first, a
                                                     // clock a copy)
            uint32_t object = 0;                     // its object in the stand-in (0: not there)
        };

        struct ModArena
        {
            std::string what;                // "<mod>: <folder>", for messages
            std::filesystem::path folder;
            // where model.arena and textures\ are read: its own folder, or a standard arena's named in arena.json's "from
            // the game" (that arena's model, unchanged)
            std::filesystem::path modelFolder;
            bool standard = false;           // one the recomp brings (it means to have the made-from arena's sounds and fly-in)
            std::string standardName;        // a standard arena's place: its name (plainName), kept by a mod replacing it
            uint32_t newPlace = 0;           // a mod's new place: its number among the new places asked for, from 1
            uint32_t stage = 0;              // its Choose Stage stage: the game arena it replaces (0-11), or a new place (12 on)
            uint32_t venue = 0;              // the venue its file was made from: the one the game loads behind it
            std::vector<uint8_t> file;       // model.arena, read at the arena's load (only the current arena's kept)
            uint32_t scene = 0, sceneBytes = 0, textures = 0, texturesBytes = 0;
            uint32_t people = 0, peopleBytes = 0, clips = 0, clipsBytes = 0;
            // the stand-in in the store: the scene the game is given (kArenaScene, or the fuller list of parts after it
            // when the file leaves parts of its venue out), its bytes from kArenaScene, and the empty parts put in for
            // the ones left out (nothing drawn there)
            uint32_t sceneAt = 0, standInBytes = 0, emptyFrom = 0, emptyTo = 0;
            std::map<uint32_t, std::filesystem::path> pictures; // a texture's GS address (TBP) -> its PNG
            // arena.json: "sounds" (a game arena whose sound set it uses), "fly-in" (its camera path: {"frames",
            // "keys": [{"frame", "eye": [x, y, z], "target": [x, y, z], "roll", "fov"}]}); missing = the venue it was made from
            uint32_t soundsVenue = ~0u;
            // "sounds" as the game's pieces mixed: {"crowd", "arena sounds", "flex"}; a piece left out is the made-from
            // arena's
            enum class Flex { MadeFrom, Arena, Unused, NoWelcomeLine, Silent };
            bool mixed = false;
            int crowd = -1;              // 0 big, 1 small indoors, 2 small outdoors, 3 none; -1 the made-from arena's
            uint32_t arenaSounds = ~0u;  // the game arena whose own sounds (effects bank, floor, loop) it has; ~0u made-from
            Flex flex = Flex::MadeFrom;
            uint32_t flexArena = ~0u;    // Flex::Arena: the game arena his welcome line names
            uint32_t flexUnused = 0;     // Flex::Unused: which of his welcome lines no arena names (1, 2, 3: selectors 1, 3, 8)
            std::vector<uint8_t> flyIn; // the path as the game keeps it: {s32 last frame, u32 keys, keys of 0x24 bytes}
            // Choose Stage: picture.png (the big picture), thumbnail.png, name.png (the name strip), each optional
            uint32_t picture = 0, thumbnail = 0;
            std::filesystem::path name;
            bool isNew = false; // a new place on Choose Stage (stage 12 and on), not a replacement
            // arena.json's "from the game": a game arena (its stage, 0-11) named for the model (no model.arena: the game
            // loads that arena and draws it its own way, the mod's sounds and fly-in still used) and for each of Choose
            // Stage's pictures (that arena's own drawn there); ~0u = the mod's own
            bool gameModel = false;
            uint32_t gamePicture = ~0u, gameThumbnail = ~0u, gameName = ~0u;
            // the file's marks (part -3): every mesh part drawn by our code by its own marks (no mark = solid), the
            // venue's own scenery draws answered with nothing; none = drawn by part number as the venue draws it
            bool marked = false;
            std::vector<Mark> marks;
            // arena.json's "ring": the fight's ring described; none = the game's own square
            bool hasRing = false;
            vendetta_ring::Ring ring;
            // arena.json's "lights": the light sets, made into the game's own form ("LIT "); empty = the scene's own
            std::vector<uint8_t> lights;
            // arena.json's "cage" and "cell": {"colour": [r, g, b]}, what their steel is multiplied by here (128 = as it is)
            bool hasCageColour = false, hasCellColour = false;
            float cageColour[3] = {}, cellColour[3] = {};
            // arena.json's "walls": the outside walls and extra walls on the floor; none = the game's own
            bool hasWalls = false;
            vendetta_walls::Walls walls;
        };
        std::vector<ModArena> g_modArenas;
        ModArena *g_current = nullptr; // the mod arena loaded now (its stand-in in the store), or none
        ModArena *g_pending = nullptr; // Battle's next match: a mod arena made from another venue, that venue loaded
        ModArena *g_gameArena = nullptr; // this match's mod arena whose model is a game arena's (the game draws it)
        ModArena *inEffect() { return g_current ? g_current : g_gameArena; } // the mod arena whose sounds and fly-in apply
        bool g_fullStandIn = false;    // VENDETTA_ARENA_FULLSTANDIN: the stand-in keeps its triangles (the check)

        // A mod arena drawn by our code alone (always, except the check of a full stand-in: then the game draws it too)
        bool modOnly() { return g_current && !(g_fullStandIn && g_mode == Mode::Check); }

        // A game arena's name for messages (Choose Stage's), by its venue
        std::string venueName(uint32_t venue)
        {
            static const char *const names[] = {"The Bounty Club", "The Junkyard", "The Warehouse", "Grimeyville",
                                                "The Dragon House", "Da Bridge", "Club Luda", "The Face Club",
                                                "After Hours", "Sanctuary", "Def Jam", "Def Jam Vendetta"};
            return venue < 12u ? std::string(names[venue]) : "venue " + std::to_string(venue);
        }

        // Where our draw reads a mod arena's triangles: an address in its stand-in (the scene at kArenaScene, the crowd's
        // people at kCrowdPeople) is the same offset in the mod's file, whose triangles the stand-in leaves out; null
        // for anything else (guest memory).
        uint8_t *modBytes(uint32_t address, uint32_t bytes)
        {
            if (!g_current)
                return nullptr;
            ModArena &m = *g_current;
            auto in = [&](uint32_t base, uint32_t at, uint32_t size) -> uint8_t * {
                return address >= base && uint64_t(address - base) + bytes <= size ? m.file.data() + at + (address - base)
                                                                                     : nullptr;
            };
            if (uint8_t *p = in(vendetta_store::kArenaScene, m.scene, m.sceneBytes))
                return p;
            return in(kCrowd, m.people, m.peopleBytes);
        }

        struct Stats
        {
            uint64_t objects = 0, triangles = 0, clipped = 0, culled = 0, gameObjects = 0, badSlots = 0, skippedBatches = 0;
            uint64_t cutPieces = 0; // the pieces a mod arena's long triangles were cut into
        } g_stats;
        Clock::time_point g_lastStats = Clock::now();
        bool g_abOurs = false;

        // Main memory or the scratchpad (the venue routines build the matrix on the scratchpad's stack)
        const uint8_t *guest(const uint8_t *rdram, uint32_t address)
        {
            const uint8_t *p = getConstMemPtr(rdram, address);
            return p ? p : rdram + (address & PS2_RAM_MASK);
        }

        float readFloat(const uint8_t *rdram, uint32_t address)
        {
            float value;
            std::memcpy(&value, guest(rdram, address), sizeof(value));
            return value;
        }

        GSGpuRenderer *gpu() { return g_runtime ? g_runtime->gs().gpuRendererForSettings() : nullptr; }

        // ------------------------------------------------------------------ reading an object's stream

        // A batch: {bounding box (2 quadwords), {strips, loose, vertices, material slot}, vertices, strips, loose}.
        // Kernel 0xC: a vertex is 3 quadwords {(s, t, 1, 1), colour, position}; 0x10: 2 {(s, t, 1, 1), position}.
        bool readBatch(const uint8_t *d, uint32_t nq, uint32_t top, uint32_t stride, Batch &batch)
        {
            if (nq < 3)
                return false;
            uint32_t q2[4];
            std::memcpy(q2, d + 32, 16);
            std::memcpy(batch.boxMin, d, 16);
            std::memcpy(batch.boxMax, d + 16, 16);
            const uint32_t strips = q2[0], loose = q2[1], count = q2[2];
            batch.material = q2[3];
            const uint32_t bytes = nq * 16u;
            uint32_t w = 48u + count * 16u * stride;
            if (w > bytes)
                return false;
            batch.vertices.resize(count);
            for (uint32_t k = 0; k < count; ++k)
            {
                const uint8_t *v = d + 48u + k * 16u * stride;
                float st[4];
                std::memcpy(st, v, 16);
                Vertex &out = batch.vertices[k];
                out.s = st[0];
                out.t = st[1];
                out.sz = st[2];
                if (stride == 3u)
                    std::memcpy(out.rgba, v + 16, 16);
                else
                    std::fill(out.rgba, out.rgba + 4, 0.0f);
                std::memcpy(out.pos, v + 16u * (stride - 1u), 16);
            }
            const uint32_t first = top + 3u;
            auto index = [&](uint32_t address, uint16_t &out) {
                if (address < first || (address - first) % stride || (address - first) / stride >= count)
                    return false;
                out = static_cast<uint16_t>((address - first) / stride);
                return true;
            };
            for (uint32_t s = 0; s < strips; ++s)
            {
                if (w + 4u > bytes)
                    return false;
                uint32_t n;
                std::memcpy(&n, d + w, 4);
                w += 4u;
                if (w + 4u * n > bytes)
                    return false;
                std::vector<uint16_t> ix(n);
                std::vector<char> good(n);
                for (uint32_t i = 0; i < n; ++i)
                {
                    uint32_t a;
                    std::memcpy(&a, d + w + 4u * i, 4);
                    good[i] = index(a, ix[i]) ? 1 : 0;
                }
                w += 4u * n;
                // the strip, split where an index names no vertex (none does in the game's files)
                for (uint32_t i = 0; i < n;)
                {
                    uint32_t j = i;
                    while (j < n && good[j])
                        ++j;
                    if (j - i >= 3u)
                    {
                        batch.strips.insert(batch.strips.end(), ix.begin() + i, ix.begin() + j);
                        batch.lengths.push_back(static_cast<uint16_t>(j - i));
                    }
                    i = j + 1u;
                }
            }
            for (uint32_t l = 0; l < loose; ++l)
            {
                if (w + 12u > bytes)
                    return false;
                uint16_t ix[3];
                bool ok = true;
                for (uint32_t i = 0; i < 3; ++i)
                {
                    uint32_t a;
                    std::memcpy(&a, d + w + 4u * i, 4);
                    ok = index(a, ix[i]) && ok;
                }
                w += 12u;
                if (ok)
                    batch.loose.insert(batch.loose.end(), ix, ix + 3);
            }
            return true;
        }

        // The VIF1 stream at object + 0x80: the slot table's UNPACK at VU 0x39, and each batch (an UNPACK V4-32 to
        // VU 0 with FLG, then MSCALF). Batch k is at VU 0x200 (even) or 0x100 (odd), the kernel's double buffer.
        void readMesh(const uint8_t *rdram, uint32_t object, Mesh &mesh)
        {
            mesh.ours = false;
            mesh.kernel = 0;
            mesh.batches.clear();
            mesh.qwc = Ps2FastRead32(rdram, object);
            const uint32_t start = object + 0x80u;
            std::memcpy(mesh.head.data(), guest(rdram, start), mesh.head.size());
            const uint32_t end = start + mesh.qwc * 16u;
            const uint8_t *d = guest(rdram, 0);
            uint32_t o = start;
            uint32_t pending = 0, pendingQ = 0, k = 0;
            bool otherKernel = false;
            while (o + 4u <= end)
            {
                const uint32_t code = Ps2FastRead32(rdram, o);
                const uint32_t imm = code & 0xFFFFu, num = (code >> 16) & 0xFFu, cmd = (code >> 24) & 0x7Fu;
                o += 4u;
                if (cmd >= 0x60u)
                {
                    const uint32_t vn = (cmd >> 2) & 3u, vl = cmd & 3u, n = num ? num : 256u;
                    const uint32_t size = ((n * (vn + 1u) * (32u >> vl) / 8u) + 3u) & ~3u;
                    const uint32_t address = imm & 0x3FFu;
                    if (vn == 3u && vl == 0u)
                    {
                        if ((imm & 0x8000u) && address == 0u)
                        {
                            pending = o;
                            pendingQ = n;
                        }
                        else if (address == 2u && n == 1u)
                            mesh.fanTag = o;
                        else if (address == 0x39u && n > 7u)
                        {
                            mesh.table = o;
                            mesh.slots = n - 7u;
                        }
                    }
                    o += size;
                    continue;
                }
                uint32_t extra = 0;
                switch (cmd)
                {
                case 0x20: extra = 4; break;                    // STMASK
                case 0x30: case 0x31: extra = 16; break;        // STROW, STCOL
                case 0x4A: extra = (num ? num : 256u) * 8u; break; // MPG
                case 0x50: case 0x51: extra = (imm ? imm : 65536u) * 16u; break; // DIRECT, DIRECTHL
                case 0x14: case 0x15: case 0x17:                // MSCAL, MSCALF, MSCNT
                    if (cmd != 0x17 && imm != 0 && pending)
                    {
                        if ((imm != 0xCu && imm != 0x10u) || (mesh.kernel && imm != mesh.kernel))
                            otherKernel = true;
                        else
                        {
                            mesh.kernel = imm;
                            Batch batch;
                            batch.top = (k % 2u) ? 0x100u : 0x200u;
                            batch.data = pending;
                            batch.nq = pendingQ;
                            const uint8_t *own = modBytes(pending, pendingQ * 16u); // a mod's triangles
                            if (readBatch(own ? own : d + (pending & PS2_RAM_MASK), pendingQ, batch.top, imm == 0xCu ? 3u : 2u,
                                          batch))
                                mesh.batches.push_back(std::move(batch));
                            else
                                otherKernel = true;
                        }
                        ++k;
                        pending = 0;
                    }
                    break;
                case 0x00: case 0x01: case 0x02: case 0x03: case 0x04: case 0x05: case 0x06: case 0x07:
                case 0x10: case 0x11: case 0x13:
                    break;
                default:
                    otherKernel = true; // not a VIF code: not a stream we know
                    break;
                }
                if (otherKernel)
                    break;
                o += extra;
            }
            mesh.ours = !otherKernel && mesh.table != 0u; // none of its batches: an empty object (the mod kit writes some)
            // What the kernel reads as a batch's material: the latest write to that VU address, this batch's own data
            // or an earlier one's, else the slot table. A table longer than 0xC7 slots reaches VU 0x100, where the odd
            // batches are unpacked: 6 batches of The Dragon House and Club Luda read a slot an earlier batch overwrote
            // and draw with what is there (a crowd card's other picture), as on the PS2.
            for (size_t i = 0; i < mesh.batches.size(); ++i)
            {
                Batch &b = mesh.batches[i];
                const uint32_t a = b.material;
                b.slot = 0;
                for (size_t j = i + 1; j-- > 0;)
                    if (a >= mesh.batches[j].top && a < mesh.batches[j].top + mesh.batches[j].nq)
                    {
                        b.slot = mesh.batches[j].data + (a - mesh.batches[j].top) * 16u;
                        break;
                    }
                if (!b.slot && a >= 0x40u && a < 0x40u + mesh.slots)
                    b.slot = mesh.table + (a - 0x39u) * 16u;
            }
        }

        // A batch's material slot: in the slot table (the game writes there: the picture cards' frames), or where an earlier
        // batch's data lies (a mod's triangles: from its file)
        const uint8_t *slotBytes(const uint8_t *rdram, const Mesh &mesh, const Batch &batch)
        {
            const bool table = batch.slot >= mesh.table && batch.slot < mesh.table + 16u * (7u + mesh.slots);
            const uint8_t *own = table ? nullptr : modBytes(batch.slot, 16u);
            return own ? own : guest(rdram, batch.slot);
        }

        // A mod arena's object our draw can't read: skipped, never handed to the game's routine (it can't reach the store
        // above 32 MB: it would send whatever lies at the address cut to 32 MB). One line each (mods.log).
        void skipUnreadable(const uint8_t *rdram, uint32_t object, const char *what)
        {
            static std::unordered_set<uint64_t> told;
            const uint32_t scene = Ps2FastRead32(rdram, kScenePointer);
            int32_t id = INT32_MIN;
            const uint32_t count = std::min<uint32_t>(Ps2FastRead32(rdram, scene), 4096u);
            for (uint32_t i = 0; i < count && id == INT32_MIN; ++i)
            {
                const uint32_t entry = scene + 0x14u + 8u * i;
                if (entry + 4u + Ps2FastRead32(rdram, entry + 4u) == object)
                    id = static_cast<int32_t>(Ps2FastRead32(rdram, entry));
            }
            if (!told.insert((uint64_t(reinterpret_cast<uintptr_t>(g_current)) << 32) ^ object).second)
                return;
            char where[64];
            if (id != INT32_MIN)
                std::snprintf(where, sizeof(where), " (part %d at 0x%x)", id, object);
            else
                std::snprintf(where, sizeof(where), " at 0x%x (not in the scene's list)", object);
            vendetta_mods::problem() << "[arenas] " << (g_current ? g_current->what : std::string("?")) << ": " << what
                                     << where << " can't be read by our draw: left out" << std::endl;
        }

        Mesh &meshFor(const uint8_t *rdram, uint32_t object)
        {
            Mesh &mesh = g_meshes[object];
            const uint32_t qwc = Ps2FastRead32(rdram, object);
            if (mesh.qwc != qwc || std::memcmp(mesh.head.data(), guest(rdram, object + 0x80u), mesh.head.size()) != 0)
            {
                readMesh(rdram, object, mesh);
                if (g_log)
                {
                    size_t tris = 0, verts = 0;
                    for (const Batch &b : mesh.batches)
                    {
                        tris += b.triangles();
                        verts += b.vertices.size();
                    }
                    std::cerr << "[arenas] object 0x" << std::hex << object << std::dec << ": "
                              << (mesh.ours ? "ours" : "the game's (another kernel)") << ", " << mesh.batches.size()
                              << " batches, " << verts << " vertices, " << tris << " triangles" << std::endl;
                }
            }
            return mesh;
        }

        bool inScene(const uint8_t *rdram, uint32_t object)
        {
            const uint32_t scene = Ps2FastRead32(rdram, kScenePointer);
            if (g_current && scene == g_current->sceneAt)
                return object >= vendetta_store::kArenaScene &&
                       object < vendetta_store::kArenaScene + g_current->standInBytes;
            return scene && object >= scene && object < scene + kSceneBytes;
        }

        // One of the empty parts a mod arena's stand-in has for a part of its venue the file leaves out: drawn as nothing
        bool emptyPart(uint32_t object)
        {
            return g_current && object >= g_current->emptyFrom && object < g_current->emptyTo;
        }

        // ------------------------------------------------------------------ the textures

        // The arena's part 1 (GIF A+D BITBLTBUF / TRXPOS / TRXREG / TRXDIR + IMAGE, per texture and per CLUT) written
        // into our copy of GS memory the way the GS lays it out.
        void replayUploads(const uint8_t *data, uint32_t bytes)
        {
            const uint32_t uploads = g_scratch.replay(data, bytes);
            if (g_log)
                std::cerr << "[arenas] textures: " << uploads << " uploads replayed, blocks 0x" << std::hex << g_scratch.low
                          << "-0x" << g_scratch.high << std::dec << std::endl;
        }

        bool decode(uint64_t tex0, std::vector<uint32_t> &rgba, uint32_t &w, uint32_t &h)
        {
            return g_scratch.decode(tex0, rgba, w, h);
        }

        constexpr uint32_t kShadowBlock = 0x2C00u; // the shadow picture the set-up draws (GS block): no arena texture reaches it

        // The GS blocks one upload writes, widened into [first, end): its rectangle walked block by block through the
        // format's page (32 blocks: CT32 / CT24 and T8 laid out 8 x 4, CT16 / CT16S and T4 4 x 8). False for a format
        // the arenas don't use.
        bool rectBlocks(uint32_t dbp, uint32_t dbw, uint32_t psm, uint32_t x, uint32_t y, uint32_t w, uint32_t h,
                        uint32_t &first, uint32_t &end)
        {
            static const uint8_t wide[32] = {0, 1, 4, 5, 16, 17, 20, 21, 2, 3, 6, 7, 18, 19, 22, 23,
                                             8, 9, 12, 13, 24, 25, 28, 29, 10, 11, 14, 15, 26, 27, 30, 31};
            static const uint8_t tall[32] = {0, 2, 8, 10, 1, 3, 9, 11, 4, 6, 12, 14, 5, 7, 13, 15,
                                             16, 18, 24, 26, 17, 19, 25, 27, 20, 22, 28, 30, 21, 23, 29, 31};
            uint32_t bw, bh, cols;
            const uint8_t *table;
            switch (psm)
            {
            case 0x00: case 0x01: bw = 8u; bh = 8u; cols = 8u; table = wide; break;   // a page 64 x 32
            case 0x13: bw = 16u; bh = 16u; cols = 8u; table = wide; break;            // 128 x 64
            case 0x02: case 0x0A: bw = 16u; bh = 8u; cols = 4u; table = tall; break;  // 64 x 64
            case 0x14: bw = 32u; bh = 16u; cols = 4u; table = tall; break;            // 128 x 128
            default: return false;
            }
            if (w == 0u || h == 0u)
                return true;
            const uint32_t rows = 32u / cols, pagesWide = std::max(1u, dbw * 64u / (bw * cols));
            for (uint32_t by = y / bh; by <= (y + h - 1u) / bh; ++by)
                for (uint32_t bx = x / bw; bx <= (x + w - 1u) / bw; ++bx)
                {
                    const uint32_t page = (by / rows) * pagesWide + bx / cols;
                    const uint32_t block = dbp + page * 32u + table[(by % rows) * cols + bx % cols];
                    first = std::min(first, block);
                    end = std::max(end, block + 1u);
                }
            return true;
        }

        // The GS blocks a part 1's uploads write, [first, end). False for none, or a format the arenas don't use.
        bool uploadBlocks(const uint8_t *data, uint32_t bytes, uint32_t &first, uint32_t &end)
        {
            first = 0x4000u;
            end = 0u;
            uint32_t dbp = 0, dbw = 0, dpsm = 0, dsax = 0, dsay = 0, rrw = 0, rrh = 0, o = 0;
            while (o + 16u <= bytes)
            {
                uint64_t lo, hi;
                std::memcpy(&lo, data + o, 8);
                std::memcpy(&hi, data + o + 8, 8);
                o += 16u;
                const uint32_t nloop = static_cast<uint32_t>(lo & 0x7FFFu), flg = static_cast<uint32_t>((lo >> 58) & 3u);
                const uint32_t nreg = static_cast<uint32_t>((lo >> 60) & 0xFu) ? static_cast<uint32_t>((lo >> 60) & 0xFu) : 16u;
                if (flg == 0u)
                {
                    for (uint32_t i = 0; i < nloop * nreg && o + 16u <= bytes; ++i, o += 16u)
                    {
                        if (((hi >> (4u * (i % nreg))) & 0xFu) != 0xEu)
                            continue;
                        uint64_t value, reg;
                        std::memcpy(&value, data + o, 8);
                        std::memcpy(&reg, data + o + 8, 8);
                        if ((reg & 0xFFu) == 0x50u)
                        {
                            dbp = static_cast<uint32_t>((value >> 32) & 0x3FFFu);
                            dbw = static_cast<uint32_t>((value >> 48) & 0x3Fu);
                            dpsm = static_cast<uint32_t>((value >> 56) & 0x3Fu);
                        }
                        else if ((reg & 0xFFu) == 0x51u)
                        {
                            dsax = static_cast<uint32_t>((value >> 32) & 0x7FFu);
                            dsay = static_cast<uint32_t>((value >> 48) & 0x7FFu);
                        }
                        else if ((reg & 0xFFu) == 0x52u)
                        {
                            rrw = static_cast<uint32_t>(value & 0xFFFu);
                            rrh = static_cast<uint32_t>((value >> 32) & 0xFFFu);
                        }
                    }
                }
                else if (flg == 1u) // REGLIST: nloop x nreg doublewords
                    o += (nloop * nreg * 8u + 15u) & ~15u;
                else // IMAGE (and DISABLE, the same): the data of the transfer the registers set up
                {
                    if (!rectBlocks(dbp, dbw, dpsm, dsax, dsay, rrw, rrh, first, end))
                        return false;
                    o += nloop * 16u;
                }
                if (lo & 0x8000u)
                    break; // EOP
            }
            return first < end;
        }

        // The host image for a TEX0 (decoded on first use), 0 when there is none.
        uint32_t imageFor(uint64_t tex0)
        {
            // the bits that pick the texels and colours (not TCC / TFX / CLD)
            const uint64_t key = tex0 & ((0x3FFFFFFFFull) | (0x3FFFull << 37) | (0xFull << 51) | (1ull << 55) | (0x1Full << 56));
            auto found = g_images.find(key);
            if (found != g_images.end())
                return found->second;
            GSGpuRenderer *renderer = gpu();
            std::vector<uint32_t> rgba;
            uint32_t w = 0, h = 0;
            uint32_t id = 0;
            bool own = false; // a mod's PNG: any size
            if (renderer && g_current)
            {
                const auto png = g_current->pictures.find(static_cast<uint32_t>(tex0 & 0x3FFFu));
                std::vector<uint8_t> bytes;
                if (png != g_current->pictures.end() && vendetta_mods::readWhole(png->second, bytes))
                {
                    if (gsDecodePicture(bytes.data(), bytes.size(), 0, 0, rgba, w, h))
                    {
                        for (uint32_t &c : rgba) // PNG alpha (255 = solid) to the GS's (128 = solid)
                            c = (c & 0x00FFFFFFu) | ((((c >> 24) * 128u + 127u) / 255u) << 24);
                        own = true;
                    }
                    else
                        vendetta_mods::problem() << "[arenas] " << g_current->what << ": " << png->second.filename().string()
                                                 << " can't be read as a picture: the model file's own texture is used"
                                                 << std::endl;
                }
            }
            if (renderer && (own || decode(tex0, rgba, w, h)))
            {
                if (g_texScale > 1u && !own)
                {
                    gsResizePicture(rgba, w, h, w * g_texScale, h * g_texScale);
                    w *= g_texScale;
                    h *= g_texScale;
                }
                // the finest detail a texture can have: every other square of N texels at half brightness (the alpha,
                // and so the see-through parts, kept)
                if (g_checker)
                    for (uint32_t y = 0; y < h; ++y)
                        for (uint32_t x = 0; x < w; ++x)
                            if (((x / g_checker) ^ (y / g_checker)) & 1u)
                            {
                                uint32_t &c = rgba[size_t(y) * w + x];
                                c = (c & 0xFF000000u) | ((c >> 1) & 0x007F7F7Fu);
                            }
                id = g_nextImage++;
                renderer->setHostImage(id, w, h, std::move(rgba));
            }
            g_images[key] = id;
            if (g_log)
                std::cerr << "[arenas] texture TBP 0x" << std::hex << (tex0 & 0x3FFFu) << " PSM 0x" << ((tex0 >> 20) & 0x3F)
                          << std::dec << " " << w << "x" << h << (id ? ": host image" : ": the game's") << std::endl;
            return id;
        }

        void dropImages()
        {
            if (GSGpuRenderer *renderer = gpu())
                for (const auto &[key, id] : g_images)
                    if (id)
                        renderer->dropHostImage(id);
            g_images.clear();
        }

        // ------------------------------------------------------------------ the draw

        // The game's VU1 kernel, step for step (overlay A, kernel 0xC; overlay C, kernel 0x10, clips the same way), so
        // each triangle comes out as the game's does: drawn as it is, skipped, or cut and sent as a fan.
        //   the transform loop: p = position x M, Q = 1 / p.w, (x, y) = p.xy x Q, ST = (s, t, z, Q), colour x scale
        //   per triangle: every corner past the near limit (p.z > 1048574, VU 0x34.z): skipped; any corner past it:
        //   cut at it (edges a-b, b-c, c-a; VU 0x25F8), then to the screen; a corner more than 2047 from the centre
        //   (VU 0x33.w): cut to the screen (0x2588); else drawn. Cutting to the screen (0x2B10): four passes, y >= -112,
        //   y <= 112, x >= -256, x <= 256 about 2048 (VU 0x35-0x38), each edge from its first corner; the result goes
        //   out as a fan (the tag at VU 0x002) before the batch's strips. All in floats in the kernel's order (the
        //   recomp's VU1 rounds as IEEE floats, one rounding per step).

        constexpr float kNearZ = 1048574.0f;   // VU 0x34.z
        constexpr float kGuard = 2047.0f;      // VU 0x33.w
        constexpr float kHalfW = 256.0f;       // VU 0x37 / 0x38: x -256 / +256 about 2048
        constexpr float kHalfH = 112.0f;       // VU 0x35 / 0x36: y -112 / +112

        enum class BatchPath
        {
            Skip,  // nothing of it drawn
            Fast,  // every triangle drawn as it is, untested
            Slow,  // each triangle tested: drawn, skipped or cut
        };

        // The kernel's first step (overlay A 0x0060-0x06D0): the batch's bounding box, its 8 corners transformed
        // and tested in two groups of 4 (CLIP's flags hold the last 4): a corner past the far end (z < 0) or every
        // corner past the near limit: skipped; a corner past the near limit: Slow; then each screen edge in turn
        // (y -112, y +112, x -256, x +256): every corner beyond it: skipped, some: the guard band test; all within the
        // screen: Fast; the guard band (2047): a corner beyond it: Slow, else Fast.
        BatchPath boxTest(const float *lo, const float *hi, const float *m)
        {
            const float corner[8][4] = {
                {lo[0], lo[1], lo[2], lo[3]}, {hi[0], hi[1], hi[2], hi[3]},
                {lo[0], hi[1], lo[2], lo[3]}, {hi[0], lo[1], hi[2], hi[3]},
                {lo[0], lo[1], hi[2], lo[3]}, {hi[0], hi[1], lo[2], hi[3]},
                {lo[0], hi[1], hi[2], lo[3]}, {hi[0], lo[1], lo[2], hi[3]},
            };
            float sx[8], sy[8], sz[8];
            for (int c = 0; c < 8; ++c)
            {
                float p[4];
                for (int j = 0; j < 4; ++j)
                    p[j] = corner[c][0] * m[j] + corner[c][1] * m[4 + j] + corner[c][2] * m[8 + j] + corner[c][3] * m[12 + j];
                const float q = vuDiv(1.0f, p[3]);
                sx[c] = p[0] * q - 2048.0f;
                sy[c] = p[1] * q - 2048.0f;
                sz[c] = p[2];
            }
            auto group = [&](int first, float w, uint32_t bit, bool &all, bool &any) {
                all = true;
                any = false;
                for (int c = first; c < first + 4; ++c)
                {
                    const bool out = (clipFlags(sx[c], sy[c], sz[c], w) & bit) != 0u;
                    all = all && out;
                    any = any || out;
                }
            };
            bool allA, anyA, allB, anyB;
            group(0, 0.0f, 0x20u, allA, anyA); // z-: past the far end
            if (anyA)
                return BatchPath::Skip;
            group(4, 0.0f, 0x20u, allB, anyB);
            if (anyB)
                return BatchPath::Skip;
            group(0, kNearZ, 0x10u, allA, anyA); // z+: past the near limit
            group(4, kNearZ, 0x10u, allB, anyB);
            if (allA)
            {
                if (allB)
                    return BatchPath::Skip;
                if (anyB)
                    return BatchPath::Slow;
            }
            else if (anyA || anyB)
                return BatchPath::Slow;
            const struct
            {
                float w;
                uint32_t bit;
            } edges[4] = {{-kHalfH, 0x08u}, {kHalfH, 0x04u}, {-kHalfW, 0x02u}, {kHalfW, 0x01u}};
            bool guard = false;
            for (const auto &edge : edges)
            {
                group(0, edge.w, edge.bit, allA, anyA);
                group(4, edge.w, edge.bit, allB, anyB);
                if (allA && allB)
                    return BatchPath::Skip;
                if (anyA || anyB)
                {
                    guard = true;
                    break;
                }
            }
            if (!guard)
                return BatchPath::Fast;
            for (int c = 0; c < 8; ++c)
                if (clipFlags(sx[c], sy[c], sz[c], kGuard) & 0x0Fu)
                    return BatchPath::Slow;
            return BatchPath::Fast;
        }

        // One vertex after the transform loop
        struct Corner
        {
            float st[4];   // (s, t, z, Q)
            float col[4];  // colour x scale
            float p[4];    // clip space
            float x, y;    // p.xy x Q
            bool pastNear, guard;
            float at[3];   // the place in the world (a mod arena's long triangles cut by their length)
        };

        // One vertex in the clipper's buffer (VU 3 / 27): STQ, the colour, (x - 2048, y - 2048, z, w)
        struct ClipVertex
        {
            float stq[4], col[4], pos[4];
        };

        ClipVertex fromCorner(const Corner &c)
        {
            ClipVertex v;
            v.stq[0] = c.st[0] * c.st[3];
            v.stq[1] = c.st[1] * c.st[3];
            v.stq[2] = c.st[2] * c.st[3];
            v.stq[3] = c.st[3];
            std::copy(c.col, c.col + 4, v.col);
            v.pos[0] = c.x - 2048.0f;
            v.pos[1] = c.y - 2048.0f;
            v.pos[2] = c.p[2];
            v.pos[3] = c.p[3];
            return v;
        }

        // (b - a) x t + a on each lane, as SUB, MULq, ADD
        void lerp4(const float *a, const float *b, float t, float *out)
        {
            for (int k = 0; k < 4; ++k)
            {
                const float d = b[k] - a[k];
                const float dt = d * t;
                out[k] = dt + a[k];
            }
        }

        // The near limit over a triangle's edges a-b, b-c, c-a; returns the vertices written
        int clipNear(const Corner *const corner[3], ClipVertex *out)
        {
            int n = 0;
            for (int e = 0; e < 3; ++e)
            {
                const Corner &a = *corner[e], &b = *corner[(e + 1) % 3];
                if (!a.pastNear)
                    out[n++] = fromCorner(a);
                if (a.pastNear == b.pastNear)
                    continue;
                const float num = kNearZ - a.p[2];
                const float t = vuDiv(num, b.p[2] - a.p[2]);
                float p[4], col[4], st[4];
                lerp4(a.p, b.p, t, p);
                lerp4(a.col, b.col, t, col);
                lerp4(a.st, b.st, t, st);
                const float q = vuDiv(1.0f, p[3]);
                ClipVertex &v = out[n++];
                const float px = p[0] * q, py = p[1] * q;
                v.pos[0] = px - 2048.0f;
                v.pos[1] = py - 2048.0f;
                v.pos[2] = p[2];
                v.pos[3] = p[3];
                v.stq[0] = st[0] * q;
                v.stq[1] = st[1] * q;
                v.stq[2] = st[2] * q;
                v.stq[3] = st[3];
                std::copy(col, col + 4, v.col);
            }
            return n;
        }

        // One pass of the screen cut: lane `axis` of pos against `plane` (outside: beyond it, away from the centre)
        int clipPass(const ClipVertex *in, int n, ClipVertex *out, int axis, float plane)
        {
            const float limit = std::fabs(plane);
            auto outside = [&](const ClipVertex &v) { return plane < 0.0f ? v.pos[axis] < -limit : v.pos[axis] > limit; };
            int m = 0;
            for (int i = 0; i < n; ++i)
            {
                const ClipVertex &cur = in[i], &next = in[(i + 1) % n];
                const bool curOut = outside(cur), nextOut = outside(next);
                if (curOut && nextOut)
                    continue;
                if (!curOut)
                    out[m++] = cur;
                if (curOut == nextOut)
                    continue;
                const float num = plane - cur.pos[axis];
                const float t = vuDiv(num, next.pos[axis] - cur.pos[axis]);
                ClipVertex &v = out[m++];
                lerp4(cur.stq, next.stq, t, v.stq);
                lerp4(cur.col, next.col, t, v.col);
                lerp4(cur.pos, next.pos, t, v.pos);
            }
            return m;
        }

        // A triangle cut as the game cuts it (near limit if any corner is past it, then the screen): the fan's
        // vertices as GS words appended to out; returns how many
        uint32_t clipTriangle(const Corner &a, const Corner &b, const Corner &c, std::vector<uint64_t> &out)
        {
            ClipVertex one[16], two[16];
            const Corner *const corners[3] = {&a, &b, &c};
            int n;
            if (a.pastNear || b.pastNear || c.pastNear)
                n = clipNear(corners, one);
            else
            {
                one[0] = fromCorner(a);
                one[1] = fromCorner(b);
                one[2] = fromCorner(c);
                n = 3;
            }
            if (n)
                n = clipPass(one, n, two, 1, -kHalfH);
            if (n)
                n = clipPass(two, n, one, 1, kHalfH);
            if (n)
                n = clipPass(one, n, two, 0, -kHalfW);
            if (n)
                n = clipPass(two, n, one, 0, kHalfW);
            for (int i = 0; i < n; ++i)
            {
                const ClipVertex &v = one[i];
                uint32_t sb, tb, qb;
                std::memcpy(&sb, &v.stq[0], 4);
                std::memcpy(&tb, &v.stq[1], 4);
                std::memcpy(&qb, &v.stq[2], 4);
                out.push_back(uint64_t(sb) | (uint64_t(tb) << 32)); // ST: S, T, Q
                out.push_back(uint64_t(qb));
                auto byte = [](float c) { return uint64_t(uint32_t(ftoi(c, 1.0)) & 0xFFu); };
                out.push_back(byte(v.col[0]) | (byte(v.col[1]) << 32)); // RGBAQ
                out.push_back(byte(v.col[2]) | (byte(v.col[3]) << 32));
                const float x = v.pos[0] + 2048.0f, y = v.pos[1] + 2048.0f, z = v.pos[2] + 0.0f;
                out.push_back(uint64_t(uint32_t(ftoi(x, 16.0)) & 0xFFFFu) |
                              (uint64_t(uint32_t(ftoi(y, 16.0)) & 0xFFFFu) << 32)); // XYZF2
                out.push_back(uint64_t(uint32_t(ftoi(z, 16.0)) & 0x0FFFFFF0u));
            }
            return n >= 3 ? static_cast<uint32_t>(n) : 0u;
        }

        // A vertex drawn as it is (the kernel's output loop): ST = (s, t, z) x Q, the colour truncated, XYZF2 =
        // FTOI4(x, y, p.z)
        void packCorner(uint64_t *out, const Corner &c)
        {
            const float sq = c.st[0] * c.st[3], tq = c.st[1] * c.st[3], q = c.st[2] * c.st[3];
            uint32_t sb, tb, qb;
            std::memcpy(&sb, &sq, 4);
            std::memcpy(&tb, &tq, 4);
            std::memcpy(&qb, &q, 4);
            out[0] = uint64_t(sb) | (uint64_t(tb) << 32);
            out[1] = uint64_t(qb);
            auto byte = [](float v) { return uint64_t(uint32_t(ftoi(v, 1.0)) & 0xFFu); };
            out[2] = byte(c.col[0]) | (byte(c.col[1]) << 32);
            out[3] = byte(c.col[2]) | (byte(c.col[3]) << 32);
            out[4] = uint64_t(uint32_t(ftoi(c.x, 16.0)) & 0xFFFFu) | (uint64_t(uint32_t(ftoi(c.y, 16.0)) & 0xFFFFu) << 32);
            out[5] = uint64_t(uint32_t(ftoi(c.p[2], 16.0)) & 0x0FFFFFF0u);
        }

        // VENDETTA_ARENADRAW=flip: which draw is on, F9 to swap
        bool g_flipOurs = true;
        bool g_flipTitled = false;

#if defined(_WIN32)
        void showFlipInTitle(bool ours)
        {
            showInTitle(L" | Arena: ", ours ? L"ours (F9: the game's)" : L"the game's (F9: ours)");
        }
#endif

        bool flipNow()
        {
#if defined(_WIN32)
            static auto lastPoll = Clock::now();
            static bool wasDown = false;
            const auto now = Clock::now();
            if (!g_flipTitled)
            {
                g_flipTitled = true;
                showFlipInTitle(g_flipOurs);
            }
            if (now - lastPoll >= std::chrono::milliseconds(30))
            {
                lastPoll = now;
                const bool down = (GetAsyncKeyState(VK_F9) & 0x8000) != 0 && ourWindowInFront();
                if (down && !wasDown)
                {
                    g_flipOurs = !g_flipOurs;
                    std::cerr << "[arenas] F9: " << (g_flipOurs ? "ours" : "the game's") << std::endl;
                    showFlipInTitle(g_flipOurs);
                }
                wasDown = down;
            }
#endif
            return g_flipOurs;
        }

        bool oursNow()
        {
            if (g_mode == Mode::Flip)
                return flipNow();
            if (g_mode != Mode::Ab)
                return true;
            const double t = std::chrono::duration<double>(Clock::now() - g_start).count();
            const bool ours = static_cast<int64_t>(t / g_abSeconds) % 2 == 1;
            if (ours != g_abOurs)
            {
                g_abOurs = ours;
                std::cerr << "[arenas] ab " << t << " s: " << (ours ? "ours" : "the game's") << std::endl;
            }
            return ours;
        }

        std::vector<GsTriangle> g_ourTriangles;
        struct CheckStats
        {
            uint64_t objects = 0, exact = 0, gameTris = 0, ourTris = 0, matched = 0;
        } g_check;
        int g_checkReports = 0;

        // The game's VU1 output for an object arrives partly during the next object's draw: the check collects every
        // path 1 triangle of a window of draws, and each of ours is looked up among this window's and the next one's.
        std::vector<GsTriangle> g_gameWindow, g_gamePrevious, g_ourWindow, g_ourPrevious;
        struct TriangleSource
        {
            uint32_t object, ra, call, a1, a2;
        };
        std::vector<TriangleSource> g_ourWindowObject, g_ourPreviousObject;
        bool g_checkStarted = false;

        bool markCheck();

        void gifTap(void *, uint8_t path, const uint8_t *data, uint32_t bytes)
        {
            (void)path; // every path: ours must be among what the game drew
            if (markCheck())
            {
                // every packet read (the state it sets); the triangles kept while a scenery draw of the venue runs
                g_markGameReader.track = true;
                g_markGameReader.out = g_sceneryTap ? &g_markGame : nullptr;
                g_markGameReader.feed(data, bytes);
                return;
            }
            if (!g_checkStarted)
                return;
            GsReader reader;
            reader.out = &g_gameWindow;
            reader.feed(data, bytes);
        }

        // One whole GIF packet (EOP on its last tag) into the game's GS stream, in order.
        void send(Packet &packet)
        {
            if (packet.q.empty())
                return;
            packet.end();
            if (g_mode == Mode::Check && g_markCollecting)
            {
                g_markOurReader.track = true;
                g_markOurReader.out = &g_markOurs;
                g_markOurReader.feed(reinterpret_cast<const uint8_t *>(packet.q.data()), static_cast<uint32_t>(packet.q.size() * 8u));
            }
            else if (g_mode == Mode::Check)
            {
                GsReader reader;
                reader.out = &g_ourTriangles;
                reader.feed(reinterpret_cast<const uint8_t *>(packet.q.data()), static_cast<uint32_t>(packet.q.size() * 8u));
            }
            else
                g_runtime->memory().submitChainGif(reinterpret_cast<const uint8_t *>(packet.q.data()),
                                                   static_cast<uint32_t>(packet.q.size() * 8u));
            packet.q.clear();
            packet.lastTag = SIZE_MAX;
        }

        // An object drawn by us, from what the game put into its VU area (object + 0xB0 = VU 0x39 onwards) for this
        // draw. Kernel 0xC: the GIF tags at 0x39 / 0x3A, the matrix at 0x3B-0x3E, the colour scale at 0x3F, the slots
        // {TEX0, register} from 0x40. Kernel 0x10 (the shadow floor, object 99): TEX0 at 0x39 (the shadow picture),
        // the colour at 0x3A (integers), the camera matrix at 0x3B-0x3E, the shadow matrix at 0x3F-0x42 (s, t =
        // (p x it).xy / w), the GIF tags at 0x43 / 0x44.
        // A marked piece's draw: its own matrix and colour scale (not the ones the game wrote into the object), a flip's
        // picture in one slot, the blend bit (ABE) from its marks and context 2 (a file's tag can't change them)
        struct DrawWith
        {
            const float *matrix = nullptr, *scale = nullptr;
            const std::vector<std::pair<uint32_t, uint64_t>> *slots = nullptr; // {a slot's guest address, its TEX0}
            int abe = -1;          // 0 / 1; -1: the tag's
            // what is in the camera's way left out (vendetta_cutaway.cpp); a piece fading: a see-through part or a glow is
            // drawn in its place, fainter; a solid one is left out too, and drawn by a later pass (`fading`: only those,
            // blended by how far they have faded)
            bool cut = false, fading = false;
            enum class Look { Solid, SeeThrough, Glow } look = Look::Solid;
            bool gameTextures = false; // a game arena's: the textures the game uploaded, not host images
        };

        // The VU's rounding (toward zero) while our draw does the kernel's maths, the caller's after
        // A mod arena's long triangles cut before they go to the GS. The GS is given each corner's depth as the distance
        // itself (Z = 2^20 - 128 x distance, not divided) and spreads it evenly across the triangle on the screen; the
        // true distance is not even across the screen (1 / distance is), so inside a triangle the depth comes out too far,
        // never too near, the more so the more its far corner is further than its near one: a long piece lying on a
        // surface (a barrier's foot on the floor, the cage's bar on the mat) loses to it from some angles. So a triangle on
        // the screen is halved at its longest side while that side is longer than max(kCutShort, kCutShare x its nearest
        // corner's distance), as the cage's and the cell's draw does. Only a mod's arena (the game's own are drawn as the
        // game draws them, and the check compares those); its shadow floor is cut by the same rule, so its pieces stay the
        // floor's own and the shadows' depth test (equal) still finds them.
        constexpr float kCutShort = 8.0f, kCutShare = 0.15f, kCutClose = 2.0f;
        constexpr int kCutMost = 256; // the most pieces one triangle becomes

        void drawOurs(uint8_t *rdram, const Mesh &mesh, bool scrolled, float du, float dv, const DrawWith *with = nullptr,
                      bool cutLong = false)
        {
            const VuRounding rounding;
            const bool shadow = mesh.kernel == 0x10u;
            auto vu = [&](uint32_t address) { return mesh.table + (address - 0x39u) * 16u; };
            float m[16], m2[16] = {}, scale[4] = {};
            for (int i = 0; i < 16; ++i)
                m[i] = with && with->matrix ? with->matrix[i] : readFloat(rdram, vu(0x3Bu) + 4u * i);
            if (shadow)
                for (int i = 0; i < 16; ++i)
                    m2[i] = readFloat(rdram, vu(0x3Fu) + 4u * i);
            else
                for (int i = 0; i < 4; ++i)
                    scale[i] = with && with->scale ? with->scale[i] : readFloat(rdram, vu(0x3Fu) + 4u * i);
            float shadowColour[4] = {};
            if (shadow)
                for (int i = 0; i < 4; ++i)
                    shadowColour[i] = static_cast<float>(Ps2FastRead32(rdram, vu(0x3Au) + 4u * i) & 0xFFu);

            uint64_t tagLo;
            std::memcpy(&tagLo, guest(rdram, vu(shadow ? 0x43u : 0x39u)), 8); // the strips' GIF tag
            // a marked piece: ABE from its marks, context 2
            auto marked = [&](uint64_t bits) {
                return with && with->abe >= 0 ? (bits & ~0x40ull) | (with->abe ? 0x40ull : 0ull) | 0x200ull : bits;
            };
            const uint64_t primBits = marked(((tagLo >> 47) & 0x7FFull) & ~7ull); // IIP TME FGE ABE AA1 FST CTXT FIX
            const uint64_t prim = primBits | 3ull;                                 // triangles
            uint64_t fanLo = 0;
            if (mesh.fanTag)
                std::memcpy(&fanLo, guest(rdram, mesh.fanTag), 8);
            const uint64_t fanPrim = mesh.fanTag ? marked((fanLo >> 47) & 0x7FFull) : (primBits | 5ull); // the fan's PRIM

            const bool host = !g_vramTextures && gpu() != nullptr && !(with && with->gameTextures);
            // kept from draw to draw (the game thread only): no allocation once they have grown
            static Packet packet;
            static std::vector<uint64_t> verts, packed, stripWords, fanWords;
            static std::vector<uint32_t> stripTags, fanTags;
            static std::vector<Corner> corners;
            uint64_t lastTex0 = 0, lastReg = 0; // the TEX0 the GS holds after our last batch
            // VENDETTA_ARENA_SPLIT (a speed test): a drawn triangle as N, its edge a-b cut in N, each new corner
            // worked out from clip space like a real vertex
            auto splitTriangle = [&](const Corner &a, const Corner &b, const Corner &c) {
                auto between = [&](float f) {
                    Corner v;
                    for (int j = 0; j < 4; ++j)
                    {
                        v.p[j] = a.p[j] + (b.p[j] - a.p[j]) * f;
                        v.col[j] = a.col[j] + (b.col[j] - a.col[j]) * f;
                    }
                    for (int j = 0; j < 3; ++j)
                        v.st[j] = a.st[j] + (b.st[j] - a.st[j]) * f;
                    v.st[3] = vuDiv(1.0f, v.p[3]);
                    v.x = v.p[0] * v.st[3];
                    v.y = v.p[1] * v.st[3];
                    v.pastNear = v.guard = false;
                    return v;
                };
                uint64_t words[18];
                for (uint32_t i = 0; i < g_split; ++i)
                {
                    packCorner(words, c);
                    packCorner(words + 6, between(float(i) / float(g_split)));
                    packCorner(words + 12, between(float(i + 1) / float(g_split)));
                    verts.insert(verts.end(), words, words + 18);
                }
                g_stats.triangles += g_split;
            };
            for (const Batch &batch : mesh.batches)
            {
                if (batch.lengths.empty() && batch.loose.empty())
                    continue;
                uint64_t tex0, reg;
                if (shadow)
                {
                    std::memcpy(&tex0, guest(rdram, vu(0x39u)), 8);
                    reg = 0x07u;
                }
                else
                {
                    if (!batch.slot)
                    {
                        ++g_stats.badSlots;
                        continue;
                    }
                    const uint8_t *slot = slotBytes(rdram, mesh, batch);
                    std::memcpy(&tex0, slot, 8);
                    std::memcpy(&reg, slot + 8, 8);
                    if (with && with->slots)
                        for (const auto &[at, value] : *with->slots)
                            if (batch.slot == at)
                                tex0 = value;
                    // The kernel sends the slot's quadword as an A+D write. Where an earlier batch's vertices lie (the
                    // 6 batches above), its register byte is 0x00 (PRIM, which the next tag sets again) or 0xE4 (no
                    // register): the TEX0 stays the last batch's, and the card shows that picture.
                    if ((reg & 0xFFu) != 0x06u && (reg & 0xFFu) != 0x07u)
                    {
                        ++g_stats.badSlots;
                        if (!lastReg)
                            continue;
                        tex0 = lastTex0;
                        reg = lastReg;
                    }
                }
                const BatchPath path = boxTest(batch.boxMin, batch.boxMax, m);
                if (path == BatchPath::Skip)
                {
                    ++g_stats.skippedBatches;
                    continue;
                }
                const size_t count = batch.vertices.size();
                corners.resize(count);
                for (size_t k = 0; k < count; ++k)
                {
                    const Vertex &v = batch.vertices[k];
                    Corner &c = corners[k];
                    for (int j = 0; j < 4; ++j)
                        c.p[j] = v.pos[0] * m[j] + v.pos[1] * m[4 + j] + v.pos[2] * m[8 + j] + v.pos[3] * m[12 + j];
                    const float q = vuDiv(1.0f, c.p[3]);
                    if (shadow)
                    {
                        // overlay C: the shadow picture's (s, t) = (p x M2).xy x 1 / (p x M2).w
                        float st[4];
                        for (int j = 0; j < 4; ++j)
                            st[j] = v.pos[0] * m2[j] + v.pos[1] * m2[4 + j] + v.pos[2] * m2[8 + j] + v.pos[3] * m2[12 + j];
                        const float q2 = vuDiv(1.0f, st[3]);
                        c.st[0] = st[0] * q2;
                        c.st[1] = st[1] * q2;
                        std::copy(shadowColour, shadowColour + 4, c.col);
                    }
                    else
                    {
                        c.st[0] = scrolled ? v.s + du : v.s;
                        c.st[1] = scrolled ? v.t + dv : v.t;
                        for (int j = 0; j < 4; ++j)
                            c.col[j] = v.rgba[j] * scale[j];
                    }
                    c.st[2] = v.sz;
                    c.st[3] = q;
                    c.x = c.p[0] * q;
                    c.y = c.p[1] * q;
                    c.pastNear = (clipFlags(c.x, c.y, c.p[2], kNearZ) & 0x10u) != 0u;
                    c.guard = (clipFlags(c.x - 2048.0f, c.y - 2048.0f, c.p[2], kGuard) & 0x0Fu) != 0u;
                    c.at[0] = v.pos[0], c.at[1] = v.pos[1], c.at[2] = v.pos[2];
                }
                packed.resize(count * 6u);
                for (size_t k = 0; k < count; ++k)
                    packCorner(&packed[k * 6u], corners[k]);
                // a mod arena's triangle too long for its distance, and on the screen (see kCutShort)
                // VENDETTA_CUTLONG=0: no cutting (a comparison)
                static const bool cutOn = !(std::getenv("VENDETTA_CUTLONG") && *std::getenv("VENDETTA_CUTLONG") == '0');
                auto tooLong = [&](const Corner &a, const Corner &b, const Corner &c) {
                    if (!cutLong || !cutOn)
                        return false;
                    // off the screen (all its corners past one of the screen's sides, or behind the camera; in clip
                    // space, so a corner behind the camera counts right): the clip takes it away whole
                    const Corner *const t[3] = {&a, &b, &c};
                    bool left = true, right = true, above = true, below = true, behind = true;
                    for (const Corner *k : t)
                    {
                        behind = behind && k->p[3] < kCutClose;
                        left = left && k->p[0] < 1792.0f * k->p[3], right = right && k->p[0] > 2304.0f * k->p[3];
                        above = above && k->p[1] < 1936.0f * k->p[3], below = below && k->p[1] > 2160.0f * k->p[3];
                    }
                    if (behind || left || right || above || below)
                        return false;
                    auto length = [](const Corner &p, const Corner &q) {
                        const float dx = q.at[0] - p.at[0], dy = q.at[1] - p.at[1], dz = q.at[2] - p.at[2];
                        return std::sqrt(dx * dx + dy * dy + dz * dz);
                    };
                    const float longest = std::max({length(a, b), length(b, c), length(c, a)});
                    const float nearest = std::max(std::min({a.p[3], b.p[3], c.p[3]}), kCutClose);
                    return longest > std::max(kCutShort, kCutShare * nearest);
                };
                // each triangle: 0 drawn, 1 skipped, 2 cut (a fan), 3 cut into shorter ones (a mod arena's, cutLong)
                auto kind = [&](uint16_t i, uint16_t j, uint16_t k) {
                    const Corner &a = corners[i], &b = corners[j], &c = corners[k];
                    if (path != BatchPath::Fast && a.pastNear && b.pastNear && c.pastNear)
                        return 1;
                    if (tooLong(a, b, c))
                        return 3;
                    if (path == BatchPath::Fast)
                        return 0;
                    if (a.pastNear || b.pastNear || c.pastNear || a.guard || b.guard || c.guard)
                        return 2;
                    return 0;
                };
                // a kind 3 triangle halved at its longest side (in the world) until each piece is short enough, each
                // piece's corners worked out from clip space like a real vertex, then drawn, skipped or cut as any other
                auto cutDraw = [&](const Corner &a0, const Corner &b0, const Corner &c0) {
                    auto middle = [&](const Corner &a, const Corner &b) {
                        Corner v;
                        for (int j = 0; j < 4; ++j)
                        {
                            v.p[j] = (a.p[j] + b.p[j]) * 0.5f;
                            v.col[j] = (a.col[j] + b.col[j]) * 0.5f;
                        }
                        for (int j = 0; j < 3; ++j)
                        {
                            v.st[j] = (a.st[j] + b.st[j]) * 0.5f;
                            v.at[j] = (a.at[j] + b.at[j]) * 0.5f;
                        }
                        v.st[3] = vuDiv(1.0f, v.p[3]);
                        v.x = v.p[0] * v.st[3];
                        v.y = v.p[1] * v.st[3];
                        v.pastNear = (clipFlags(v.x, v.y, v.p[2], kNearZ) & 0x10u) != 0u;
                        v.guard = (clipFlags(v.x - 2048.0f, v.y - 2048.0f, v.p[2], kGuard) & 0x0Fu) != 0u;
                        return v;
                    };
                    static std::vector<std::array<Corner, 3>> todo;
                    todo.assign(1, {a0, b0, c0});
                    int made = 0;
                    while (!todo.empty())
                    {
                        const std::array<Corner, 3> t = todo.back();
                        todo.pop_back();
                        const Corner &a = t[0], &b = t[1], &c = t[2];
                        if (made + static_cast<int>(todo.size()) + 1 < kCutMost && tooLong(a, b, c))
                        {
                            float side[3];
                            for (int k = 0; k < 3; ++k)
                            {
                                const Corner &p = t[k], &q = t[(k + 1) % 3];
                                side[k] = (q.at[0] - p.at[0]) * (q.at[0] - p.at[0]) + (q.at[1] - p.at[1]) * (q.at[1] - p.at[1]) +
                                          (q.at[2] - p.at[2]) * (q.at[2] - p.at[2]);
                            }
                            const int k = side[0] >= side[1] && side[0] >= side[2] ? 0 : side[1] >= side[2] ? 1 : 2;
                            const Corner &x = t[k], &y = t[(k + 1) % 3], &z = t[(k + 2) % 3];
                            const Corner m = middle(x, y);
                            todo.push_back({x, m, z});
                            todo.push_back({m, y, z});
                            continue;
                        }
                        ++made;
                        if (a.pastNear && b.pastNear && c.pastNear)
                            ++g_stats.culled;
                        else if (a.pastNear || b.pastNear || c.pastNear || a.guard || b.guard || c.guard)
                        {
                            const size_t before = fanWords.size();
                            const uint32_t n = clipTriangle(a, b, c, fanWords);
                            if (n)
                                fanTags.push_back(n);
                            else
                                fanWords.resize(before);
                            ++g_stats.clipped;
                        }
                        else
                        {
                            uint64_t words[18];
                            packCorner(words, a);
                            packCorner(words + 6, b);
                            packCorner(words + 12, c);
                            verts.insert(verts.end(), words, words + 18);
                            ++g_stats.triangles;
                        }
                    }
                    g_stats.cutPieces += static_cast<uint32_t>(made);
                };
                fanWords.clear();
                fanTags.clear();
                stripWords.clear();
                stripTags.clear();
                verts.clear();
                // a triangle in the camera's way (by its number in the batch): 0 drawn as ever, 1 left out, 2 drawn on its
                // own, fading
                const bool cutting = with && with->cut && !batch.surface.empty();
                auto hiddenPart = [&](size_t number) {
                    if (!cutting)
                        return 0;
                    const float gone = vendetta_cutaway::amount(batch.surface[number]);
                    if (with->fading)
                        return gone > 0.0f && gone < 1.0f ? 2 : 1;
                    if (gone <= 0.0f)
                        return 0;
                    return gone >= 1.0f || with->look == DrawWith::Look::Solid ? 1 : 2;
                };
                auto drawFaded = [&](uint16_t x, uint16_t y, uint16_t z, size_t number) {
                    const float left = 1.0f - vendetta_cutaway::amount(batch.surface[number]);
                    const int k = kind(x, y, z);
                    if (k == 1)
                        return;
                    Corner t[3] = {corners[x], corners[y], corners[z]};
                    for (Corner &c : t)
                        if (with->look == DrawWith::Look::Solid)
                            c.col[3] = 128.0f * left;
                        else if (with->look == DrawWith::Look::SeeThrough)
                            c.col[3] *= left;
                        else
                            for (int j = 0; j < 3; ++j)
                                c.col[j] *= left;
                    if (k == 3)
                        cutDraw(t[0], t[1], t[2]);
                    else if (k == 2)
                    {
                        const size_t before = fanWords.size();
                        const uint32_t n = clipTriangle(t[0], t[1], t[2], fanWords);
                        if (n)
                            fanTags.push_back(n);
                        else
                            fanWords.resize(before);
                    }
                    else
                    {
                        uint64_t words[18];
                        for (int c = 0; c < 3; ++c)
                            packCorner(words + 6 * c, t[c]);
                        verts.insert(verts.end(), words, words + 18);
                    }
                };
                size_t at = 0, number = 0; // number: the strip's first triangle's
                for (uint16_t length : batch.lengths)
                {
                    const uint16_t *strip = &batch.strips[at];
                    const size_t firstNumber = number;
                    at += length;
                    number += length - 2u;
                    int first = -1, last = -1;
                    for (int t = 0; t + 2 < length; ++t)
                    {
                        const int part = hiddenPart(firstNumber + static_cast<size_t>(t));
                        if (part == 2)
                            drawFaded(strip[t], strip[t + 1], strip[t + 2], firstNumber + static_cast<size_t>(t));
                        const int k = part ? 1 : kind(strip[t], strip[t + 1], strip[t + 2]);
                        if (k == 3)
                            cutDraw(corners[strip[t]], corners[strip[t + 1]], corners[strip[t + 2]]);
                        else if (k == 0 && g_split > 1)
                            splitTriangle(corners[strip[t]], corners[strip[t + 1]], corners[strip[t + 2]]);
                        else if (k == 0)
                        {
                            if (first < 0)
                                first = t;
                            last = t;
                            ++g_stats.triangles;
                        }
                        else if (k == 1)
                            ++g_stats.culled;
                        else
                        {
                            const size_t before = fanWords.size();
                            const uint32_t n = clipTriangle(corners[strip[t]], corners[strip[t + 1]], corners[strip[t + 2]], fanWords);
                            if (n)
                                fanTags.push_back(n);
                            else
                                fanWords.resize(before);
                            ++g_stats.clipped;
                        }
                    }
                    if (first < 0)
                        continue;
                    // vertices first .. last + 2; a triangle not drawn in between gets ADC on its third vertex
                    stripTags.push_back(static_cast<uint32_t>(last + 3 - first));
                    for (int i = first; i <= last + 2; ++i)
                    {
                        const size_t base = stripWords.size();
                        stripWords.insert(stripWords.end(), &packed[strip[i] * 6u], &packed[strip[i] * 6u] + 6);
                        if (i >= first + 2 && (hiddenPart(firstNumber + static_cast<size_t>(i - 2)) != 0 ||
                                               kind(strip[i - 2], strip[i - 1], strip[i]) != 0))
                            stripWords[base + 5] |= 1ull << 47; // ADC: no drawing kick
                    }
                }
                for (size_t i = 0; i + 2 < batch.loose.size(); i += 3)
                {
                    const uint16_t x = batch.loose[i], y = batch.loose[i + 1], z = batch.loose[i + 2];
                    const int part = hiddenPart(number + i / 3u);
                    if (part == 2)
                        drawFaded(x, y, z, number + i / 3u);
                    const int k = part ? 1 : kind(x, y, z);
                    if (k == 3)
                        cutDraw(corners[x], corners[y], corners[z]);
                    else if (k == 0 && g_split > 1)
                        splitTriangle(corners[x], corners[y], corners[z]);
                    else if (k == 0)
                    {
                        verts.insert(verts.end(), &packed[x * 6u], &packed[x * 6u] + 6);
                        verts.insert(verts.end(), &packed[y * 6u], &packed[y * 6u] + 6);
                        verts.insert(verts.end(), &packed[z * 6u], &packed[z * 6u] + 6);
                        ++g_stats.triangles;
                    }
                    else if (k == 1)
                        ++g_stats.culled;
                    else
                    {
                        const size_t before = fanWords.size();
                        const uint32_t n = clipTriangle(corners[x], corners[y], corners[z], fanWords);
                        if (n)
                            fanTags.push_back(n);
                        else
                            fanWords.resize(before);
                        ++g_stats.clipped;
                    }
                }
                if (verts.empty() && stripTags.empty() && fanTags.empty())
                    continue;
                packet.ad(static_cast<uint32_t>(reg & 0xFFu), tex0);
                lastTex0 = tex0;
                lastReg = reg;
                const uint32_t tbp = static_cast<uint32_t>(tex0 & 0x3FFFu);
                const uint32_t id = host && !shadow ? imageFor(tex0) : 0u;
                if (id)
                    packet.ad(0x71u, uint64_t(tbp) | (uint64_t(id) << 32));
                // the cut triangles first (the kernel kicks each fan as it cuts it), then the strips and the rest
                size_t word = 0;
                for (uint32_t n : fanTags)
                {
                    packet.tag(uint64_t(n) | (1ull << 46) | (fanPrim << 47) | (3ull << 60), 0x412ull); // a fan
                    packet.q.insert(packet.q.end(), fanWords.begin() + word, fanWords.begin() + word + size_t(n) * 6u);
                    word += size_t(n) * 6u;
                }
                word = 0;
                for (uint32_t n : stripTags)
                {
                    packet.tag(uint64_t(n) | (1ull << 46) | ((primBits | 4ull) << 47) | (3ull << 60), 0x412ull); // a strip
                    packet.q.insert(packet.q.end(), stripWords.begin() + word, stripWords.begin() + word + size_t(n) * 6u);
                    word += size_t(n) * 6u;
                }
                const uint32_t vertices = static_cast<uint32_t>(verts.size() / 6u);
                for (uint32_t done = 0; done < vertices;)
                {
                    const uint32_t n = std::min<uint32_t>(vertices - done, 0x7FFEu); // whole triangles
                    packet.tag(uint64_t(n) | (1ull << 46) | (prim << 47) | (3ull << 60), 0x412ull); // ST RGBAQ XYZF2
                    packet.q.insert(packet.q.end(), verts.begin() + size_t(done) * 6u, verts.begin() + size_t(done + n) * 6u);
                    done += n;
                }
                if (id)
                    packet.ad(0x71u, uint64_t(tbp)); // unbound: the game's own draws at this address are untouched
                if (packet.q.size() * 8u >= kPacketBytes)
                    send(packet);
            }
            send(packet);
            ++g_stats.objects;
        }

        void logStats()
        {
            if (!g_log)
                return;
            const auto now = Clock::now();
            if (now - g_lastStats < std::chrono::seconds(5))
                return;
            g_lastStats = now;
            std::cerr << "[arenas] 5 s: " << g_stats.objects << " objects drawn by us, " << g_stats.gameObjects
                      << " by the game; " << g_stats.triangles << " triangles (" << g_stats.clipped << " clipped, "
                      << g_stats.culled << " culled, " << g_stats.badSlots << " batches with a bad slot; "
                      << g_stats.cutPieces << " pieces cut from long ones)" << std::endl;
            g_stats = {};
        }

        enum class Call
        {
            Plain,    // FUN_001b8bf8(object, matrix, colour)
            Scrolled, // FUN_001b9bb0(object, matrix, colour), (u, v) in f12 / f13
            Shadow,   // FUN_001b9880(object, camera matrix, shadow matrix): the shadow floor
            Part,     // FUN_001b93a0(part, light matrix, colour matrix): a rope or a crowd person
            Post,     // FUN_001b3820(object, matrix, colour): a post, pad or turnbuckle
        };

        // ------------------------------------------------------------------ the pieces in the camera's way

        // The scenery's objects at their own places (the picture cards turned to the camera, what slides and the ring's
        // parts are not in it): their surfaces (vendetta_cutaway.cpp) and how they are drawn
        struct CutObject
        {
            DrawWith::Look look = DrawWith::Look::Solid;
            std::vector<int32_t> surfaces;
            float gone(bool &fading) const // its furthest faded surface; fading: one of them part of the way
            {
                float most = 0.0f;
                fading = false;
                for (int32_t s : surfaces)
                {
                    const float a = vendetta_cutaway::amount(s);
                    most = std::max(most, a);
                    fading = fading || (a > 0.0f && a < 1.0f);
                }
                return most;
            }
        };
        std::unordered_map<uint32_t, CutObject> g_cutObjects; // by object address
        // the solid ones with a piece fading this picture, drawn again blended once the ring is drawn (drawFading)
        struct FadingDraw
        {
            uint32_t object = 0;
            bool scrolled = false, mod = false, marked = false;
            float du = 0.0f, dv = 0.0f, matrix[16] = {}, scale[4] = {};
            std::vector<std::pair<uint32_t, uint64_t>> slots;
        };
        std::vector<FadingDraw> g_fadingDraws;

        constexpr uint32_t kViewMatrix = 0x258000u, kProjection = 0x258040u;
        void gameMul(float out[16], const float A[16], const float B[16]);

        // A draw's matrix against the camera's (view x projection): the same = the object's triangles lie where its file
        // has them; else where its own middle is put (a picture card's place)
        bool drawnInPlace(const uint8_t *rdram, const float m[16], float place[3])
        {
            float view[16], projection[16], camera[16];
            std::memcpy(view, guest(rdram, kViewMatrix), 64);
            std::memcpy(projection, guest(rdram, kProjection), 64);
            gameMul(camera, view, projection);
            bool same = true;
            for (int i = 0; i < 16 && same; ++i)
            {
                float row = 0.0f;
                for (int j = 0; j < 4; ++j)
                    row = std::max(row, std::fabs(camera[(i & ~3) + j]));
                same = std::fabs(m[i] - camera[i]) <= 1e-3f * std::max(row, 1e-3f);
            }
            if (same)
                return true;
            // place x camera = m's last row: solved for the place's x, y, z from the rows' x, y and w
            double a[3][4];
            const int lanes[3] = {0, 1, 3};
            for (int r = 0; r < 3; ++r)
            {
                for (int c = 0; c < 3; ++c)
                    a[r][c] = camera[4 * c + lanes[r]];
                a[r][3] = double(m[12 + lanes[r]]) - camera[12 + lanes[r]];
            }
            auto det = [&](int x, int y, int z) {
                return a[0][x] * (a[1][y] * a[2][z] - a[1][z] * a[2][y]) - a[0][y] * (a[1][x] * a[2][z] - a[1][z] * a[2][x]) +
                       a[0][z] * (a[1][x] * a[2][y] - a[1][y] * a[2][x]);
            };
            const double d = det(0, 1, 2);
            place[0] = place[1] = place[2] = 0.0f;
            if (std::fabs(d) > 1e-12)
            {
                place[0] = static_cast<float>(det(3, 1, 2) / d);
                place[1] = static_cast<float>(det(0, 3, 2) / d);
                place[2] = static_cast<float>(det(0, 1, 3) / d);
            }
            return false;
        }

        // At the arena's load, its objects read: their triangles given to vendetta_cutaway.cpp, the surfaces noted
        void buildCutaway(uint8_t *rdram)
        {
            g_cutObjects.clear();
            g_fadingDraws.clear();
            if (!vendetta_cutaway::on() || g_mode == Mode::Check)
                return;
            std::vector<vendetta_cutaway::Triangle> triangles;
            std::vector<std::pair<Batch *, size_t>> from; // each one's batch and its number there
            const uint32_t scene = Ps2FastRead32(rdram, kScenePointer);
            const uint32_t count = scene ? std::min<uint32_t>(Ps2FastRead32(rdram, scene), 4096u) : 0u;
            // the objects drawn as cards turned to the camera: the picture cards' entries with no animation of their own
            std::unordered_set<int32_t> elsewhere;
            auto entryOf = [&](uint32_t i, int32_t &id) {
                const uint32_t entry = scene + 0x14u + 8u * i;
                id = static_cast<int32_t>(Ps2FastRead32(rdram, entry));
                return entry + 4u + Ps2FastRead32(rdram, entry + 4u);
            };
            for (uint32_t i = 0; i < count; ++i)
            {
                int32_t id;
                const uint32_t cards = entryOf(i, id);
                if (id != -1 || !inScene(rdram, cards) || emptyPart(cards))
                    continue;
                const uint32_t entries = Ps2FastRead32(rdram, cards + 8u);
                for (uint32_t k = 0; k < entries && k < 4096u; ++k)
                {
                    const uint32_t at = cards + 16u + 4u * k, card = at + (Ps2FastRead32(rdram, at) & ~3u);
                    if (inScene(rdram, card) && static_cast<int32_t>(Ps2FastRead32(rdram, card + 4u)) < 0)
                        elsewhere.insert(static_cast<int32_t>(Ps2FastRead32(rdram, card)));
                }
            }
            for (uint32_t i = 0; i < count; ++i)
            {
                int32_t id;
                const uint32_t object = entryOf(i, id);
                // 2 the rope, 81-92 the ring's posts, 98 / 99 the mat's and the floor's shadow
                if (id < 0 || id == 2 || (id >= 81 && id <= 99) || elsewhere.count(id) || !inScene(rdram, object) ||
                    emptyPart(object) || g_cutObjects.count(object))
                    continue;
                const Mark *mark = nullptr;
                if (g_current && g_current->marked)
                    for (const Mark &k : g_current->marks)
                        if (k.part == id)
                            mark = &k;
                if (mark && (mark->faces || mark->slides))
                    continue;
                Mesh &mesh = meshFor(rdram, object);
                if (!mesh.ours || mesh.kernel != 0xCu || mesh.table != object + 0xB0u)
                    continue;
                CutObject &cut = g_cutObjects[object];
                if (g_current && g_current->marked)
                    cut.look = !mark || mark->blend == Mark::Blend::Solid ? DrawWith::Look::Solid
                               : mark->blend == Mark::Blend::Glow         ? DrawWith::Look::Glow
                                                                          : DrawWith::Look::SeeThrough;
                else
                {
                    uint64_t tag;
                    std::memcpy(&tag, guest(rdram, mesh.table), 8);
                    if ((tag >> 47) & 0x40u) // blended; the venues' glows are their parts 60 to 79
                        cut.look = id >= 60 && id <= 79 ? DrawWith::Look::Glow : DrawWith::Look::SeeThrough;
                }
                for (Batch &batch : mesh.batches)
                {
                    batch.surface.assign(batch.triangles(), -1);
                    size_t number = 0;
                    auto add = [&](uint16_t x, uint16_t y, uint16_t z) {
                        const uint16_t corner[3] = {x, y, z};
                        vendetta_cutaway::Triangle t;
                        t.solid = cut.look == DrawWith::Look::Solid;
                        for (int c = 0; c < 3; ++c)
                            std::copy(batch.vertices[corner[c]].pos, batch.vertices[corner[c]].pos + 3, t.p[c]);
                        if (x != y && y != z && x != z)
                        {
                            triangles.push_back(t);
                            from.emplace_back(&batch, number);
                        }
                        ++number;
                    };
                    size_t at = 0;
                    for (uint16_t length : batch.lengths)
                    {
                        for (int t = 0; t + 2 < length; ++t)
                            add(batch.strips[at + t], batch.strips[at + t + 1], batch.strips[at + t + 2]);
                        at += length;
                    }
                    for (size_t k = 0; k + 2 < batch.loose.size(); k += 3)
                        add(batch.loose[k], batch.loose[k + 1], batch.loose[k + 2]);
                }
            }
            std::vector<int32_t> surfaceOf;
            vendetta_cutaway::build(triangles, surfaceOf);
            for (size_t i = 0; i < surfaceOf.size(); ++i)
                from[i].first->surface[from[i].second] = surfaceOf[i];
            for (auto &[object, cut] : g_cutObjects)
            {
                for (const Batch &batch : g_meshes[object].batches)
                    cut.surfaces.insert(cut.surfaces.end(), batch.surface.begin(), batch.surface.end());
                std::sort(cut.surfaces.begin(), cut.surfaces.end());
                cut.surfaces.erase(std::unique(cut.surfaces.begin(), cut.surfaces.end()), cut.surfaces.end());
            }
        }

        // A picture card at its place: it goes with the hidden piece it stands on. A card's own middle can be far from what
        // is drawn (the Dragon House's flames are 50 above theirs), so its lowest point is looked at too. A light's beam has
        // its top in the light: it goes with one that a cell match takes out
        bool cardHidden(uint8_t *rdram, uint32_t object, const float at[3])
        {
            if (vendetta_cutaway::placeHidden(at[0], at[1], at[2]))
                return true;
            const Mesh &mesh = meshFor(rdram, object);
            if (!mesh.ours)
                return false;
            float lowest = 1e9f, highest = -1e9f;
            for (const Batch &batch : mesh.batches)
                for (const auto &v : batch.vertices)
                    lowest = std::min(lowest, v.pos[1]), highest = std::max(highest, v.pos[1]);
            return lowest < 1e8f && (vendetta_cutaway::placeHidden(at[0], at[1] + lowest, at[2]) ||
                                     vendetta_cutaway::atLowLight(at[0], at[1] + highest, at[2]));
        }

        // Writes the draw's values into the object as the game does (+0xD0 the matrix, then + 0x110 the colour or
        // the shadow matrix, + 0x120 the scroll), then draws it ourselves. False: the game's routine draws it.
        bool tryDraw(uint8_t *rdram, R5900Context *ctx, Call call)
        {
            const uint32_t object = getRegU32(ctx, 4);
            const bool mod = modOnly(); // a mod's arena: always ours (the game's would draw its stand-in: nothing)
            if (mod && (object == 0u || emptyPart(object)))
                return true; // a part the arena's routine asks for and the mod hasn't: skipped (the game would draw address 0)
            // what is in the camera's way: a game arena's object is drawn by our code too while a piece of it is hidden or
            // fading (the same triangles, its other pieces as the game draws them); a card goes with what it stands on
            DrawWith with;
            bool cut = false, fading = false;
            if (call != Call::Shadow && vendetta_cutaway::any() && inScene(rdram, object))
            {
                float matrix[16], place[3] = {};
                std::memcpy(matrix, guest(rdram, getRegU32(ctx, 5)), 64);
                const auto found = g_cutObjects.find(object);
                // (a card standing in the very middle, the camera straight on, has the camera's own matrix too: it isn't one
                // of the pieces that lie where the file has them)
                if (!drawnInPlace(rdram, matrix, place) || found == g_cutObjects.end())
                {
                    if (cardHidden(rdram, object, place))
                        return true;
                }
                else
                {
                    cut = found->second.gone(fading) > 0.0f;
                    with.cut = cut;
                    with.look = found->second.look;
                    with.gameTextures = !mod && g_mode == Mode::Off;
                }
            }
            if ((g_mode == Mode::Off && !mod && !cut) || !inScene(rdram, object))
                return false;
            if (!g_gameIds.empty() && !mod)
            {
                // the scene's directory at + 0x14: {id, offset from the next word}
                const uint32_t scene = Ps2FastRead32(rdram, kScenePointer);
                const uint32_t count = Ps2FastRead32(rdram, scene);
                for (uint32_t i = 0; i < count && i < 4096u; ++i)
                {
                    const uint32_t entry = scene + 0x14u + 8u * i;
                    if (entry + 4u + Ps2FastRead32(rdram, entry + 4u) == object &&
                        std::find(g_gameIds.begin(), g_gameIds.end(), int32_t(Ps2FastRead32(rdram, entry))) != g_gameIds.end())
                        return false;
                }
            }
            Mesh &mesh = meshFor(rdram, object);
            if (!mesh.ours || (mesh.kernel && mesh.kernel != (call == Call::Shadow ? 0x10u : 0xCu)) || mesh.table != object + 0xB0u)
            {
                if (mod)
                    skipUnreadable(rdram, object, "an object");
                return mod; // a mod's: skipped
            }
            if (g_mode == Mode::Check && !mod)
                return false; // the game's draw (checkDraw compares)
            if (!mod && !cut && !oursNow())
            {
                ++g_stats.gameObjects;
                return false;
            }
            uint8_t *o = rdram + (object & PS2_RAM_MASK);
            std::memcpy(o + 0xD0, guest(rdram, getRegU32(ctx, 5)), 64);
            std::memcpy(o + 0x110, guest(rdram, getRegU32(ctx, 6)), call == Call::Shadow ? 64 : 16);
            if (call == Call::Scrolled)
            {
                std::memcpy(o + 0x120, &ctx->f[12], 4);
                std::memcpy(o + 0x124, &ctx->f[13], 4);
            }
            const bool scrolled = call == Call::Scrolled;
            for (uint32_t i = 0; i < g_stress; ++i)
                drawOurs(rdram, mesh, scrolled, scrolled ? ctx->f[12] : 0.0f, scrolled ? ctx->f[13] : 0.0f, cut ? &with : nullptr, mod);
            if (cut && fading && with.look == DrawWith::Look::Solid)
            {
                FadingDraw f;
                f.object = object;
                f.mod = mod;
                f.scrolled = scrolled;
                f.du = scrolled ? ctx->f[12] : 0.0f;
                f.dv = scrolled ? ctx->f[13] : 0.0f;
                g_fadingDraws.push_back(std::move(f));
            }
            logStats();
            return true;
        }

        // VENDETTA_ARENADRAW=check: the game's draw with its packets tapped, then ours worked out from the same values
        // and compared triangle by triangle (positions, depth, ST / Q bits, colour)
        void checkWindow(const TriangleSource &source);

        bool checkDraw(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime, PS2Runtime::RecompiledFunction original, Call call)
        {
            const uint32_t object = getRegU32(ctx, 4);
            if (g_mode != Mode::Check || modOnly() || !inScene(rdram, object))
                return false;
            Mesh &mesh = meshFor(rdram, object);
            if (!mesh.ours || (mesh.kernel && mesh.kernel != (call == Call::Shadow ? 0x10u : 0xCu)) || mesh.table != object + 0xB0u)
                return false;
            const float du = ctx->f[12], dv = ctx->f[13];
            const uint32_t ra = getRegU32(ctx, 31), sp = getRegU32(ctx, 29);
            const uint32_t m1 = getRegU32(ctx, 5), m2 = getRegU32(ctx, 6);
            g_checkStarted = true;
            original(rdram, ctx, runtime);
            if (ctx->pc != ra || getRegU32(ctx, 29) != sp)
                return true; // the call was left early (a scheduler checkpoint): ours not worked out
            // the game wrote the matrix (and colour / shadow matrix / scroll) into the object: ours reads them there
            g_ourTriangles.clear();
            const bool scrolled = call == Call::Scrolled;
            drawOurs(rdram, mesh, scrolled, scrolled ? du : 0.0f, scrolled ? dv : 0.0f);
            checkWindow({object, ra, static_cast<uint32_t>(call), m1, m2});
            return true;
        }

        // The draw's triangles of ours (g_ourTriangles) into the check's window; every 2 s the last window's looked up
        // among the game's
        void checkWindow(const TriangleSource &source)
        {
            g_ourWindow.insert(g_ourWindow.end(), g_ourTriangles.begin(), g_ourTriangles.end());
            g_ourWindowObject.insert(g_ourWindowObject.end(), g_ourTriangles.size(), source);
            ++g_check.objects;
            static auto last = Clock::now();
            if (Clock::now() - last < std::chrono::seconds(2))
                return;
            last = Clock::now();
            // the previous window's triangles of ours against the game's of the previous and this window
            std::unordered_set<GsTriangle, TriangleHash, TriangleEq> game(g_gamePrevious.begin(), g_gamePrevious.end());
            game.insert(g_gameWindow.begin(), g_gameWindow.end());
            size_t found = 0, missing = 0;
            // the game's triangles by their corners' positions alone: what differs when only the positions match
            struct PosHash
            {
                size_t operator()(const GsTriangle &t) const
                {
                    uint64_t h = 1469598103934665603ull;
                    for (const GsVertex &v : t.v)
                        for (uint32_t w : {v.x, v.y, v.z})
                            h = (h ^ w) * 1099511628211ull;
                    return static_cast<size_t>(h);
                }
            };
            struct PosEq
            {
                bool operator()(const GsTriangle &a, const GsTriangle &b) const
                {
                    for (int k = 0; k < 3; ++k)
                        if (a.v[k].x != b.v[k].x || a.v[k].y != b.v[k].y || a.v[k].z != b.v[k].z)
                            return false;
                    return true;
                }
            };
            std::unordered_multimap<GsTriangle, const GsTriangle *, PosHash, PosEq> byPosition;
            for (const GsTriangle &g : game)
                byPosition.emplace(g, &g);
            std::map<std::pair<uint32_t, int>, size_t> kinds; // (object, kind) -> count
            int detailed = 0;
            // by kind: 0 the scenery (and the shadow floor), 1 the ropes, 2 the crowd, 3 the posts
            size_t kindFound[4] = {}, kindMissing[4] = {};
            auto kindOf = [](const TriangleSource &src) {
                if (src.call == static_cast<uint32_t>(Call::Post))
                    return 3;
                if (src.call == static_cast<uint32_t>(Call::Part))
                    return src.ra == kFromCrowd ? 2 : 1;
                return 0;
            };
            for (size_t ti = 0; ti < g_ourPrevious.size(); ++ti)
            {
                const GsTriangle &t = g_ourPrevious[ti];
                if (game.count(t))
                {
                    ++found;
                    ++kindFound[kindOf(g_ourPreviousObject[ti])];
                    continue;
                }
                ++missing;
                ++kindMissing[kindOf(g_ourPreviousObject[ti])];
                {
                    auto range = byPosition.equal_range(t);
                    int kind = 0; // 0: no game triangle at these positions
                    for (auto it = range.first; it != range.second && kind != 1; ++it)
                    {
                        const GsTriangle &g = *it->second;
                        bool st = false, q = false, col = false;
                        for (int k = 0; k < 3; ++k)
                        {
                            st |= g.v[k].s != t.v[k].s || g.v[k].t != t.v[k].t;
                            q |= g.v[k].q != t.v[k].q;
                            col |= g.v[k].rgba != t.v[k].rgba;
                        }
                        kind = 1 + (st ? 1 : 0) + (q ? 2 : 0) + (col ? 4 : 0);
                        if (detailed < 6 && kind > 1)
                        {
                            ++detailed;
                            std::cerr << "[arenas] check: same positions, kind " << kind << " (2 st, 4 q, 8 colour), object 0x"
                                      << std::hex << g_ourPreviousObject[ti].object << std::dec << std::endl;
                            for (int k = 0; k < 3; ++k)
                                std::cerr << "[arenas]   ours " << describe(t.v[k]) << "\n[arenas]   game " << describe(g.v[k]) << std::endl;
                        }
                    }
                    ++kinds[{g_ourPreviousObject[ti].object, kind}];
                }
                if (g_checkReports < 8)
                {
                    ++g_checkReports;
                    // the game's triangle nearest to it (by its corners' screen positions)
                    const GsTriangle *best = nullptr;
                    int64_t bestDistance = INT64_MAX;
                    for (const GsTriangle &g : game)
                    {
                        int64_t d = 0;
                        for (int k = 0; k < 3; ++k)
                            d += std::llabs(int64_t(g.v[k].x) - t.v[k].x) + std::llabs(int64_t(g.v[k].y) - t.v[k].y);
                        if (d < bestDistance)
                        {
                            bestDistance = d;
                            best = &g;
                        }
                    }
                    const TriangleSource &src = g_ourPreviousObject[ti];
                    std::cerr << "[arenas] check: a triangle of ours the game did not draw: object 0x" << std::hex
                              << src.object << " call " << src.call << " from 0x" << src.ra << " a1 0x" << src.a1
                              << " a2 0x" << src.a2 << std::dec << std::endl;
                    for (int k = 0; k < 3; ++k)
                        std::cerr << "[arenas]   ours " << describe(t.v[k]) << "\n[arenas]   game "
                                  << (best ? describe(best->v[k]) : std::string("-")) << std::endl;
                }
            }
            for (const auto &[key, n] : kinds)
                std::cerr << "[arenas] check:   object 0x" << std::hex << key.first << std::dec << " kind " << key.second
                          << " (0 nowhere, else 1 + 1 st + 2 q + 4 colour): " << n << std::endl;
            std::cerr << "[arenas] check: " << g_ourPrevious.size() << " triangles of ours (" << g_check.objects
                      << " object draws in the window), " << found << " drawn the same by the game, " << missing
                      << " not; the game's path 1 triangles in the two windows: " << game.size() << std::endl;
            std::cerr << "[arenas] check by kind (the same / not): scenery " << kindFound[0] << " / " << kindMissing[0]
                      << ", ropes " << kindFound[1] << " / " << kindMissing[1] << ", crowd " << kindFound[2] << " / "
                      << kindMissing[2] << ", posts " << kindFound[3] << " / " << kindMissing[3] << std::endl;
            g_ourPrevious.swap(g_ourWindow);
            g_ourWindow.clear();
            g_ourPreviousObject.swap(g_ourWindowObject);
            g_ourWindowObject.clear();
            g_gamePrevious.swap(g_gameWindow);
            g_gameWindow.clear();
            g_check = {};
        }

        // ------------------------------------------------------------------ a marked arena, drawn by its marks
        //
        // The venue's routine keeps running (its 3-D crowd, its uploads, its GS state and syncs); its scenery draws are
        // answered with nothing, and the first of each picture (part 0's, after the crowd, in every venue) draws every
        // marked piece instead, in the venue's order of kinds: solid, see-through, glowing, then the camera-facing copies
        // (as its picture card loop draws them, last). Each kind's GS state is the game's own (ALPHA_2, ZBUF_2), ZBUF_2
        // 0x80 put back after; nothing else is written. Clocks: scrolls and slides before the draws, the flips' frames
        // patched after them (shown from the next picture, as the game's), a camera-facing copy's frame at its draw.
        constexpr uint32_t kArenaModuleFrom = 0x1A3A58u, kArenaModuleTo = 0x1AFAB4u; // the venue routines
        constexpr uint32_t kArenaPass = 0x1A2150u;    // FUN_001a2150(step): the arena pass (mode 1) of a match picture
        constexpr uint32_t kHeading = 0x258084u;      // the camera's heading (a camera-facing card's turn)
        constexpr uint32_t kArenaColour = 0x1430D60u; // the colour scale every scenery draw is given (1, 1, 1, 1)
        PS2Runtime::RecompiledFunction g_originalArenaPass = nullptr;
        bool g_markPicture = false; // a new picture: its first scenery call draws the marked arena
        float g_markStep = 0.0f;    // the picture's step (the venue routine's f12)
        uint64_t frameTex0(uint32_t width, uint32_t height, uint32_t bpp, uint32_t tbp, uint32_t cbp);

        bool markCheck() { return g_mode == Mode::Check && g_fullStandIn && g_current && g_current->marked; }

        // FUN_001b6520 / FUN_001b6598: out = A x B (rows), each product rounded, summed x, y, z, w in that order
        void gameMul(float out[16], const float A[16], const float B[16])
        {
            float r[16];
            for (int i = 0; i < 4; ++i)
                for (int j = 0; j < 4; ++j)
                {
                    float acc = B[j] * A[4 * i];
                    acc = acc + B[4 + j] * A[4 * i + 1];
                    acc = acc + B[8 + j] * A[4 * i + 2];
                    r[4 * i + j] = acc + B[12 + j] * A[4 * i + 3];
                }
            std::memcpy(out, r, sizeof(r));
        }

        // FUN_001b67d0 with the identity: the turn about y, its cosine the VU0 polynomial at 0x25D570 (pi/2 at gp -
        // 0x71CC), its sine +/- sqrt|1 - cos^2| (valid over -pi to pi)
        float fromBits(uint32_t bits)
        {
            float f;
            std::memcpy(&f, &bits, 4);
            return f;
        }

        void gameTurnY(float angle, float R[16])
        {
            const float kHalfPi = fromBits(0x3FC90FDBu);
            const float kx = fromBits(0x362E9C14u), ky = fromBits(0xB94FB21Fu);
            const float kz = fromBits(0x3C08873Eu), kw = fromBits(0xBE2AAAA4u);
            const bool negative = angle < 0.0f;
            const float x = negative ? kHalfPi + angle : kHalfPi - angle;
            const float x2 = x * x;
            float tw = kw * x;
            tw = tw * x2;
            float tz = kz * x;
            tz = tz * x2;
            tz = tz * x2;
            float ty = ky * x;
            ty = ty * x2;
            ty = ty * x2;
            ty = ty * x2;
            float tx = kx * x;
            tx = tx * x2;
            tx = tx * x2;
            tx = tx * x2;
            tx = tx * x2;
            float c = x + tw;
            c = c + tz;
            c = c + ty;
            c = c + tx;
            const float q = std::sqrt(std::fabs(1.0f - c * c));
            const float sn = negative ? 0.0f - q : 0.0f + q, cs = 0.0f + c;
            const float rot[16] = {cs, 0, 0.0f - sn, 0, 0, 1, 0, 0, sn, 0, cs, 0, 0, 0, 0, 1};
            const float id[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
            gameMul(R, id, rot);
        }

        // FUN_001b3688: the frame a clock shows (whole steps counted down the frames; past them all, the first)
        const MarkFrame &frameAt(const MarkFlip &k, float clock)
        {
            int32_t n = static_cast<int32_t>(ps2FpuCvtWS(clock));
            for (const MarkFrame &f : k.frames)
            {
                n -= f.steps;
                if (n <= 0)
                    return f;
            }
            return k.frames.front();
        }

        // a flip clock one step on (the length taken off once past it, as the venue's loop does)
        float flipOn(const MarkFlip &k, float clock, float step)
        {
            clock = clock + step;
            if (k.length < clock)
                clock = clock - k.length;
            return clock;
        }

        uint64_t flipTex0(const MarkFlip &k, float clock)
        {
            const MarkFrame &f = frameAt(k, clock);
            return frameTex0(k.width, k.height, k.bpp, f.picture, f.palette);
        }

        // A piece's object in the stand-in (the first directory entry with its number; 0 = not there)
        uint32_t markObject(const uint8_t *rdram, Mark &k)
        {
            if (k.object)
                return k.object == ~0u ? 0u : k.object;
            k.object = ~0u;
            const uint32_t scene = Ps2FastRead32(rdram, kScenePointer);
            const uint32_t count = std::min<uint32_t>(Ps2FastRead32(rdram, scene), 4096u);
            for (uint32_t i = 0; i < count; ++i)
            {
                const uint32_t entry = scene + 0x14u + 8u * i;
                if (static_cast<int32_t>(Ps2FastRead32(rdram, entry)) == k.part)
                {
                    const uint32_t object = entry + 4u + Ps2FastRead32(rdram, entry + 4u);
                    if (!emptyPart(object))
                        k.object = object;
                    break;
                }
            }
            if (k.object == ~0u)
                vendetta_mods::problem() << "[arenas] " << g_current->what << ": marked part " << k.part
                                         << " isn't in the arena: not drawn" << std::endl;
            return k.object == ~0u ? 0u : k.object;
        }

        void drawMarked(uint8_t *rdram, const float camera[16])
        {
            ModArena &m = *g_current;
            const float step = g_markStep;
            // the scrolls and slides, before the draws (the venue's counters, the same way)
            for (Mark &k : m.marks)
            {
                if (k.scrolls)
                    for (int c = 0; c < 2; ++c)
                    {
                        if (k.speed[c] == 0.0f)
                            continue;
                        k.counter[c] = k.counter[c] + k.speed[c] * step;
                        if (k.speed[c] < 0.0f)
                            while (k.counter[c] < 0.0f)
                                k.counter[c] = k.counter[c] + 1.0f;
                        else
                            while (1.0f < k.counter[c])
                                k.counter[c] = k.counter[c] - 1.0f;
                    }
                if (k.slides)
                {
                    const float there = k.distance + k.distance;
                    k.travelled = k.travelled + k.slideSpeed * step;
                    while (there < k.travelled)
                        k.travelled = k.travelled - there;
                }
            }
            float colour[4];
            for (int i = 0; i < 4; ++i)
                colour[i] = readFloat(rdram, kArenaColour + 4u * i);
            // each kind's GS state, written when it changes (the game's values)
            Packet state;
            int written = -1;
            auto setState = [&](const Mark &k) {
                const int kind = static_cast<int>(k.blend) * 2 + (k.writesDepth ? 1 : 0);
                if (kind == written)
                    return;
                written = kind;
                state.ad(0x43u, k.blend == Mark::Blend::Glow ? 0x8000000068ull : 0x44ull); // ALPHA_2
                state.ad(0x4Fu, k.blend == Mark::Blend::Solid || k.writesDepth ? 0x80ull : 0x100000080ull); // ZBUF_2
                send(state);
            };
            std::vector<std::pair<uint32_t, uint64_t>> slots;
            auto drawPiece = [&](Mark &k, const float *matrix, const std::vector<std::pair<uint32_t, uint64_t>> &patched) {
                const uint32_t object = markObject(rdram, k);
                if (!object)
                    return;
                Mesh &mesh = meshFor(rdram, object);
                if (!mesh.ours || mesh.kernel != 0xCu || mesh.table != object + 0xB0u)
                {
                    skipUnreadable(rdram, object, "a marked part");
                    return;
                }
                DrawWith with;
                with.matrix = matrix;
                with.scale = colour;
                with.abe = k.blend == Mark::Blend::Solid ? 0 : 1;
                slots.clear();
                for (const auto &[slot, tex0] : patched)
                    slots.emplace_back(object + 0x120u + 16u * slot, tex0); // VU 0x40 + slot
                with.slots = &slots;
                setState(k);
                // a piece of it in the camera's way (vendetta_cutaway.cpp)
                bool fading = false;
                if (const auto cut = g_cutObjects.find(object); cut != g_cutObjects.end() && vendetta_cutaway::any())
                {
                    with.cut = cut->second.gone(fading) > 0.0f;
                    with.look = cut->second.look;
                    if (fading && with.look == DrawWith::Look::Solid)
                    {
                        FadingDraw f;
                        f.object = object;
                        f.mod = f.marked = true;
                        f.scrolled = k.scrolls;
                        f.du = k.counter[0];
                        f.dv = k.counter[1];
                        std::copy(matrix, matrix + 16, f.matrix);
                        std::copy(colour, colour + 4, f.scale);
                        f.slots = slots;
                        g_fadingDraws.push_back(std::move(f));
                    }
                }
                drawOurs(rdram, mesh, k.scrolls, k.counter[0], k.counter[1], &with, true); // a mod arena's marked part
                if (g_markCollecting)
                    g_markOursPart.resize(g_markOurs.size(), k.part);
            };
            for (const Mark::Blend kind : {Mark::Blend::Solid, Mark::Blend::SeeThrough, Mark::Blend::Glow})
                for (Mark &k : m.marks)
                {
                    if (k.faces || k.blend != kind)
                        continue;
                    float slid[16];
                    const float *matrix = camera;
                    if (k.slides)
                    {
                        // FUN_001b64c8's identity, its place row the slide's, x the camera (FUN_001b6598)
                        const float e = k.travelled < k.distance ? k.travelled : (k.distance + k.distance) - k.travelled;
                        float t[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
                        t[12] = k.unit[0] * e;
                        t[13] = k.unit[1] * e;
                        t[14] = k.unit[2] * e;
                        gameMul(slid, t, camera);
                        matrix = slid;
                    }
                    std::vector<std::pair<uint32_t, uint64_t>> patched;
                    for (const MarkFlip &f : k.flips)
                        if (f.shown)
                            patched.emplace_back(f.slot, f.shownTex0);
                    drawPiece(k, matrix, patched);
                }
            // the camera-facing copies, each turned about y by the camera's heading at its place
            const float heading = readFloat(rdram, kHeading);
            for (Mark &k : m.marks)
            {
                if (!k.faces)
                    continue;
                for (MarkCopy &c : k.copies)
                {
                    const uint32_t standing = vendetta_cutaway::any() ? markObject(rdram, k) : 0u;
                    const bool gone = standing && cardHidden(rdram, standing, c.at); // with what it stands on
                    float card[16], matrix[16];
                    gameTurnY(heading, card);
                    card[12] = c.at[0];
                    card[13] = c.at[1];
                    card[14] = c.at[2];
                    gameMul(matrix, card, camera);
                    std::vector<std::pair<uint32_t, uint64_t>> patched;
                    if (!k.flips.empty())
                    {
                        const MarkFlip &f = k.flips.front();
                        patched.emplace_back(f.slot, flipTex0(f, c.clock));
                        c.clock = flipOn(f, c.clock, step);
                    }
                    if (gone)
                        continue;
                    drawPiece(k, matrix, patched);
                }
            }
            // the flips' next frames (drawn from the next picture on)
            for (Mark &k : m.marks)
                if (!k.faces)
                    for (MarkFlip &f : k.flips)
                    {
                        f.shownTex0 = flipTex0(f, f.clock);
                        f.shown = true;
                        f.clock = flipOn(f, f.clock, step);
                    }
            state.ad(0x43u, 0x44ull);
            state.ad(0x4Fu, 0x80ull);
            send(state);
        }

        // The marked check's sets compared: every triangle of ours with its texture, blend (ABE, ALPHA when it blends)
        // and depth write, against the game's own draw of the same arena (the full stand-in, its own picture cards)
        struct MarkKey
        {
            GsTriangle t;
            bool operator==(const MarkKey &o) const
            {
                const bool blend = (t.prim & 0x40u) != 0u;
                return TriangleEq()(t, o.t) && t.tex0 == o.t.tex0 && (t.prim & 0x240u) == (o.t.prim & 0x240u) &&
                       (!blend || t.alpha == o.t.alpha) && ((t.zbuf >> 32) & 1u) == ((o.t.zbuf >> 32) & 1u);
            }
        };
        struct MarkKeyHash
        {
            size_t operator()(const MarkKey &k) const
            {
                return TriangleHash()(k.t) ^ static_cast<size_t>(k.t.tex0 * 0x9E3779B97F4A7C15ull) ^ (k.t.prim & 0x240u);
            }
        };

        void compareMarked()
        {
            static auto last = Clock::now();
            static uint64_t pictures = 0;
            ++pictures;
            if (Clock::now() - last < std::chrono::seconds(2))
                return;
            last = Clock::now();
            std::unordered_map<MarkKey, int64_t, MarkKeyHash> count;
            for (const GsTriangle &t : g_markGame)
                ++count[{t}];
            size_t found = 0, missing = 0, repeats = 0, degenerate = 0;
            std::string example;
            std::map<std::pair<int32_t, uint32_t>, size_t> where; // {part, primitive type} -> unmatched
            g_markOursPart.resize(g_markOurs.size(), -99);
            for (size_t i = 0; i < g_markOurs.size(); ++i)
            {
                const GsTriangle &t = g_markOurs[i];
                auto it = count.find({t});
                if (it != count.end() && it->second > 0)
                {
                    --it->second;
                    ++found;
                    continue;
                }
                // what an unmatched one is: a triangle the game drew too but fewer times, or one with no area
                if (it != count.end())
                    ++repeats;
                const int64_t area = (int64_t(t.v[1].x) - t.v[0].x) * (int64_t(t.v[2].y) - t.v[0].y) -
                                     (int64_t(t.v[2].x) - t.v[0].x) * (int64_t(t.v[1].y) - t.v[0].y);
                if (area == 0)
                    ++degenerate;
                ++where[{g_markOursPart[i], t.prim & 7u}];
                if (++missing == 1)
                {
                    char text[160];
                    std::snprintf(text, sizeof(text), " (first: TEX0 %016llx PRIM %03x ALPHA %llx ZBUF %llx)",
                                  static_cast<unsigned long long>(t.tex0), t.prim, static_cast<unsigned long long>(t.alpha),
                                  static_cast<unsigned long long>(t.zbuf));
                    example = describe(t.v[0]) + text;
                }
            }
            int64_t left = 0;
            for (const auto &[key, n] : count)
                left += n;
            std::cerr << "[arenas] marked check: " << pictures << " pictures, ours " << g_markOurs.size() << " triangles, the game's "
                      << g_markGame.size() << "; " << found << " the same (texture, blend, depth write too), " << missing
                      << " of ours not among the game's (" << repeats << " drawn by the game fewer times, " << degenerate
                      << " with no area), " << left << " of the game's not among ours; " << g_markEarly
                      << " draws left early" << example;
            for (const auto &[key, n] : where)
                std::cerr << " | part " << key.first << " " << (key.second == 5u ? "fan" : key.second == 4u ? "strip" : "list")
                          << " " << n;
            std::cerr << std::endl;
            g_markEarly = 0;
            g_markOursPart.clear();
            g_markOurs.clear();
            g_markGame.clear();
            pictures = 0;
        }

        // FUN_001a2150(step): a match picture's arena pass about to run
        void arenaPass(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            g_sceneryTap = false;
            g_fadingDraws.clear();
            if (g_mode != Mode::Check)
                vendetta_cutaway::update(rdram);
            if (g_current && g_current->marked)
            {
                if (markCheck())
                    compareMarked();
                g_markPicture = true;
                g_markStep = ctx->f[12];
            }
            g_originalArenaPass(rdram, ctx, runtime);
        }

        constexpr uint32_t kCrowdDraw = 0x197830u; // FUN_00197830: the 3-D crowd's draw, after its step (FUN_00197428)
        PS2Runtime::RecompiledFunction g_originalCrowdDraw = nullptr;

        // The crowd's people on a hidden piece: not on the screen (a person's + 0x68 = -1, which the step sets afresh every
        // picture), so the game doesn't draw them
        void crowdDraw(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            if (vendetta_cutaway::any())
            {
                uint8_t *people = vendetta_store::host(kCrowd);
                uint32_t count;
                std::memcpy(&count, people + 8, 4);
                for (uint32_t i = 0; i < count && 0x10u + 0x70u * (i + 1u) <= kCrowdBytes; ++i)
                {
                    uint8_t *person = people + 0x10u + 0x70u * i;
                    float at[3];
                    std::memcpy(at, person + 0x40, 12);
                    if (vendetta_cutaway::placeHidden(at[0], at[1], at[2]))
                        std::memset(person + 0x68, 0xFF, 2);
                }
            }
            g_originalCrowdDraw(rdram, ctx, runtime);
        }

        // The pieces fading this picture (a wall, a beam), blended over the arena, the fighters and the ring, their depth
        // tested and not written
        void drawFadingPieces(uint8_t *rdram)
        {
            if (g_fadingDraws.empty())
                return;
            Packet state;
            state.ad(0x48u, 0x5001Bull);       // TEST_2: the alpha test, the depth test
            state.ad(0x43u, 0x44ull);          // ALPHA_2: blended by the source's alpha
            state.ad(0x09u, 0ull);             // CLAMP_2: repeat
            state.ad(0x15u, 0x60ull);          // TEX1_2: linear
            state.ad(0x4Fu, 0x100000080ull);   // ZBUF_2: not written
            send(state);
            for (const FadingDraw &f : g_fadingDraws)
            {
                DrawWith with;
                with.abe = 1;
                with.cut = with.fading = true;
                with.gameTextures = !f.mod && g_mode == Mode::Off;
                if (f.marked)
                {
                    with.matrix = f.matrix;
                    with.scale = f.scale;
                    with.slots = &f.slots;
                }
                drawOurs(rdram, meshFor(rdram, f.object), f.scrolled, f.du, f.dv, &with, f.mod);
            }
            // the state as the ring left it
            state.ad(0x4Fu, 0x100000080ull);
            state.ad(0x48u, 0ull);
            state.ad(0x43u, 0x44ull);
            send(state);
            g_fadingDraws.clear();
        }

        // A scenery draw of the venue's routine for a marked arena: nothing (the first of a picture draws the marked
        // arena); in the marked check, the game's own draw, read
        bool markedCall(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime, PS2Runtime::RecompiledFunction original)
        {
            if (!g_current || !g_current->marked)
                return false;
            const uint32_t ra = getRegU32(ctx, 31);
            if (ra < kArenaModuleFrom || ra >= kArenaModuleTo)
                return false;
            if (g_markPicture)
            {
                g_markPicture = false;
                float camera[16];
                std::memcpy(camera, guest(rdram, getRegU32(ctx, 5)), 64);
                g_markCollecting = markCheck();
                drawMarked(rdram, camera);
                g_markCollecting = false;
                logStats();
            }
            if (markCheck())
            {
                // the game's draw read; a call the scheduler leaves early finishes later: the tap stays on until the
                // next draw of another kind (the shadow floor, a post, a model part) or the next picture
                const uint32_t sp = getRegU32(ctx, 29);
                g_sceneryTap = true;
                original(rdram, ctx, runtime);
                if (ctx->pc == ra && getRegU32(ctx, 29) == sp)
                    g_sceneryTap = false;
                else
                    ++g_markEarly;
                return true;
            }
            ctx->pc = ra;
            return true;
        }

        void draw(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            if (markedCall(rdram, ctx, runtime, g_originalDraw))
                return;
            if (checkDraw(rdram, ctx, runtime, g_originalDraw, Call::Plain))
                return;
            if (tryDraw(rdram, ctx, Call::Plain))
            {
                ctx->pc = getRegU32(ctx, 31);
                return;
            }
            g_originalDraw(rdram, ctx, runtime);
        }

        void drawScrolled(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            if (markedCall(rdram, ctx, runtime, g_originalDrawScrolled))
                return;
            if (checkDraw(rdram, ctx, runtime, g_originalDrawScrolled, Call::Scrolled))
                return;
            if (tryDraw(rdram, ctx, Call::Scrolled))
            {
                ctx->pc = getRegU32(ctx, 31);
                return;
            }
            g_originalDrawScrolled(rdram, ctx, runtime);
        }

        void drawShadow(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            g_sceneryTap = false; // the marked check: the arena pass is over
            if (checkDraw(rdram, ctx, runtime, g_originalDrawShadow, Call::Shadow))
                return;
            if (tryDraw(rdram, ctx, Call::Shadow))
            {
                ctx->pc = getRegU32(ctx, 31);
                return;
            }
            g_originalDrawShadow(rdram, ctx, runtime);
        }

        // ------------------------------------------------------------------ the ring's posts (FUN_001b3820)

        // The post format: {u32 vertices, u32 triangles, u64 TEX0}, then 64-byte vertices {(s, t, q, 0), (r, g, b, a),
        // a quadword the draw writes (the vertex x the matrix), (x, y, z, w)}, then u16 x 3 per triangle. A vertex in the
        // clipper as the game keeps it: 12 floats, s t q 0 | r g b a | x y z w.
        struct PostVertex
        {
            float f[12];
        };

        // FUN_0020aa90: the game's float to unsigned (soft float): below 1 or NaN 0, from 2^32 0xFFFFFFFF, else truncated
        uint32_t toUnsigned(float v)
        {
            if (!(v >= 1.0f))
                return 0u;
            if (v >= 4294967296.0f)
                return 0xFFFFFFFFu;
            return static_cast<uint32_t>(v);
        }

        // div.s as the recompiled game does it: a zero divisor gives infinity with the dividend's sign
        float eeDiv(float a, float b) { return b == 0.0f ? std::copysign(INFINITY, a * 0.0f) : a / b; }

        // One cut of the post clipper (Sutherland-Hodgman, every float carried along, always from the current vertex
        // toward the next): keep lane `lane` below `plane` (or above it)
        int clipPost(const PostVertex *in, int n, PostVertex *out, int lane, float plane, bool keepBelow)
        {
            int m = 0;
            for (int i = 0; i < n; ++i)
            {
                const PostVertex &cur = in[i], &next = in[(i + 1) % n];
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
                PostVertex &v = out[m++];
                for (int k = 0; k < 12; ++k)
                    v.f[k] = cur.f[k] + (next.f[k] - cur.f[k]) * t;
            }
            return m;
        }

        // A post drawn as FUN_001b3820 draws it (in the game thread's own rounding, as the game's code runs), into one
        // packet: the TEX0 (TEX0_1) once, then a fan for each triangle that shows. False: not a post (the game draws it).
        bool drawPost(uint8_t *rdram, uint32_t object, uint32_t matrix, Packet &packet)
        {
            const uint32_t vertices = Ps2FastRead32(rdram, object), triangles = Ps2FastRead32(rdram, object + 4u);
            if (vertices == 0u || vertices > 0x10000u || triangles > 0x10000u || !inScene(rdram, object) ||
                !inScene(rdram, object + 16u + 64u * vertices + 6u * triangles - 1u))
                return false;
            float m[16];
            std::memcpy(m, guest(rdram, matrix), 64);
            // a mod's post: its vertices and triangles from its file (the stand-in has neither)
            uint8_t *own = modBytes(object, 16u + 64u * vertices + 6u * triangles);
            static std::vector<PostVertex> transformed;
            transformed.resize(vertices);
            for (uint32_t k = 0; k < vertices; ++k)
            {
                uint8_t *v = own ? own + 16u + 64u * k : rdram + ((object + 16u + 64u * k) & PS2_RAM_MASK);
                float f[16];
                std::memcpy(f, v, 64);
                float c[4];
                for (int j = 0; j < 4; ++j)
                {
                    const float a = f[12] * m[j], b = f[13] * m[4 + j], d = f[14] * m[8 + j];
                    const float ab = a + b, abd = ab + d;
                    c[j] = abd + m[12 + j];
                }
                std::memcpy(v + 0x20, c, 16);
                PostVertex &out = transformed[k];
                std::copy(f, f + 8, out.f);
                std::copy(c, c + 4, out.f + 8);
            }
            uint64_t tex0;
            std::memcpy(&tex0, guest(rdram, object + 8u), 8);
            packet.ad(0x06u, tex0); // TEX0_1
            const uint32_t tbp = static_cast<uint32_t>(tex0 & 0x3FFFu);
            const uint32_t id = !g_vramTextures && gpu() ? imageFor(tex0) : 0u;
            if (id)
                packet.ad(0x71u, uint64_t(tbp) | (uint64_t(id) << 32));
            const uint8_t *index = own ? own + 16u + 64u * vertices : guest(rdram, object + 16u + 64u * vertices);
            for (uint32_t t = 0; t < triangles; ++t)
            {
                uint16_t ix[3];
                std::memcpy(ix, index + 6u * t, 6);
                if (ix[0] >= vertices || ix[1] >= vertices || ix[2] >= vertices)
                    continue;
                PostVertex one[16], two[16];
                for (int c = 0; c < 3; ++c)
                    one[c] = transformed[ix[c]];
                // the back faces (FUN_001b3e18), on the three vertices before any cut
                float sx[3], sy[3];
                for (int c = 0; c < 3; ++c)
                {
                    const float r = eeDiv(1.0f, one[c].f[11]);
                    sx[c] = one[c].f[8] * r;
                    sy[c] = one[c].f[9] * r;
                }
                const float a = (sy[1] - sy[0]) * (sx[2] - sx[0]);
                const float b = (sx[1] - sx[0]) * (sy[2] - sy[0]);
                if (0.0f < b - a)
                    continue;
                int n = clipPost(one, 3, two, 10, 1048574.0f, true); // the near limit, z not yet divided
                for (int i = 0; i < n; ++i)
                {
                    PostVertex &p = two[i];
                    const float w = p.f[11];
                    p.f[0] = eeDiv(p.f[0], w);
                    p.f[1] = eeDiv(p.f[1], w);
                    p.f[2] = eeDiv(p.f[2], w);
                    p.f[8] = eeDiv(p.f[8], w);
                    p.f[9] = eeDiv(p.f[9], w);
                }
                if (n)
                    n = clipPost(two, n, one, 9, 1936.0f, false);
                if (n)
                    n = clipPost(one, n, two, 9, 2160.0f, true);
                if (n)
                    n = clipPost(two, n, one, 8, 1792.0f, false);
                if (n)
                    n = clipPost(one, n, two, 8, 2304.0f, true);
                if (n < 3)
                {
                    ++g_stats.culled;
                    continue;
                }
                // a fan: PRIM 0x5D (fan, Gouraud, textured, blended, context 1), PACKED, ST / RGBAQ / XYZ2
                packet.tag(uint64_t(n) | (uint64_t(0x302EC000u) << 32), 0x412ull);
                for (int i = 0; i < n; ++i)
                {
                    const PostVertex &p = two[i];
                    uint32_t s, tt, q;
                    std::memcpy(&s, &p.f[0], 4);
                    std::memcpy(&tt, &p.f[1], 4);
                    std::memcpy(&q, &p.f[2], 4);
                    packet.add(uint64_t(s) | (uint64_t(tt) << 32), uint64_t(q));
                    packet.add(uint64_t(toUnsigned(p.f[4])) | (uint64_t(toUnsigned(p.f[5])) << 32),
                               uint64_t(toUnsigned(p.f[6])) | (uint64_t(0x80u) << 32));
                    const float x = p.f[8] * 16.0f, y = p.f[9] * 16.0f;
                    packet.add(uint64_t(toUnsigned(x)) | (uint64_t(toUnsigned(y)) << 32), uint64_t(toUnsigned(p.f[10]) << 4));
                }
                g_stats.triangles += static_cast<uint64_t>(n - 2);
                if (n > 3)
                    ++g_stats.clipped;
            }
            if (id)
                packet.ad(0x71u, uint64_t(tbp)); // unbound
            ++g_stats.objects;
            return true;
        }

        void drawPostHook(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            g_sceneryTap = false;
            const uint32_t object = getRegU32(ctx, 4), matrix = getRegU32(ctx, 5), ra = getRegU32(ctx, 31);
            const bool mod = modOnly();
            if (mod && emptyPart(object))
            {
                ctx->pc = ra; // a post the mod's file leaves out: nothing drawn
                return;
            }
            if (g_mode == Mode::Off && !mod)
            {
                g_originalDrawPost(rdram, ctx, runtime);
                return;
            }
            if (g_mode == Mode::Check && !mod)
            {
                const uint32_t sp = getRegU32(ctx, 29);
                g_checkStarted = true;
                g_originalDrawPost(rdram, ctx, runtime);
                if (ctx->pc != ra || getRegU32(ctx, 29) != sp)
                    return;
                g_ourTriangles.clear();
                Packet packet;
                if (drawPost(rdram, object, matrix, packet))
                {
                    send(packet);
                    checkWindow({object, ra, static_cast<uint32_t>(Call::Post), matrix, 0u});
                }
                return;
            }
            if (!mod && !oursNow())
            {
                ++g_stats.gameObjects;
                g_originalDrawPost(rdram, ctx, runtime);
                return;
            }
            Packet packet;
            if (!drawPost(rdram, object, matrix, packet))
            {
                if (mod)
                {
                    skipUnreadable(rdram, object, "a post");
                    ctx->pc = ra;
                    return;
                }
                g_originalDrawPost(rdram, ctx, runtime);
                return;
            }
            send(packet);
            logStats();
            ctx->pc = ra;
        }

        // ------------------------------------------------------------------ the ropes and the crowd (FUN_001b93a0)

        // The part's TEX0 (its stream's VU 0x3B row), for its host image
        uint64_t partTex0(const uint8_t *rdram, uint32_t part)
        {
            const uint32_t stream = part + (Ps2FastRead32(rdram, part) & ~3u);
            uint64_t tex0;
            std::memcpy(&tex0, guest(rdram, stream + 0x30u), 8);
            return tex0;
        }

        void drawPartHook(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            g_sceneryTap = false;
            const uint32_t ra = getRegU32(ctx, 31), part = getRegU32(ctx, 4);
            const uint32_t light = getRegU32(ctx, 5), colours = getRegU32(ctx, 6);
            const bool arena = ra == kFromCrowd || ra == kFromRope || ra == kFromRopeFaded || ra == kFromRopeLowPoly ||
                               ra == vendetta_ring::kRopeDrawReturn;
            const bool mod = modOnly();
            if (arena && part == 0u && mod)
            {
                // a mod arena's part that isn't there: never the game's routine (it would read from address 0)
                skipUnreadable(rdram, 0u, ra == kFromCrowd ? "a crowd person" : "a rope");
                ctx->pc = ra;
                return;
            }
            if (arena && mod && emptyPart(part))
            {
                ctx->pc = ra; // the rope the mod's file leaves out: nothing drawn
                return;
            }
            if (!arena || part == 0u || (g_mode == Mode::Off && !mod))
            {
                g_originalDrawPart(rdram, ctx, runtime); // the wrestlers' (their own hook, if on, comes before this one)
                return;
            }
            if (g_mode == Mode::Check && !mod)
            {
                const uint32_t sp = getRegU32(ctx, 29);
                g_checkStarted = true;
                g_originalDrawPart(rdram, ctx, runtime);
                if (ctx->pc != ra || getRegU32(ctx, 29) != sp)
                    return;
                // the game wrote the rows: ours read them there (a mod's part: its own copy, the rows written into it)
                g_ourTriangles.clear();
                uint8_t *own = nullptr;
                if (modBytes(part, 16u))
                    own = modBytes(part, (Ps2FastRead32(rdram, part) & ~3u) + Ps2FastRead32(rdram, part + 4u));
                if (vendetta_wrestlerdraw::drawGamePart(*runtime, rdram, part, light, colours, false, 0u, &g_ourTriangles, own))
                    checkWindow({part, ra, static_cast<uint32_t>(Call::Part), light, colours});
                return;
            }
            if (!mod && !oursNow())
            {
                ++g_stats.gameObjects;
                g_originalDrawPart(rdram, ctx, runtime);
                return;
            }
            const uint32_t id = !g_vramTextures && gpu() ? imageFor(partTex0(rdram, part)) : 0u;
            // a mod's rope or crowd person: its triangles from its file, the stand-in's bones as the game posed them
            uint8_t *own = nullptr;
            if (uint8_t *head = modBytes(part, 16u))
            {
                uint32_t streamAt, streamBytes;
                std::memcpy(&streamAt, head, 4);
                std::memcpy(&streamBytes, head + 4, 4);
                own = modBytes(part, (streamAt & ~3u) + streamBytes);
                if (!own)
                {
                    ctx->pc = ra; // its data runs past the file: nothing drawn (the stand-in has no triangles)
                    return;
                }
            }
            if (!vendetta_wrestlerdraw::drawGamePart(*runtime, rdram, part, light, colours, true, id, nullptr, own))
            {
                if (mod)
                {
                    skipUnreadable(rdram, part, ra == kFromCrowd ? "a crowd person" : "a rope");
                    ctx->pc = ra;
                    return;
                }
                g_originalDrawPart(rdram, ctx, runtime); // not readable: the game's own draw (the same rows)
                return;
            }
            ++g_stats.objects;
            logStats();
            ctx->pc = ra;
        }

        // A picture card's frame as the game writes it into its slot (FUN_001b8af8 with FUN_001b8ca8 / FUN_001b8cf0):
        // TBP, TBW = (width + 63) / 64, PSM from the bits per pixel (4: T4, 8: T8, 16: CT16, 24: CT24, else CT32),
        // TW / TH = log2 of the size, TCC 1, CBP, CLD 1
        uint64_t frameTex0(uint32_t width, uint32_t height, uint32_t bpp, uint32_t tbp, uint32_t cbp)
        {
            auto log2 = [](uint32_t v) {
                uint32_t n = 0;
                while ((1u << (n + 1)) <= v && n < 15)
                    ++n;
                return n;
            };
            const uint32_t psm = bpp == 4u ? 0x14u : bpp == 8u ? 0x13u : bpp == 16u ? 0x02u : bpp == 24u ? 0x01u : 0x00u;
            const uint32_t th = log2(height), tw = log2(width), tbw = (width + 63u) >> 6;
            const uint32_t lo = tbp | (tbw << 14) | (psm << 20) | (tw << 26) | (th << 30);
            const uint32_t hi = (th >> 2) | 0x20000004u | (cbp << 5);
            return uint64_t(lo) | (uint64_t(hi) << 32);
        }

        // At the arena's load (its loading screen): every object read, and a host image made for every texture any
        // draw of it can use (each slot's TEX0, each picture card frame), so none is made in the middle of the match
        // (making an image holds the graphics card thread for a moment: a dropped picture).
        void prepareArena(uint8_t *rdram)
        {
            const uint32_t scene = Ps2FastRead32(rdram, kScenePointer);
            if (!scene)
                return;
            const uint32_t count = std::min<uint32_t>(Ps2FastRead32(rdram, scene), 4096u);
            const bool host = !g_vramTextures && gpu() != nullptr;
            const uint32_t venue = Ps2FastRead32(rdram, kVenue);
            const bool highPoly = venue < 12u || venue >= 24u; // the ring draw's posts by the main processor
            size_t images = 0;
            for (uint32_t i = 0; i < count; ++i)
            {
                const uint32_t entry = scene + 0x14u + 8u * i;
                const int32_t id = static_cast<int32_t>(Ps2FastRead32(rdram, entry));
                const uint32_t object = entry + 4u + Ps2FastRead32(rdram, entry + 4u);
                if (!inScene(rdram, object) || emptyPart(object))
                    continue;
                if (id == -1)
                {
                    // the picture cards (BBD): {"BBD ", size, entries, animations, entry offsets, animation offsets}
                    if (!host)
                        continue;
                    const uint32_t entries = Ps2FastRead32(rdram, object + 8u), anims = Ps2FastRead32(rdram, object + 12u);
                    for (uint32_t a = 0; a < anims && a < 4096u; ++a)
                    {
                        const uint32_t at = object + 16u + 4u * (entries + a);
                        const uint32_t anim = at + (Ps2FastRead32(rdram, at) & ~3u);
                        const uint32_t w = Ps2FastRead32(rdram, anim + 0xC), h = Ps2FastRead32(rdram, anim + 0x10);
                        const uint32_t bpp = Ps2FastRead32(rdram, anim + 0x14), frames = Ps2FastRead32(rdram, anim + 0x18);
                        for (uint32_t f = 0; f < frames && f < 4096u; ++f)
                        {
                            const uint32_t frame = anim + 0x1Cu + 12u * f;
                            if (imageFor(frameTex0(w, h, bpp, Ps2FastRead32(rdram, frame), Ps2FastRead32(rdram, frame + 4u))))
                                ++images;
                        }
                    }
                    continue;
                }
                if (host && id >= 81 && id <= 92 && highPoly)
                {
                    // a post in the post format of the High Poly venues (its TEX0 at + 8); a Low Poly one is a mesh
                    uint64_t tex0;
                    std::memcpy(&tex0, guest(rdram, object + 8u), 8);
                    if (imageFor(tex0))
                        ++images;
                }
                if (host && id == 2 && imageFor(partTex0(rdram, object))) // the rope (a model part)
                    ++images;
                Mesh &mesh = meshFor(rdram, object);
                if (!mesh.ours || mesh.kernel != 0xCu || !host)
                    continue;
                for (const Batch &batch : mesh.batches)
                {
                    if (!batch.slot)
                        continue;
                    uint64_t tex0, reg;
                    const uint8_t *slot = slotBytes(rdram, mesh, batch);
                    std::memcpy(&tex0, slot, 8);
                    std::memcpy(&reg, slot + 8, 8);
                    if (((reg & 0xFFu) == 0x06u || (reg & 0xFFu) == 0x07u) && imageFor(tex0))
                        ++images;
                }
            }
            // a marked arena's flipping pictures (their frames, as the picture cards' above)
            if (host && g_current && g_current->marked)
                for (const Mark &k : g_current->marks)
                    for (const MarkFlip &flip : k.flips)
                        for (const MarkFrame &f : flip.frames)
                            if (imageFor(frameTex0(flip.width, flip.height, flip.bpp, f.picture, f.palette)))
                                ++images;
            // the 3-D crowd's people: four model pointers each (self-relative), their skins in the part 1 just replayed
            const uint32_t people = Ps2FastRead32(rdram, kCrowd + 8u);
            if (host && Ps2FastRead32(rdram, kCrowd) == 0x20445541u && people < 0x1000u &&
                0x10u + 0x70u * people <= kCrowdBytes) // "AUD "
                for (uint32_t i = 0; i < people; ++i)
                    for (uint32_t k = 0; k < 4u; ++k)
                    {
                        const uint32_t at = kCrowd + 0x10u + 0x70u * i + 4u * k;
                        const uint32_t model = at + Ps2FastRead32(rdram, at);
                        if (model > kCrowd && model < kCrowd + kCrowdBytes && imageFor(partTex0(rdram, model)))
                            ++images;
                    }
            if (host)
            {
                // a register write the graphics card thread answers by making the queued images now, in the loading
                // screen (0x71 with id 0 on an address nothing binds)
                Packet packet;
                packet.ad(0x71u, 0x3FFFu);
                send(packet);
            }
            if (g_log)
                std::cerr << "[arenas] prepared: " << g_meshes.size() << " objects read, " << g_images.size()
                          << " textures (" << images << " uses)" << std::endl;
        }

        // VENDETTA_ARENALOG: a line each time the match's intros start (a0 = 1 when Survival skips an arena's fly-in it
        // has shown in this run: the "intro skip"), with the match kind and the venue
        void intros(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            std::cerr << "[arenas] intros: FUN_001245c8(a0 = " << getRegU32(ctx, 4) << "), match kind 0x" << std::hex
                      << (Ps2FastRead32(rdram, kMatchKind & ~3u) >> ((kMatchKind & 3u) * 8u) & 0xFFu) << std::dec
                      << ", venue " << Ps2FastRead32(rdram, kVenue) << std::endl;
            g_originalIntros(rdram, ctx, runtime);
        }

        void nameSheets(const uint8_t *packet, uint32_t bytes); // Choose Stage's names (below)

        // The arena's textures, read as the game uploads them.
        void upload(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            if (getRegU32(ctx, 31) == kUploadNames && !g_modArenas.empty())
            {
                const uint32_t p = getRegU32(ctx, 4);
                const uint32_t start = p + (Ps2FastRead32(rdram, p) & ~3u);
                const uint32_t bytes = (Ps2FastRead32(rdram, p + 4u) >> 4) * 16u;
                nameSheets(guest(rdram, start), std::min<uint32_t>(bytes, 0x100000u));
            }
            if (getRegU32(ctx, 31) == kUploadFromArena && g_mode == Mode::Off && !g_current)
            {
                g_meshes.clear(); // a game arena the game draws: its objects read for what is in the camera's way
                buildCutaway(rdram);
            }
            if (getRegU32(ctx, 31) == kUploadFromArena && (g_mode != Mode::Off || g_current))
            {
                const uint32_t p = getRegU32(ctx, 4);
                const uint32_t start = p + (Ps2FastRead32(rdram, p) & ~3u);
                const uint32_t bytes = (Ps2FastRead32(rdram, p + 4u) >> 4) * 16u;
                const auto t0 = Clock::now();
                g_meshes.clear();
                dropImages();
                const uint8_t *modData = nullptr; // the mod's own uploads, when there is a mod arena
                uint32_t modSize = 0;
                if (g_current) // the mod's own part 1 (the game still uploads its arena's: our draw doesn't use it)
                {
                    const uint8_t *t = g_current->file.data() + g_current->textures;
                    uint32_t at, size;
                    std::memcpy(&at, t, 4);
                    std::memcpy(&size, t + 4, 4);
                    at &= ~3u;
                    size = (size >> 4) * 16u;
                    if (uint64_t(at) + size <= g_current->texturesBytes)
                    {
                        replayUploads(t + at, size);
                        modData = t + at;
                        modSize = size;
                    }
                }
                else
                    replayUploads(guest(rdram, start), std::min<uint32_t>(bytes, 0x100000u));
                prepareArena(rdram);
                buildCutaway(rdram);
                std::cerr << "[arenas] venue " << Ps2FastRead32(rdram, kVenue) << ": its textures read ("
                          << std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - t0).count()
                          << " ms); our code draws it" << std::endl;
                // Without host images our draw samples the GS's own memory: the mod's textures go there in place of the
                // venue's, if they stay within the arena's part of it (from the lowest block the venue's own uploads use to
                // the shadow picture), so nothing else in GS memory is written over
                if (modData && !(!g_vramTextures && gpu()))
                {
                    uint32_t modFirst = 0, modEnd = 0, gameFirst = 0, gameEnd = 0;
                    const bool inside = uploadBlocks(modData, modSize, modFirst, modEnd) &&
                                        uploadBlocks(guest(rdram, start), std::min<uint32_t>(bytes, 0x100000u), gameFirst, gameEnd) &&
                                        modFirst >= gameFirst && modEnd <= kShadowBlock;
                    if (inside)
                    {
                        g_runtime->memory().submitChainGif(modData, modSize);
                        std::cerr << "[arenas] " << g_current->what << ": its own textures sent to the GS (no host images), "
                                  << "blocks 0x" << std::hex << modFirst << "-0x" << modEnd << std::dec << std::endl;
                        ctx->pc = getRegU32(ctx, 31);
                        return; // the venue's own upload left out
                    }
                    static std::unordered_set<const ModArena *> told;
                    if (told.insert(g_current).second)
                        vendetta_mods::problem() << "[arenas] " << g_current->what << ": its textures reach outside the "
                                                 << "arena's part of the graphics memory: without the graphics card renderer "
                                                 << "the textures of " << venueName(g_current->venue) << " show" << std::endl;
                }
            }
            g_originalUpload(rdram, ctx, runtime);
        }

        // ------------------------------------------------------------------ Choose Stage: a mod's pictures and name

        PS2Runtime::RecompiledFunction g_originalPicture = nullptr;

        // The mod arena that replaces stage n (one at most: a second replacement is refused at start), or null
        const ModArena *replacing(uint32_t stage)
        {
            const ModArena *found = nullptr;
            for (const ModArena &m : g_modArenas)
                if (m.stage == stage)
                    found = &m;
            return found;
        }

        // FUN_00157570(pack, index): a replaced stage's big picture or thumbnail drawn from the mod's PNG over the game's
        // own upload (the game draws its own when the file can't be shown)
        const ModArena *g_drawingNew = nullptr; // FUN_00157A70 drawing a new stage's picture and name (its stand-in's)
        uint32_t g_sheetImage[2] = {};           // the name sheets' own images (the replaced names), 0 = the game's
        uint32_t g_newNameStage = ~0u;           // the stage whose name the new-name image holds
        // The game's two name sheets as uploaded at boot (decoded: RGBA in the GS's alpha, 256 wide, rows of 32): a name
        // strip named "from the game" is the row of the arena it names
        struct NameSheet { std::vector<uint32_t> rgba; uint32_t w = 0, h = 0; };
        NameSheet g_gameSheets[2];

        // The game's name strip of a stage (0-11), kNameScale times larger, into a W-wide picture's row `atRow`
        bool copyGameName(uint32_t stage, std::vector<uint32_t> &into, uint32_t W, uint32_t H, uint32_t atRow)
        {
            const NameSheet &s = g_gameSheets[stage / 8u];
            const uint32_t rowH = 32u * kNameScale, from = (stage & 7u) * 32u;
            if (s.rgba.empty() || stage >= 12u || from + 32u > s.h || W != s.w * kNameScale)
                return false;
            for (uint32_t y = 0; y < rowH && atRow * rowH + y < H; ++y)
                for (uint32_t x = 0; x < W; ++x)
                    into[size_t(atRow * rowH + y) * W + x] = s.rgba[size_t(from + y / kNameScale) * s.w + x / kNameScale];
            return true;
        }
        constexpr uint32_t kNewNameImage = kImageIdBase + 0x08000010u;

        // A new stage's name for its draw: an image the shape of name sheet 1 with the mod's name on row 0 (the stand-in's
        // row), bound at once to the sheet's address around the game's draw of the strip (GS register 0x71)
        void bindNewName(const ModArena &m)
        {
            GSGpuRenderer *renderer = gpu();
            if (!renderer)
                return;
            if (g_newNameStage != m.stage)
            {
                const uint32_t W = 256u * kNameScale, H = 128u * kNameScale, rowH = 32u * kNameScale;
                std::vector<uint32_t> sheet(size_t(W) * H, 0u);
                std::vector<uint8_t> file;
                std::vector<uint32_t> rgba;
                uint32_t pw = 0, ph = 0;
                if (m.gameName != ~0u)
                    copyGameName(m.gameName, sheet, W, H, 0); // the named arena's own strip on the stand-in's row
                else if (!m.name.empty() && vendetta_mods::readWhole(m.name, file) &&
                    gsDecodePicture(file.data(), file.size(), 0, 0, rgba, pw, ph))
                {
                    gsResizePicture(rgba, pw, ph, W, rowH);
                    for (uint32_t i = 0; i < W * rowH; ++i) // PNG alpha (255 = solid) to the GS's (128)
                        sheet[i] = (rgba[i] & 0x00FFFFFFu) | ((((rgba[i] >> 24) * 128u + 127u) / 255u) << 24);
                }
                renderer->setHostImage(kNewNameImage, W, H, std::move(sheet)); // none: a clear strip
                g_newNameStage = m.stage;
            }
            Packet bind;
            bind.ad(0x71u, 0x3081u | (uint64_t(kNewNameImage) << 32));
            send(bind);
        }

        void picture(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            const uint32_t pack = getRegU32(ctx, 4), index = getRegU32(ctx, 5);
            if (g_drawingNew && (pack == 0xCu || pack == 1u))
            {
                if (pack == 0xCu)
                {
                    if (g_drawingNew->gamePicture != ~0u)
                        SET_GPR_U32(ctx, 5, g_drawingNew->gamePicture); // the game's own picture of the arena it names
                    else if (g_drawingNew->picture)
                        vendetta_pictures::show(kBigSlot, g_drawingNew->picture);
                    else
                        vendetta_pictures::hide(kBigSlot);
                }
                else
                    bindNewName(*g_drawingNew);
                g_originalPicture(rdram, ctx, runtime);
                return;
            }
            if (pack == 0xDu && index >= 12u)
            {
                // a new stage's tile: the game's own tile of the arena it names, its thumbnail over stage 0's, or the "?"
                // tile (pack 0xF, 5)
                const ModArena *m = replacing(index);
                if (m && m->gameThumbnail != ~0u)
                    SET_GPR_U32(ctx, 5, m->gameThumbnail); // the game's own upload of that arena's tile
                else if (m && m->thumbnail && vendetta_pictures::show(kThumbSlot, m->thumbnail))
                    SET_GPR_U32(ctx, 5, 0u);
                else
                {
                    SET_GPR_U32(ctx, 4, 0xFu);
                    SET_GPR_U32(ctx, 5, 5u);
                }
                if (m && m->picture)
                    vendetta_pictures::want(m->picture);
                g_originalPicture(rdram, ctx, runtime);
                return;
            }
            if ((pack == 0xCu || pack == 0xDu) && index < 12u)
                if (const ModArena *m = replacing(index))
                {
                    const uint32_t id = pack == 0xCu ? m->picture : m->thumbnail;
                    const uint32_t named = pack == 0xCu ? m->gamePicture : m->gameThumbnail;
                    if (named != ~0u)
                        SET_GPR_U32(ctx, 5, named); // the named arena's own, as the game uploads it
                    else if (id)
                        vendetta_pictures::show(pack == 0xCu ? kBigSlot : kThumbSlot, id);
                    for (uint32_t other : {m->picture, m->thumbnail})
                        if (other)
                            vendetta_pictures::want(other);
                }
            g_originalPicture(rdram, ctx, runtime);
        }

        // At the boot upload of the two name sheets: each sheet with a replaced stage's row decoded from the packet, the
        // mod's name.png painted over that row (the sheet made kNameScale times larger, the game's rows kept as they are),
        // and bound to the sheet's address (GS register 0x70: the image the next upload there draws as)
        void nameSheets(const uint8_t *packet, uint32_t bytes)
        {
            GSGpuRenderer *renderer = gpu();
            if (!renderer)
                return;
            GsScratch sheets;
            sheets.replay(packet, bytes);
            const struct { uint32_t tbp, cbp, th; } layout[2] = {{0x3000u, 0x3080u, 8u}, {0x3081u, 0x30C1u, 7u}};
            auto tex0Of = [&](uint32_t sheet) {
                const auto &l = layout[sheet];
                return uint64_t(l.tbp) | (4ull << 14) | (0x14ull << 20) | (8ull << 26) | (uint64_t(l.th) << 30) | (uint64_t(l.cbp) << 37);
            };
            for (uint32_t sheet = 0; sheet < 2u; ++sheet) // both as the game has them, for names "from the game"
            {
                NameSheet &s = g_gameSheets[sheet];
                if (!sheets.decode(tex0Of(sheet), s.rgba, s.w, s.h))
                    s = NameSheet{};
            }
            for (uint32_t sheet = 0; sheet < 2u; ++sheet)
            {
                std::vector<std::pair<uint32_t, const ModArena *>> rows;
                for (uint32_t stage = 8u * sheet; stage < 8u * sheet + 8u && stage < 12u; ++stage)
                    if (const ModArena *m = replacing(stage); m && (!m->name.empty() || m->gameName != ~0u))
                        rows.push_back({stage & 7u, m});
                if (rows.empty())
                    continue;
                const auto &l = layout[sheet];
                const std::vector<uint32_t> &game = g_gameSheets[sheet].rgba;
                const uint32_t w = g_gameSheets[sheet].w, h = g_gameSheets[sheet].h;
                if (game.empty())
                    continue;
                const uint32_t W = w * kNameScale, H = h * kNameScale;
                std::vector<uint32_t> big(size_t(W) * H);
                for (uint32_t y = 0; y < H; ++y) // the game's names as they are (each texel kNameScale x kNameScale)
                    for (uint32_t x = 0; x < W; ++x)
                        big[size_t(y) * W + x] = game[size_t(y / kNameScale) * w + x / kNameScale];
                size_t painted = 0;
                for (const auto &[row, m] : rows)
                {
                    if (m->gameName != ~0u)
                    {
                        if (copyGameName(m->gameName, big, W, H, row)) // the named arena's own strip on this row
                            ++painted;
                        continue;
                    }
                    std::vector<uint8_t> file;
                    std::vector<uint32_t> rgba;
                    uint32_t pw = 0, ph = 0;
                    if (!vendetta_mods::readWhole(m->name, file) || !gsDecodePicture(file.data(), file.size(), 0, 0, rgba, pw, ph))
                    {
                        vendetta_mods::problem() << "[arenas] " << m->what << ": name.png can't be read as a picture: the game's "
                                                 << "name is shown" << std::endl;
                        continue;
                    }
                    const uint32_t rowH = 32u * kNameScale;
                    gsResizePicture(rgba, pw, ph, W, rowH);
                    for (uint32_t y = 0; y < rowH && (row * rowH + y) < H; ++y)
                        for (uint32_t x = 0; x < W; ++x)
                        {
                            const uint32_t c = rgba[size_t(y) * W + x]; // PNG alpha (255 = solid) to the GS's (128)
                            big[size_t(row * rowH + y) * W + x] = (c & 0x00FFFFFFu) | ((((c >> 24) * 128u + 127u) / 255u) << 24);
                        }
                    ++painted;
                }
                if (!painted)
                    continue;
                const uint32_t id = kImageIdBase + 0x08000000u + sheet; // kept for the whole run (never dropped with an arena's)
                renderer->setHostImage(id, W, H, std::move(big));
                g_sheetImage[sheet] = id;
                Packet bind;
                bind.ad(0x70u, uint64_t(l.tbp) | (uint64_t(id) << 32));
                send(bind);
                std::cerr << "[arenas] Choose Stage's name sheet " << sheet << ": " << painted << " name(s) from the mods" << std::endl;
            }
        }

        // ------------------------------------------------------------------ Choose Stage with any number of places

        PS2Runtime::RecompiledFunction g_originalChooseStage = nullptr, g_originalPictureAndName = nullptr;
        uint32_t g_places = 12;     // the game's 12, then the mods' new arenas
        // a project's "stage order": the stages it names first, in order (the places it leaves out follow in their own
        // order); empty = the game's order
        std::vector<uint32_t> g_stageOrder;
        bool g_ownStageOrder = false;
        bool g_tablesReady = false;
        uint32_t g_lastFlags[12] = {};

        uint32_t *storeWords(uint32_t address) { return reinterpret_cast<uint32_t *>(vendetta_store::host(address)); }

        // The tables in the store: the game's 12 places, pictures and thumbnails, then each new arena's (its stage at
        // the next place, picture id 26 + stage, thumbnail = its stage: both caught by the picture hooks)
        void buildTables(uint8_t *rdram)
        {
            uint32_t *order = storeWords(vendetta_store::kStageOrder), *pictures = storeWords(vendetta_store::kStagePictures);
            uint32_t *thumbs = storeWords(vendetta_store::kStageThumbs);
            for (uint32_t i = 0; i < 12u; ++i)
            {
                order[i] = Ps2FastRead32(rdram, kGameOrder + 4u * i);
                pictures[i] = Ps2FastRead32(rdram, kGamePictures + 4u * i);
                thumbs[i] = Ps2FastRead32(rdram, kGameThumbs + 4u * i);
            }
            g_places = 12;
            for (const ModArena &m : g_modArenas)
                if (m.isNew && g_places < vendetta_store::kStageRoom / 4u)
                {
                    order[g_places] = m.stage;
                    pictures[m.stage] = 26u + m.stage;
                    thumbs[m.stage] = m.stage;
                    ++g_places;
                }
            if (!g_stageOrder.empty())
            {
                // the project's own order: the stages it names, then the rest as they were
                std::vector<uint32_t> places(order, order + g_places), ordered;
                for (uint32_t stage : g_stageOrder)
                    if (std::find(places.begin(), places.end(), stage) != places.end())
                        ordered.push_back(stage);
                for (uint32_t stage : places)
                    if (std::find(ordered.begin(), ordered.end(), stage) == ordered.end())
                        ordered.push_back(stage);
                std::copy(ordered.begin(), ordered.end(), order);
                std::string line;
                for (uint32_t stage : ordered)
                    line += (line.empty() ? "" : ", ") + std::to_string(stage);
                std::cerr << "[arenas] Choose Stage's places in the project's order (by stage): " << line << std::endl;
            }
            g_tablesReady = true;
        }

        uint32_t placeStage(uint32_t place) { return storeWords(vendetta_store::kStageOrder)[place]; }
        bool unlocked(uint32_t place)
        {
            const uint32_t stage = placeStage(place);
            return stage < vendetta_store::kStageRoom / 4u && storeWords(vendetta_store::kStageFlags)[stage] != 0u;
        }

        // FUN_0014e7c8(front end): before each frame, the flags (the game's 12 from + 0xF48, a cheat code's unlocks of the
        // last frame carried back into them; the new ones on), the counts, and the window kept within the places
        // (Random sets it by sixes)
        void chooseStage(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            const uint32_t frontEnd = getRegU32(ctx, 4);
            if (!g_tablesReady)
                buildTables(rdram);
            uint32_t *flags = storeWords(vendetta_store::kStageFlags);
            uint8_t *fe = rdram + (frontEnd & PS2_RAM_MASK);
            for (uint32_t i = 0; i < 12u; ++i)
            {
                uint32_t game = Ps2FastRead32(rdram, frontEnd + 0xF48u + 4u * i);
                if (flags[i] != g_lastFlags[i])
                    game |= flags[i]; // a cheat code unlocked it last frame (the game ORs into the flags it reads)
                std::memcpy(fe + 0xF48u + 4u * i, &game, 4);
                flags[i] = g_lastFlags[i] = game;
            }
            for (uint32_t p = 0; p < g_places; ++p)
                if (placeStage(p) >= 12u)
                    flags[placeStage(p)] = 1u; // the new places (wherever a project's order put them)
            const uint32_t lastStart = g_places - 6u;
            std::memcpy(fe + 0xF78u, &lastStart, 4);
            std::memcpy(fe + 0xF7Cu, &g_places, 4);
            uint32_t cursor = Ps2FastRead32(rdram, frontEnd + 0x58u), window = Ps2FastRead32(rdram, frontEnd + 0x5Cu);
            if (g_ownStageOrder && window + cursor < g_places && !unlocked(window + cursor))
            {
                // the screen opens on place 0 (the game's is always unlocked): a project's order may put a locked
                // arena there, so the cursor goes to the first unlocked place (moving and Random never stop on one)
                for (uint32_t p = 0; p < g_places; ++p)
                    if (unlocked(p))
                    {
                        cursor = p % 6u;
                        window = p - cursor;
                        std::memcpy(fe + 0x58u, &cursor, 4);
                        std::memcpy(fe + 0x5Cu, &window, 4);
                        break;
                    }
            }
            if (window > lastStart)
            {
                cursor = std::min(cursor + (window - lastStart), 5u);
                window = lastStart;
                std::memcpy(fe + 0x58u, &cursor, 4);
                std::memcpy(fe + 0x5Cu, &window, 4);
            }
            g_originalChooseStage(rdram, ctx, runtime);
        }

        // The four helpers (leaf functions, a0 = front end, a1 = a place): the distance to the nearest unlocked place to
        // the left / right (0: none), whether any lies left of the window / right of it (the window starts at a1)
        void helperLeft(uint8_t *, R5900Context *ctx, PS2Runtime *)
        {
            const int32_t from = static_cast<int32_t>(getRegU32(ctx, 5));
            uint32_t distance = 0;
            for (int32_t p = from - 1; p >= 0 && !distance; --p)
                if (unlocked(static_cast<uint32_t>(p)))
                    distance = static_cast<uint32_t>(from - p);
            SET_GPR_U32(ctx, 2, distance);
            ctx->pc = getRegU32(ctx, 31);
        }

        void helperRight(uint8_t *, R5900Context *ctx, PS2Runtime *)
        {
            const uint32_t from = getRegU32(ctx, 5);
            uint32_t distance = 0;
            for (uint32_t p = from + 1; p < g_places && !distance; ++p)
                if (unlocked(p))
                    distance = p - from;
            SET_GPR_U32(ctx, 2, distance);
            ctx->pc = getRegU32(ctx, 31);
        }

        void helperAnyLeft(uint8_t *, R5900Context *ctx, PS2Runtime *)
        {
            const int32_t window = static_cast<int32_t>(getRegU32(ctx, 5));
            uint32_t any = 0;
            for (int32_t p = window - 1; p >= 0 && !any; --p)
                any = unlocked(static_cast<uint32_t>(p)) ? 1u : 0u;
            SET_GPR_U32(ctx, 2, any);
            ctx->pc = getRegU32(ctx, 31);
        }

        void helperAnyRight(uint8_t *, R5900Context *ctx, PS2Runtime *)
        {
            const uint32_t window = getRegU32(ctx, 5);
            uint32_t any = 0;
            for (uint32_t p = window + 6u; p < g_places && !any; ++p)
                any = unlocked(p) ? 1u : 0u;
            SET_GPR_U32(ctx, 2, any);
            ctx->pc = getRegU32(ctx, 31);
        }

        // FUN_00157A70(ctx, {x, y, id}): a new stage's big picture and name drawn through a stand-in's (stage 8's id: its
        // picture slot and name sheet 1's row 0), the mod's PNGs shown there by the picture hook; afterwards the sheet's
        // own image put back. Never waits: the work after it is safe.
        void pictureAndName(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            const uint32_t at = getRegU32(ctx, 5) + 8u, ra = getRegU32(ctx, 31);
            const uint32_t id = Ps2FastRead32(rdram, at);
            const ModArena *m = id >= 38u ? replacing(id - 26u) : nullptr;
            if (!m)
            {
                g_originalPictureAndName(rdram, ctx, runtime);
                return;
            }
            const uint32_t standIn = 26u + kStandInStage;
            std::memcpy(rdram + (at & PS2_RAM_MASK), &standIn, 4);
            g_drawingNew = m;
            g_originalPictureAndName(rdram, ctx, runtime);
            g_drawingNew = nullptr;
            if (ctx->pc == ra)
                std::memcpy(rdram + (at & PS2_RAM_MASK), &id, 4);
            Packet restore;
            restore.ad(0x71u, 0x3081u | (uint64_t(g_sheetImage[1]) << 32)); // the sheet's own image, or none
            send(restore);
        }

        // ------------------------------------------------------------------ the arena's set-up: the crowd, a mod's arena

        PS2Runtime::RecompiledFunction g_originalSetUp = nullptr;

        uint32_t word(const uint8_t *p)
        {
            uint32_t v;
            std::memcpy(&v, p, 4);
            return v;
        }

        // A VIF1 stream's batch data (each UNPACK with FLG to VU 0: a batch's vertices, strips and triangles) zeroed: what
        // a stand-in leaves out. The setup rows (tags, slots, matrices, the colour scale) stay: the game writes there.
        void zeroBatches(uint8_t *stream, uint32_t bytes)
        {
            uint32_t o = 0;
            while (o + 4u <= bytes)
            {
                const uint32_t code = word(stream + o);
                const uint32_t imm = code & 0xFFFFu, num = (code >> 16) & 0xFFu, cmd = (code >> 24) & 0x7Fu;
                o += 4u;
                if (cmd >= 0x60u)
                {
                    const uint32_t vn = (cmd >> 2) & 3u, vl = cmd & 3u, n = num ? num : 256u;
                    const uint32_t size = ((n * (vn + 1u) * (32u >> vl) / 8u) + 3u) & ~3u;
                    if ((imm & 0x8000u) && (imm & 0x3FFu) == 0u)
                        std::memset(stream + o, 0, std::min(size, bytes - std::min(bytes, o)));
                    o += size;
                    continue;
                }
                switch (cmd)
                {
                case 0x20: o += 4u; break;                                  // STMASK
                case 0x30: case 0x31: o += 16u; break;                      // STROW, STCOL
                case 0x4A: o += (num ? num : 256u) * 8u; break;             // MPG
                case 0x50: case 0x51: o += (imm ? imm : 65536u) * 16u; break; // DIRECT, DIRECTHL
                case 0x00: case 0x01: case 0x02: case 0x03: case 0x04: case 0x05: case 0x06: case 0x07:
                case 0x10: case 0x11: case 0x13: case 0x14: case 0x15: case 0x17:
                    break;
                default:
                    return; // not a stream this knows: the rest left
                }
            }
        }

        // A model part (a rope, a crowd person: {stream offset, stream bytes, bones, 0}, bones, the stream) at `at` in a
        // copy of `bytes`: its batches zeroed
        void zeroPart(uint8_t *copy, uint32_t bytes, uint32_t at)
        {
            if (uint64_t(at) + 16u > bytes)
                return;
            const uint32_t stream = at + (word(copy + at) & ~3u), size = word(copy + at + 4u);
            if (stream > at && uint64_t(stream) + size <= bytes)
                zeroBatches(copy + stream, size);
        }

        // The stand-in scene: the mod's scene, its objects' triangles left out (in place, so every offset stays and our
        // draw finds them at the same offset in the mod's file): the meshes' batches, the posts' vertices and triangles
        // (ids 81-92, the High Poly venues' format), the rope's batches; the directory, the lights (LIT), the picture cards
        // (BBD), the header (the rope spring) and every object's own header and setup rows kept.
        // One object of a copied scene (part `id` at `object`) without its triangles
        void zeroObject(uint8_t *copy, uint32_t bytes, uint32_t object, int32_t id, bool highPoly)
        {
            if (id < 0 || object < 0x14u || uint64_t(object) + 0x80u > bytes)
                return; // the picture cards (-1), the lights (-2), or nothing
            if ((highPoly && id >= 81 && id <= 92) || vendetta_ring::cornerPiece(id))
            {
                const uint64_t end = uint64_t(object) + 16u + 64ull * word(copy + object) + 6ull * word(copy + object + 4u);
                if (end <= bytes)
                    std::memset(copy + object + 16u, 0, static_cast<size_t>(end - object - 16u));
                return;
            }
            bool zeroHead = true; // a mesh: {QWC, 0x7C zero bytes}, then its stream
            for (uint32_t k = 4; k < 0x80u && zeroHead; k += 4)
                zeroHead = word(copy + object + k) == 0u;
            const uint32_t qwc = word(copy + object);
            if (zeroHead && qwc && uint64_t(object) + 0x80u + 16ull * qwc <= bytes)
                zeroBatches(copy + object + 0x80u, 16u * qwc);
            else if (id == 2)
                zeroPart(copy, bytes, object); // the rope: a model part
        }

        void zeroScene(uint8_t *copy, uint32_t bytes, bool highPoly)
        {
            const uint32_t count = std::min<uint32_t>(word(copy), (bytes - std::min<uint32_t>(bytes, 0x14u)) / 8u);
            for (uint32_t i = 0; i < count; ++i)
            {
                const uint32_t entry = 0x14u + 8u * i;
                zeroObject(copy, bytes, entry + 4u + word(copy + entry + 4u), static_cast<int32_t>(word(copy + entry)),
                           highPoly);
            }
        }

        // A part's bytes, told from the part itself: the picture cards and the lights {"BBD " / "LIT ", the bytes after
        // these 8}, a post (ids 81-92 in the High Poly venues) {vertices, triangles, ..} + 64 v + 6 t, a mesh {QWC, 0x7C
        // zero bytes} + QWC quadwords, the rope a model part {stream offset, stream bytes, ..}; never past `limit` (the next
        // part, or the scene's end), which is also the size of anything else (every game scene's parts are one of these
        // but the four leftovers no code looks up: venue 5's 49, 249, 349 and venue 28's 1)
        uint32_t partBytes(const uint8_t *scene, uint32_t object, uint32_t limit, int32_t id, bool highPoly)
        {
            if (object + 16u > limit)
                return 0u;
            const uint32_t room = limit - object;
            const uint8_t *p = scene + object;
            uint64_t size = 0;
            if (std::memcmp(p, "BBD ", 4) == 0 || std::memcmp(p, "LIT ", 4) == 0)
                size = 8ull + word(p + 4u);
            else if ((highPoly && id >= 81 && id <= 92) || vendetta_ring::cornerPiece(id))
                size = 16ull + 64ull * word(p) + 6ull * word(p + 4u);
            else
            {
                bool mesh = room >= 0x80u && word(p) != 0u;
                for (uint32_t k = 4; k < 0x80u && mesh; k += 4)
                    mesh = word(p + k) == 0u;
                if (mesh)
                    size = 0x80ull + 16ull * word(p);
                else if (id == 2)
                    size = uint64_t(word(p) & ~3u) + word(p + 4u);
            }
            return size && size <= room ? static_cast<uint32_t>(size) : room;
        }

        // The parts in a scene's directory whose objects lie inside it, {id, offset} (empty: not a scene)
        std::vector<std::pair<int32_t, uint32_t>> sceneParts(const uint8_t *scene, uint32_t bytes)
        {
            std::vector<std::pair<int32_t, uint32_t>> parts;
            if (bytes < 0x14u || word(scene) > (bytes - 0x14u) / 8u)
                return parts;
            for (uint32_t i = 0, count = word(scene); i < count; ++i)
            {
                const uint32_t entry = 0x14u + 8u * i;
                const uint32_t object = entry + 4u + word(scene + entry + 4u); // 32-bit, as the game adds it
                if (object >= 0x14u && uint64_t(object) + 16u <= bytes)
                    parts.emplace_back(static_cast<int32_t>(word(scene + entry)), object);
            }
            return parts;
        }

        bool hasPart(const std::vector<std::pair<int32_t, uint32_t>> &parts, int32_t id)
        {
            return std::any_of(parts.begin(), parts.end(), [id](const auto &p) { return p.first == id; });
        }

        // The stand-in's fuller list of parts, when the mod's file leaves parts of its venue out (`left`: the venue's
        // {id, offset in its scene}): after the stand-in scene, the scene's header with the file's own directory pointed
        // back at its objects (each where it is, so our draw still finds it at the same offset in the file), then one
        // entry for each part left out, pointing at an empty part of ours after the list: a copy of the venue's own part
        // without its triangles (whatever the venue's code writes there lands where it expects; our draw draws nothing
        // there), the picture cards as none, the lights as the venue's. False: no room (a mods.log line).
        bool fillIn(const uint8_t *game, ModArena &m, const std::vector<std::pair<int32_t, uint32_t>> &left, bool highPoly)
        {
            using vendetta_store::kArenaScene;
            uint8_t *scene = vendetta_store::host(kArenaScene);
            const uint32_t own = std::min<uint32_t>(word(scene), (m.sceneBytes - 0x14u) / 8u);
            const uint32_t list = (m.sceneBytes + 15u) & ~15u;
            const uint32_t entries = own + static_cast<uint32_t>(left.size());
            std::vector<uint32_t> starts; // the venue's parts in order, for each one's limit
            for (const auto &[id, object] : sceneParts(game, kGameSceneBytes))
                starts.push_back(object);
            std::sort(starts.begin(), starts.end());
            uint64_t at = (uint64_t(list) + 0x14u + 8ull * entries + 15u) & ~15ull;
            std::vector<std::pair<uint32_t, uint32_t>> placed; // {where, bytes} of each empty part
            for (const auto &[id, object] : left)
            {
                const auto next = std::upper_bound(starts.begin(), starts.end(), object);
                const uint32_t bytes = id == -1 ? 16u
                                                : partBytes(game, object, next == starts.end() ? kGameSceneBytes : *next, id,
                                                            highPoly);
                placed.emplace_back(static_cast<uint32_t>(at), bytes);
                at = (at + bytes + 15u) & ~15ull;
            }
            if (at > vendetta_store::kArenaSceneRoom)
            {
                vendetta_mods::problem() << "[arenas] " << m.what << ": model.arena is too big with the parts it leaves out put "
                                         << "in empty (the scene up to 4 MB): the game's own arena is used" << std::endl;
                return false;
            }
            std::memcpy(scene + list, scene, 0x14u); // the header (the colours, the rope spring)
            std::memcpy(scene + list, &entries, 4);
            for (uint32_t i = 0; i < own; ++i)
            {
                const uint32_t from = 0x14u + 8u * i, to = list + 0x14u + 8u * i;
                const uint32_t object = from + 4u + word(scene + from + 4u), offset = object - (to + 4u); // 32-bit
                std::memcpy(scene + to, scene + from, 4);
                std::memcpy(scene + to + 4u, &offset, 4);
            }
            std::string ids;
            for (size_t i = 0; i < left.size(); ++i)
            {
                const auto [id, object] = left[i];
                const auto [where, bytes] = placed[i];
                const uint32_t to = list + 0x14u + 8u * (own + static_cast<uint32_t>(i)), offset = where - (to + 4u);
                std::memcpy(scene + to, &id, 4);
                std::memcpy(scene + to + 4u, &offset, 4);
                if (id == -1)
                {
                    const uint32_t none[4] = {0x20444242u, 8u, 0u, 0u}; // "BBD ", the bytes after, no entries, no animations
                    std::memcpy(scene + where, none, sizeof(none));
                }
                else
                {
                    std::memcpy(scene + where, game + object, bytes);
                    // its own sizes (the copy holds the whole part): at least a mesh head's room for the test of its kind
                    zeroObject(scene, std::min<uint32_t>(vendetta_store::kArenaSceneRoom, where + std::max(bytes, 0x80u)),
                               where, id, highPoly);
                }
                ids += (i ? ", " : "") + std::to_string(id);
            }
            m.sceneAt = kArenaScene + list;
            m.emptyFrom = kArenaScene + placed.front().first;
            m.emptyTo = kArenaScene + static_cast<uint32_t>(at);
            m.standInBytes = static_cast<uint32_t>(at);
            std::cerr << "[arenas] " << m.what << ": leaves out part" << (left.size() > 1 ? "s " : " ") << ids << " of "
                      << venueName(m.venue) << ": not drawn" << (hasPart(left, -2) ? " (the lights: " + venueName(m.venue) + "'s)" : "")
                      << std::endl;
            return true;
        }

        // ------------------------------------------------------------------ the marks (part -3, "DRAW")
        //
        // {"DRAW", u32 the bytes after these 8, then UTF-8 JSON}: {"version": 1, "pieces": [{"part": id, "glow": bool,
        // "see-through": bool, "writes depth": bool, "scroll": [u, v] (texture widths a step), "slide": {"by": [x, y,
        // z], "speed": units a step} (there and back), "faces camera": bool, "copies": [{"at": [x, y, z], "start":
        // clock}], "flips": [{"slot": n, "width": w, "height": h, "bits": 4 | 8 | 16 | 24 | 32, "length": steps,
        // "start": clock, "frames": [{"picture": TBP, "palette": CBP, "steps": n}]}] (or one as "flip")}]}. A
        // camera-facing piece's copies each run their own clock of its first flip. Glow over see-through over
        // solid; a mesh part with no mark is drawn solid; the game's own parts (2, 81-92, 98, 99, below 0) take none.
        bool reservedPart(int32_t id)
        {
            return id < 0 || id == 2 || (id >= 81 && id <= 92) || id == 98 || id == 99 || vendetta_ring::cornerPiece(id);
        }

        void resetMarks(ModArena &m)
        {
            for (Mark &k : m.marks)
            {
                k.counter[0] = k.counter[1] = 0.0f;
                k.travelled = 0.0f;
                for (MarkFlip &f : k.flips)
                {
                    f.clock = f.start;
                    f.shown = false;
                    f.shownTex0 = 0;
                }
                for (MarkCopy &c : k.copies)
                    c.clock = c.start;
                k.object = 0;
            }
        }

        // False: the file has no part -3 (drawn as before)
        bool readMarks(ModArena &m)
        {
            m.marks.clear();
            m.marked = false;
            const uint8_t *scene = m.file.data() + m.scene;
            const auto parts = sceneParts(scene, m.sceneBytes);
            const auto draw = std::find_if(parts.begin(), parts.end(), [](const auto &p) { return p.first == -3; });
            if (draw == parts.end())
                return false;
            m.marked = true;
            const uint32_t at = draw->second;
            auto problem = [&](const std::string &what) {
                vendetta_mods::problem() << "[arenas] " << m.what << ": model.arena's marks (part -3): " << what << std::endl;
            };
            std::vector<int32_t> marked;
            if (uint64_t(at) + 8u > m.sceneBytes || std::memcmp(scene + at, "DRAW", 4) != 0 ||
                uint64_t(at) + 8u + word(scene + at + 4u) > m.sceneBytes)
                problem("not a DRAW part, or it runs past the scene: every part drawn solid");
            else
            {
                const std::string text(reinterpret_cast<const char *>(scene + at + 8u), word(scene + at + 4u));
                vendetta_mods::Json json;
                std::string error;
                const vendetta_mods::Json *pieces = nullptr;
                if (!vendetta_mods::parseJson(text.substr(0, text.find('\0')), json, error) || !json.isObject() ||
                    !(pieces = json.find("pieces")) || !pieces->isArray())
                    problem("can't be read (" + (error.empty() ? std::string("no \"pieces\" list") : error) +
                            "): every part drawn solid");
                else
                    for (const vendetta_mods::Json &p : pieces->items)
                    {
                        auto num = [&](const vendetta_mods::Json *j, double fallback) {
                            return j && j->type == vendetta_mods::Json::Type::Number ? j->number : fallback;
                        };
                        auto yes = [&](const char *key) {
                            const vendetta_mods::Json *j = p.find(key);
                            return j && j->type == vendetta_mods::Json::Type::Bool && j->boolean;
                        };
                        const vendetta_mods::Json *partJ = p.isObject() ? p.find("part") : nullptr;
                        if (!partJ || partJ->type != vendetta_mods::Json::Type::Number)
                        {
                            problem("a piece without its part number: left out");
                            continue;
                        }
                        Mark k;
                        k.part = static_cast<int32_t>(partJ->number);
                        if (reservedPart(k.part))
                        {
                            problem("part " + std::to_string(k.part) + " is drawn by the game's own code (the rope, the ring, "
                                    "the shadow, the lights, the picture cards): its marks are ignored");
                            continue;
                        }
                        if (std::find(marked.begin(), marked.end(), k.part) != marked.end())
                        {
                            problem("part " + std::to_string(k.part) + " is marked twice: the first marks used");
                            continue;
                        }
                        k.blend = yes("glow") ? Mark::Blend::Glow : yes("see-through") ? Mark::Blend::SeeThrough : Mark::Blend::Solid;
                        k.writesDepth = k.blend == Mark::Blend::SeeThrough && yes("writes depth");
                        if (const vendetta_mods::Json *j = p.find("scroll"); j && j->isArray() && j->items.size() >= 2)
                        {
                            k.speed[0] = static_cast<float>(num(&j->items[0], 0.0));
                            k.speed[1] = static_cast<float>(num(&j->items[1], 0.0));
                            k.scrolls = true;
                        }
                        if (const vendetta_mods::Json *j = p.find("slide"); j && j->isObject())
                        {
                            const vendetta_mods::Json *by = j->find("by");
                            float v[3] = {};
                            if (by && by->isArray() && by->items.size() >= 3)
                                for (int i = 0; i < 3; ++i)
                                    v[i] = static_cast<float>(num(&by->items[i], 0.0));
                            k.distance = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
                            k.slideSpeed = static_cast<float>(num(j->find("speed"), 0.0));
                            if (k.distance > 0.0f && k.slideSpeed > 0.0f)
                            {
                                for (int i = 0; i < 3; ++i)
                                    k.unit[i] = v[i] / k.distance;
                                k.slides = true;
                            }
                            else
                                problem("part " + std::to_string(k.part) + "'s slide has no distance or speed: it stays");
                        }
                        k.faces = yes("faces camera");
                        if (const vendetta_mods::Json *j = p.find("copies"); k.faces && j && j->isArray())
                            for (const vendetta_mods::Json &c : j->items)
                            {
                                MarkCopy copy;
                                if (const vendetta_mods::Json *a = c.find("at"); a && a->isArray() && a->items.size() >= 3)
                                    for (int i = 0; i < 3; ++i)
                                        copy.at[i] = static_cast<float>(num(&a->items[i], 0.0));
                                copy.start = static_cast<float>(num(c.find("start"), 0.0));
                                k.copies.push_back(copy);
                            }
                        if (k.faces && k.copies.empty())
                            k.copies.push_back({}); // one copy at the piece's own origin
                        std::vector<const vendetta_mods::Json *> flips;
                        if (const vendetta_mods::Json *f = p.find("flips"); f && f->isArray())
                            for (const vendetta_mods::Json &x : f->items)
                                flips.push_back(&x);
                        if (const vendetta_mods::Json *f = p.find("flip"); f && f->isObject())
                            flips.push_back(f);
                        for (const vendetta_mods::Json *f : flips)
                        {
                            MarkFlip flip;
                            flip.slot = static_cast<uint32_t>(num(f->find("slot"), 0.0));
                            flip.width = static_cast<uint32_t>(num(f->find("width"), 0.0));
                            flip.height = static_cast<uint32_t>(num(f->find("height"), 0.0));
                            flip.bpp = static_cast<uint32_t>(num(f->find("bits"), 8.0));
                            flip.start = static_cast<float>(num(f->find("start"), 0.0));
                            double total = 0.0;
                            if (const vendetta_mods::Json *fr = f->find("frames"); fr && fr->isArray())
                                for (const vendetta_mods::Json &x : fr->items)
                                {
                                    MarkFrame frame;
                                    frame.picture = static_cast<uint32_t>(num(x.find("picture"), 0.0));
                                    frame.palette = static_cast<uint32_t>(num(x.find("palette"), 0.0));
                                    frame.steps = static_cast<int32_t>(num(x.find("steps"), 1.0));
                                    total += frame.steps;
                                    flip.frames.push_back(frame);
                                }
                            flip.length = static_cast<float>(num(f->find("length"), total));
                            if (flip.frames.empty() || !flip.width || !flip.height)
                                problem("part " + std::to_string(k.part) + " has flipping pictures with no frames or no size: "
                                        "left out");
                            else
                                k.flips.push_back(std::move(flip));
                        }
                        marked.push_back(k.part);
                        m.marks.push_back(std::move(k));
                    }
            }
            // every other mesh part of the file drawn solid, in the file's order (the first of two parts with one id)
            for (const auto &[id, object] : parts)
            {
                if (reservedPart(id) || std::find(marked.begin(), marked.end(), id) != marked.end())
                    continue;
                bool mesh = uint64_t(object) + 0x80u <= m.sceneBytes && word(scene + object) != 0u;
                for (uint32_t k = 4; k < 0x80u && mesh; k += 4)
                    mesh = word(scene + object + k) == 0u;
                if (!mesh)
                    continue;
                Mark k;
                k.part = id;
                marked.push_back(id);
                m.marks.push_back(k);
            }
            size_t kinds[3] = {}, scrolls = 0, slides = 0, faces = 0, flips = 0;
            for (const Mark &k : m.marks)
            {
                ++kinds[static_cast<int>(k.blend)];
                scrolls += k.scrolls;
                slides += k.slides;
                faces += k.faces;
                flips += !k.flips.empty();
            }
            std::cerr << "[arenas] " << m.what << ": drawn by its own marks: " << m.marks.size() << " pieces (" << kinds[0]
                      << " solid, " << kinds[1] << " see-through, " << kinds[2] << " glowing; " << scrolls << " scrolling, "
                      << slides << " sliding, " << faces << " facing the camera, " << flips << " flipping pictures)" << std::endl;
            resetMarks(m);
            return true;
        }

        // The mod arena's file read and its stand-in put in the store: the scene at kArenaScene, the crowd's people (each
        // model without its triangles) and clips where the game's crowd code reads them. False: unusable (a mods.log line;
        // the game's own arena is used).
        bool loadModArena(const uint8_t *rdram, ModArena &m)
        {
            const char *const instead = ": the game's own arena is used";
            std::vector<uint8_t> file;
            const std::filesystem::path model = m.modelFolder / "model.arena";
            if (!vendetta_mods::readWhole(model, file))
            {
                vendetta_mods::problem() << "[arenas] " << m.what << ": model.arena can't be read" << instead << std::endl;
                return false;
            }
            if (file.size() < 0x40u || std::memcmp(file.data(), "DJARENA1", 8) != 0)
            {
                vendetta_mods::problem() << "[arenas] " << m.what << ": model.arena is not an arena in the game's format"
                                         << instead << std::endl;
                return false;
            }
            auto part = [&](uint32_t at, uint32_t &offset, uint32_t &bytes) {
                offset = word(file.data() + at);
                bytes = word(file.data() + at + 4u);
                return bytes == 0u || (offset >= 0x40u && uint64_t(offset) + bytes <= file.size());
            };
            if (!part(0x10, m.scene, m.sceneBytes) || !part(0x18, m.textures, m.texturesBytes) ||
                !part(0x30, m.people, m.peopleBytes) || !part(0x38, m.clips, m.clipsBytes) || m.sceneBytes < 0x14u ||
                m.texturesBytes < 8u)
            {
                vendetta_mods::problem() << "[arenas] " << m.what << ": model.arena is damaged (a part runs past the file)"
                                         << instead << std::endl;
                return false;
            }
            // the textures' own header: {the upload data's offset, its size}, inside the part
            if (uint64_t(word(file.data() + m.textures) & ~3u) + (word(file.data() + m.textures + 4u) >> 4) * 16ull >
                m.texturesBytes)
            {
                vendetta_mods::problem() << "[arenas] " << m.what << ": model.arena's textures are damaged (their uploads "
                                         << "run past their part)" << instead << std::endl;
                return false;
            }
            const uint32_t venue = word(file.data() + 0x0C);
            if (venue != m.venue)
            {
                vendetta_mods::problem() << "[arenas] " << m.what << ": model.arena changed since the game started (made from "
                                         << "venue " << venue << ", was " << m.venue << ")" << instead << std::endl;
                return false;
            }
            if (m.sceneBytes > vendetta_store::kArenaSceneRoom || m.peopleBytes > vendetta_store::kCrowdRoom ||
                m.clipsBytes > vendetta_store::kCrowdRoom)
            {
                vendetta_mods::problem() << "[arenas] " << m.what << ": model.arena is too big (the scene up to 4 MB, the crowd "
                                         << "and its clips up to 3 MB each)" << instead << std::endl;
                return false;
            }
            // the parts of the arena it was made from (that venue's scene, loaded behind it) the file leaves out: what the
            // file holds is what the match shows, but the venue's own code looks each part up by its number and, for one
            // that isn't there, uses address 0 (the set-up writes into 98 / 99, the ropes' bones are written into 2, the
            // picture cards patch by slot, the lights -2 are read), so each gets an empty part of ours (fillIn)
            const bool highPoly = m.venue < 12u || m.venue >= 24u;
            const uint8_t *game = rdram + kGameScene;
            const auto mine = sceneParts(file.data() + m.scene, m.sceneBytes);
            const auto theirs = sceneParts(game, kGameSceneBytes);
            std::vector<std::pair<int32_t, uint32_t>> left;
            for (const auto &part : theirs)
                if (!hasPart(mine, part.first) && !hasPart(left, part.first))
                    left.push_back(part);
            if (theirs.empty())
            {
                // the venue's scene not readable (never seen): nothing to copy, so the parts every arena's code reaches for
                std::string missing;
                for (const int32_t id : {2, 98, 99, -2})
                    if (!hasPart(mine, id))
                        missing += (missing.empty() ? "" : ", ") + std::to_string(id);
                if (!missing.empty())
                {
                    vendetta_mods::problem() << "[arenas] " << m.what << ": model.arena leaves out parts " << missing << " of "
                                             << venueName(m.venue) << ", whose own scene can't be read" << instead << std::endl;
                    return false;
                }
            }
            m.file = std::move(file);
            readMarks(m);
            // the stand-in scene
            uint8_t *scene = vendetta_store::host(vendetta_store::kArenaScene);
            std::memcpy(scene, m.file.data() + m.scene, m.sceneBytes);
            if (!g_fullStandIn)
                zeroScene(scene, m.sceneBytes, highPoly);
            if (m.marked && !(g_fullStandIn && g_mode == Mode::Check))
                for (const auto &[id, object] : sceneParts(scene, m.sceneBytes))
                    if (id == -1 && uint64_t(object) + 16u <= m.sceneBytes)
                    {
                        // marked: the venue's picture card loop finds none (it would patch and draw the pieces itself)
                        const uint32_t none[4] = {0x20444242u, 8u, 0u, 0u};
                        std::memcpy(scene + object, none, sizeof(none));
                    }
            m.sceneAt = vendetta_store::kArenaScene;
            m.standInBytes = m.sceneBytes;
            m.emptyFrom = m.emptyTo = 0u;
            if (!left.empty() && !fillIn(game, m, left, highPoly))
                return false;
            // the crowd: its people (each model without its triangles) and their clips; none = no one ("AUD ", 8, 0)
            uint8_t *people = vendetta_store::host(kCrowd);
            bool crowd = m.peopleBytes >= 0x10u;
            if (crowd && m.clipsBytes == 0u && word(m.file.data() + m.people + 8u) != 0u)
            {
                // without its clips the people would be posed from whatever the store held (the last arena's)
                vendetta_mods::problem() << "[arenas] " << m.what << ": model.arena's crowd has no clips (its PAK part): "
                                         << "no 3-D crowd" << std::endl;
                crowd = false;
            }
            if (crowd)
            {
                std::memcpy(people, m.file.data() + m.people, m.peopleBytes);
                const uint32_t count = std::min<uint32_t>(word(people + 8u), (m.peopleBytes - 0x10u) / 0x70u);
                // each person's four model pointers (self-relative): model 0 is the person, model 1 the DJ's stand-in
                // while Funkmaster Flex fights (stages 0, 6, 7, 10, 11: the game draws the DJ's model 1 then), 2 and 3
                // never drawn; one leading outside the crowd is pointed at model 0
                for (uint32_t i = 0; i < count && crowd; ++i)
                {
                    const uint32_t at0 = 0x10u + 0x70u * i, model0 = at0 + word(people + at0);
                    if (model0 >= m.peopleBytes)
                    {
                        vendetta_mods::problem() << "[arenas] " << m.what << ": model.arena's crowd person " << i
                                                 << " has no model: no 3-D crowd" << std::endl;
                        crowd = false;
                        break;
                    }
                    for (uint32_t k = 1; k < 4u; ++k)
                    {
                        const uint32_t at = at0 + 4u * k;
                        if (at + word(people + at) >= m.peopleBytes)
                        {
                            const uint32_t to = model0 - at;
                            std::memcpy(people + at, &to, 4);
                        }
                    }
                }
                for (uint32_t i = 0; i < count && crowd && !g_fullStandIn; ++i)
                    for (uint32_t k = 0; k < 4u; ++k)
                    {
                        const uint32_t at = 0x10u + 0x70u * i + 4u * k;
                        const uint32_t model = at + word(people + at); // the models' pointers are self-relative
                        if (model < m.peopleBytes)
                            zeroPart(people, m.peopleBytes, model); // a model shared by several pointers: zeroed once more
                    }
            }
            if (!crowd)
            {
                const uint32_t empty[4] = {0x20445541u, 8u, 0u, 0u}; // "AUD ", size, no people
                std::memcpy(people, empty, sizeof(empty));
            }
            else
                std::memcpy(vendetta_store::host(vendetta_store::kCrowdClips), m.file.data() + m.clips, m.clipsBytes);
            std::cerr << "[arenas] " << m.what << ": in place of stage " << m.stage << ", venue " << m.venue << " behind it (" << m.file.size() / 1024
                      << " KB; the stand-in scene " << m.sceneBytes / 1024 << " KB, the crowd " << m.peopleBytes / 1024
                      << " KB without its triangles)" << std::endl;
            return true;
        }

        // FUN_001a1c38(venue, scene): the game's crowd (the loader's buffers) copied where its crowd code reads it, or a
        // mod arena's stand-in in its place (a1 = the stand-in scene), before the set-up reads any of it
        // A mod arena's fly-in: the camera path its venue uses pointed at the mod's own (in the store) while it is loaded,
        // the game's put back at the next venue's load
        uint32_t g_redirectedPath = ~0u, g_gamePathOffset = 0;

        void restoreFlyIn(uint8_t *rdram)
        {
            if (g_redirectedPath == ~0u)
                return;
            std::memcpy(rdram + kCameraPaths + 4u * g_redirectedPath, &g_gamePathOffset, 4);
            g_redirectedPath = ~0u;
        }

        void redirectFlyIn(uint8_t *rdram, const ModArena &m)
        {
            if (m.flyIn.empty() || m.venue >= 28u)
                return;
            const uint32_t path = word(rdram + kFlyInPaths + 4u * m.venue);
            if (path >= 369u)
                return;
            std::memcpy(vendetta_store::host(vendetta_store::kArenaFlyIn), m.flyIn.data(), m.flyIn.size());
            const uint32_t entry = kCameraPaths + 4u * path;
            g_gamePathOffset = word(rdram + entry);
            g_redirectedPath = path;
            const uint32_t offset = vendetta_store::kArenaFlyIn - entry; // self-relative
            std::memcpy(rdram + entry, &offset, 4);
        }

        // A mod arena's own lights: the loaded scene's light entry (its directory's part -2, found by everything that lights
        // the wrestlers and the crowd: func_1A1BD0) pointed at the mod's light sets (in the store) before the set-up starts
        // their clocks; the scene's own put back at the next set-up, if that scene is still there
        uint32_t g_lightsEntry = 0, g_lightsOffset = 0, g_sceneLightsOffset = 0;

        uint8_t *sceneHost(uint8_t *rdram, uint32_t at)
        {
            return at >= vendetta_store::kFixedArea ? vendetta_store::host(at) : rdram + at;
        }

        void restoreLights(uint8_t *rdram)
        {
            if (!g_lightsEntry)
                return;
            uint8_t *entry = sceneHost(rdram, g_lightsEntry);
            uint32_t now = 0;
            std::memcpy(&now, entry, 4);
            if (now == g_lightsOffset)
                std::memcpy(entry, &g_sceneLightsOffset, 4);
            if (g_log)
                std::cerr << "[arenas] the last arena's own lights: " << (now == g_lightsOffset ? "its scene still there, put back"
                                                                                  : "its scene gone, nothing to put back") << std::endl;
            g_lightsEntry = 0;
        }

        bool useLights(uint8_t *rdram, const ModArena &m, uint32_t scene)
        {
            if (m.lights.empty())
                return false;
            const uint8_t *head = sceneHost(rdram, scene);
            uint32_t count = 0;
            std::memcpy(&count, head, 4);
            for (uint32_t i = 0; i < count && i < 4096u; ++i)
            {
                int32_t id = 0;
                std::memcpy(&id, head + 0x14u + 8u * i, 4);
                if (id != -2)
                    continue;
                std::memcpy(vendetta_store::host(vendetta_store::kArenaLights), m.lights.data(), m.lights.size());
                g_lightsEntry = scene + 0x18u + 8u * i;
                g_lightsOffset = vendetta_store::kArenaLights - g_lightsEntry; // self-relative
                uint8_t *entry = sceneHost(rdram, g_lightsEntry);
                std::memcpy(&g_sceneLightsOffset, entry, 4);
                if (g_log)
                {
                    const uint8_t *own = sceneHost(rdram, g_lightsEntry + g_sceneLightsOffset);
                    uint32_t after = 0;
                    std::memcpy(&after, own + 4, 4);
                    std::cerr << "[arenas] " << m.what << ": lights of " << m.lights.size() << " bytes for the scene's " << after + 8u
                              << (after + 8u == m.lights.size() && std::memcmp(own, m.lights.data(), m.lights.size()) == 0
                                      ? ", the same byte for byte" : ", changed") << std::endl;
                }
                std::memcpy(entry, &g_lightsOffset, 4);
                return true;
            }
            vendetta_mods::problem() << "[arenas] " << m.what << ": its model has no lights to put its own in place of: they are "
                                     << "left out" << std::endl;
            return false;
        }

        // The fade follows a mod's own posts: each piece's spot moved by as much as the mod moved that piece from the venue
        // it was made from (the middle of its box across the floor, the mod's file against the venue's own scene, which
        // the loader read into its buffer); an unmoved piece keeps the game's spot exactly. Put back at the next load.
        float g_gameSpots[16 * 3] = {};
        bool g_spotsMoved = false;

        void restoreSpots(uint8_t *rdram)
        {
            if (g_spotsMoved)
                std::memcpy(rdram + kPieceSpots, g_gameSpots, sizeof(g_gameSpots));
            g_spotsMoved = false;
        }

        // A post-format piece's box middle across the floor (x, z); false: not found or not a post
        bool pieceMiddle(const uint8_t *scene, uint32_t sceneBytes, int32_t wanted, float &x, float &z)
        {
            if (sceneBytes < 0x14u)
                return false;
            const uint32_t count = std::min<uint32_t>(word(scene), (sceneBytes - 0x14u) / 8u);
            for (uint32_t i = 0; i < count; ++i)
            {
                const uint32_t entry = 0x14u + 8u * i;
                if (static_cast<int32_t>(word(scene + entry)) != wanted)
                    continue;
                const uint32_t object = entry + 4u + word(scene + entry + 4u);
                if (uint64_t(object) + 16u > sceneBytes)
                    return false;
                const uint32_t vertices = word(scene + object);
                if (vertices == 0u || uint64_t(object) + 16u + 64ull * vertices > sceneBytes)
                    return false;
                float lo[2] = {1e30f, 1e30f}, hi[2] = {-1e30f, -1e30f};
                for (uint32_t k = 0; k < vertices; ++k)
                {
                    float v[3];
                    std::memcpy(v, scene + object + 16u + 64u * k + 0x30u, 12);
                    lo[0] = std::min(lo[0], v[0]);
                    hi[0] = std::max(hi[0], v[0]);
                    lo[1] = std::min(lo[1], v[2]);
                    hi[1] = std::max(hi[1], v[2]);
                }
                x = (lo[0] + hi[0]) * 0.5f;
                z = (lo[1] + hi[1]) * 0.5f;
                return true;
            }
            return false;
        }

        void followPosts(uint8_t *rdram, const ModArena &m)
        {
            float spots[16 * 3];
            std::memcpy(spots, rdram + kPieceSpots, sizeof(spots));
            if (!g_spotsMoved)
                std::memcpy(g_gameSpots, spots, sizeof(spots));
            const uint8_t *game = rdram + kGameScene;
            const uint8_t *mod = m.file.data() + m.scene;
            int moved = 0;
            for (int i = 0; i < 12; ++i)
            {
                float gx, gz, mx, mz;
                if (!pieceMiddle(game, kGameSceneBytes, 81 + i, gx, gz) || !pieceMiddle(mod, m.sceneBytes, 81 + i, mx, mz))
                    continue;
                const float dx = mx - gx, dz = mz - gz;
                if (std::fabs(dx) < 0.01f && std::fabs(dz) < 0.01f)
                    continue; // where the game has it (a re-export rounds a little)
                spots[3 * i] = g_gameSpots[3 * i] + dx;
                spots[3 * i + 2] = g_gameSpots[3 * i + 2] + dz;
                ++moved;
                std::cerr << "[arenas] " << m.what << ": ring piece " << (81 + i) << " moved by (" << dx << ", " << dz
                          << "): its fade spot (" << spots[3 * i] << ", " << spots[3 * i + 2] << ")" << std::endl;
            }
            if (!moved)
                return;
            std::memcpy(rdram + kPieceSpots, spots, sizeof(spots));
            g_spotsMoved = true;
            std::cerr << "[arenas] " << m.what << ": " << moved << " of the ring's 12 corner pieces moved: the fade follows them"
                      << std::endl;
        }

        // A ring of another shape's own corner pieces (parts 1000 on, vendetta_ring::cornerPiece): their spots on the floor
        // from the mod's file, for their fade; none for an arena without them
        void cornerSpots(const ModArena &m)
        {
            std::vector<vendetta_ring::CornerSpot> spots;
            const uint8_t *scene = m.file.data() + m.scene;
            for (const auto &[id, object] : sceneParts(scene, m.sceneBytes))
            {
                vendetta_ring::CornerSpot spot;
                if (vendetta_ring::cornerPiece(id) && pieceMiddle(scene, m.sceneBytes, id, spot.x, spot.z))
                {
                    spot.part = id;
                    spots.push_back(spot);
                }
            }
            vendetta_ring::setCornerSpots(spots);
        }

        // A mixed sound set, put in for the match: the record of the set the arena's own sounds come from, with its crowd
        // bank, Flex's welcome line and the commentary word changed; or set 0's record as a copy of it when that set is 11
        // or 12 and there is a crowd (their numbers turn the crowd's chants off; neither has a loop, so nothing tied to a
        // set's number is lost). Put back at the next match's sound start-up.
        uint32_t g_changedSet = ~0u;
        uint8_t g_savedSet[kSoundSetBytes] = {};
        const ModArena *g_mixed = nullptr; // the mod arena whose mix is in (for Flex's welcome line and the chants)
        bool g_mixedCrowdless = false;
        bool g_chantsTold = false;         // the chants' line written this match

        uint8_t *soundSet(uint8_t *rdram, uint32_t set) { return rdram + kSoundSets + kSoundSetBytes * set; }

        void restoreSoundSet(uint8_t *rdram)
        {
            if (g_changedSet != ~0u)
                std::memcpy(soundSet(rdram, g_changedSet), g_savedSet, kSoundSetBytes);
            g_changedSet = ~0u;
            g_mixed = nullptr;
            g_mixedCrowdless = false;
            g_chantsTold = false;
        }

        // The mix put in; returns the venue to hand the start-up (it looks the set up by it)
        uint32_t mixSoundSet(uint8_t *rdram, const ModArena &m)
        {
            using Flex = ModArena::Flex;
            static const char *const banks[] = {"CRBIG", "CRSMINT", "CRSMEXT", "CRNULL"};
            static const char *const crowds[] = {"a big crowd", "a small crowd indoors", "a small crowd outdoors", "no crowd"};
            const uint32_t arenaVenue = m.arenaSounds != ~0u ? m.arenaSounds : m.venue;
            const uint32_t base = word(rdram + kVenueSets + 4u * m.venue), set = word(rdram + kVenueSets + 4u * arenaVenue);
            if (base >= kSoundSetCount || set >= kSoundSetCount)
                return arenaVenue; // not the game's tables: left as they are
            // everything read before anything is written (the sets can be the same)
            char crowd[10] = {};
            if (m.crowd >= 0)
                std::memcpy(crowd, banks[m.crowd], std::strlen(banks[m.crowd]));
            else
                std::memcpy(crowd, soundSet(rdram, base) + 0x18u, sizeof(crowd));
            uint32_t welcome = word(soundSet(rdram, base) + 4u), commentary = word(soundSet(rdram, base) + 0x14u);
            if (m.flex == Flex::Arena)
            {
                const uint32_t flexSet = word(rdram + kVenueSets + 4u * m.flexArena);
                if (flexSet < kSoundSetCount)
                    welcome = word(soundSet(rdram, flexSet) + 4u);
                commentary = 0u;
            }
            else if (m.flex == Flex::Unused)
            {
                // a sound set's + 4 is one bit a welcome line (1 << its selector in FLEX group Q1); selectors 1, 3 and 8
                // have recordings no set names
                static const uint32_t selectors[] = {1u, 3u, 8u};
                welcome = 1u << selectors[m.flexUnused - 1u];
                commentary = 0u;
            }
            else if (m.flex == Flex::NoWelcomeLine)
                commentary = 0u;
            else if (m.flex == Flex::Silent)
                commentary = kCommentaryOff;
            const bool crowdless = std::memcmp(crowd, "CRNULL", 6) == 0;
            const bool asSetZero = (set == 11u || set == 12u) && !crowdless && word(rdram + kVenueSets + 4u * kSpareVenue) == 0u;
            const uint32_t slot = asSetZero ? 0u : set;
            uint8_t *record = soundSet(rdram, slot);
            std::memcpy(g_savedSet, record, kSoundSetBytes);
            g_changedSet = slot;
            if (asSetZero)
                std::memcpy(record, soundSet(rdram, set), kSoundSetBytes);
            std::memcpy(record + 0x18u, crowd, sizeof(crowd));
            std::memcpy(record + 4u, &welcome, 4);
            std::memcpy(record + 0x14u, &commentary, 4);
            g_mixed = &m;
            g_mixedCrowdless = crowdless;
            std::string flex;
            switch (m.flex)
            {
            case Flex::MadeFrom: flex = "as in " + venueName(m.venue); break;
            case Flex::Arena: flex = "the welcome line for " + venueName(m.flexArena); break;
            case Flex::Unused: flex = "unused welcome line " + std::to_string(m.flexUnused); break;
            case Flex::NoWelcomeLine: flex = "no welcome line"; break;
            case Flex::Silent: flex = "silent"; break;
            }
            std::cerr << "[arenas] " << m.what << ": its sounds mixed: "
                      << (m.crowd >= 0 ? std::string(crowds[m.crowd]) : "the crowd of " + venueName(m.venue)) << " ("
                      << std::string(crowd, strnlen(crowd, sizeof(crowd))) << "), the arena sounds of " << venueName(arenaVenue)
                      << " (set " << set << (asSetZero ? ", put in as set 0" : "") << "), Flex " << flex << std::endl;
            return asSetZero ? kSpareVenue : arenaVenue;
        }

        // FUN_001b0958(venue, ...): a mod arena's sounds are the sound set of the game arena its arena.json names, or that
        // set's pieces mixed
        PS2Runtime::RecompiledFunction g_originalSounds = nullptr;
        void sounds(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            restoreSoundSet(rdram);
            ModArena *m = inEffect();
            if (m && m->mixed && getRegU32(ctx, 4) == m->venue)
                SET_GPR_U32(ctx, 4, mixSoundSet(rdram, *m));
            else if (m && m->soundsVenue != ~0u && getRegU32(ctx, 4) == m->venue)
            {
                std::cerr << "[arenas] " << m->what << ": the sounds of venue " << m->soundsVenue << std::endl;
                SET_GPR_U32(ctx, 4, m->soundsVenue);
            }
            g_originalSounds(rdram, ctx, runtime);
        }

        // FUN_001c2b08(player, event): a mixed set whose Flex has no welcome line leaves that one line out (event 0x11, at
        // the fight's start); his other lines as usual. Silent needs nothing here: the commentary is off, and this routine
        // plays nothing then.
        PS2Runtime::RecompiledFunction g_originalFlexLine = nullptr;
        void flexLine(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            if (g_mixed && getRegU32(ctx, 5) == kWelcomeLine)
            {
                const bool leftOut = g_mixed->flex == ModArena::Flex::NoWelcomeLine;
                std::cerr << "[arenas] " << g_mixed->what << ": Flex's welcome line "
                          << (leftOut ? "left out (his commentary on)"
                                      : Ps2FastRead32(rdram, kCommentary) ? "asked for (his commentary on)"
                                                                          : "not played (his commentary off)")
                          << std::endl;
                if (leftOut)
                {
                    SET_GPR_U32(ctx, 2, 0u);
                    ctx->pc = getRegU32(ctx, 31);
                    return;
                }
            }
            g_originalFlexLine(rdram, ctx, runtime);
        }

        // FUN_001c3750: the crowd's chants follow the crowd: none without one (the game's rule for its two crowdless sets,
        // which it tests by their numbers, so a mixed set's number can't tell)
        PS2Runtime::RecompiledFunction g_originalChants = nullptr;
        void chants(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            if (g_mixed && g_mixedCrowdless)
            {
                if (!g_chantsTold) // the game asks for a chant every picture
                    std::cerr << "[arenas] " << g_mixed->what << ": the crowd's chants left out (no crowd)" << std::endl;
                g_chantsTold = true;
                SET_GPR_U32(ctx, 2, 1u); // as the game's own return for sets 11 / 12
                ctx->pc = getRegU32(ctx, 31);
                return;
            }
            g_originalChants(rdram, ctx, runtime);
        }

        // FUN_00140298(front end, match): Battle's match, the stage picked on Choose Stage made its venue (front end
        // + 0x880, the loader's list; match + 0xC = 0x2361D4). A stage replaced by a mod arena made from another venue:
        // that venue, so the game loads it (its routine, crowd code, fly-in slot and sounds) and the set-up puts the mod's
        // arena in. Only when the venue is the stage itself (not the Low Poly copy of 3 to 4 fighters: High Poly only).
        // Done once the routine has returned (the scheduler can leave it part way through).
        void putVenue(uint8_t *rdram, uint32_t frontEnd, uint32_t match)
        {
            const uint32_t stage = Ps2FastRead32(rdram, frontEnd + 0x54u), venue = Ps2FastRead32(rdram, frontEnd + 0x880u);
            if (venue != stage) // the Low Poly copy of 3 to 4 fighters: High Poly only
                return;
            for (ModArena &m : g_modArenas)
                if (m.stage == stage)
                    g_pending = &m; // one at most (a second replacement of a stage is refused at start)
            if (!g_pending || g_pending->venue == stage)
            {
                g_pending = nullptr;
                return;
            }
            std::memcpy(rdram + ((frontEnd + 0x880u) & PS2_RAM_MASK), &g_pending->venue, 4);
            std::memcpy(rdram + ((match + 0xCu) & PS2_RAM_MASK), &g_pending->venue, 4);
            std::cerr << "[arenas] " << g_pending->what << ": stage " << stage << " picked, venue " << g_pending->venue
                      << " loaded behind it" << std::endl;
        }

        PS2Runtime::RecompiledFunction g_originalMatchSetUp = nullptr;
        void matchSetUp(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            const uint32_t frontEnd = getRegU32(ctx, 4), match = getRegU32(ctx, 5);
            g_pending = nullptr;
            if (!vendetta_callthen::callThen(rdram, ctx, runtime, g_originalMatchSetUp,
                                             [frontEnd, match](uint8_t *rdram, R5900Context *) { putVenue(rdram, frontEnd, match); }))
                std::cerr << "[arenas] the match set-up was left early and can't be waited for: the stage's own arena" << std::endl;
        }

        // The mod arena a venue's fights show in Story and Survival: its stage's replacement, and for Def Jam's four story
        // versions (24-27, the boss fights) the arena that replaced Def Jam; null for the game's own
        ModArena *replacementFor(uint32_t venue)
        {
            const uint32_t stage = venue >= 24u && venue <= 27u ? 10u : venue;
            for (ModArena &m : g_modArenas)
                if (!m.isNew && m.stage == stage)
                    return &m;
            return nullptr;
        }

        // FUN_00165838(load list): Story's and Survival's loads (Battle's list holds the mod's venue already): a venue
        // whose replacement was made from another venue, or one of Def Jam's story versions while Def Jam is replaced, loads
        // the mod's venue behind it. Only the list is changed, a copy: the story's fight block and Survival's own records
        // keep the game's venue (a fight loaded again is changed again; nothing of it reaches a save).
        PS2Runtime::RecompiledFunction g_originalLoader = nullptr;
        void loader(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            const uint32_t list = getRegU32(ctx, 4), from = getRegU32(ctx, 31);
            const uint32_t venue = Ps2FastRead32(rdram, list);
            if (from != kFromBattle && venue < 28u)
                if (ModArena *m = replacementFor(venue); m && m->venue != venue)
                {
                    Ps2FastWrite32(rdram, list, m->venue);
                    g_pending = m;
                    std::cerr << "[arenas] " << m->what << ": " << (from == kFromSurvival ? "Survival" : "the story")
                              << " loads venue " << venue << ": venue " << m->venue << " loaded behind it" << std::endl;
                }
            g_originalLoader(rdram, ctx, runtime);
        }

        // FUN_00119d70 (every match, before anything reads the match block's venue): the story and Survival write their
        // own venue there (the story after its load), so it becomes the loaded mod arena's (its sounds, its fly-in)
        PS2Runtime::RecompiledFunction g_originalMatchInit = nullptr;
        void matchInit(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            const uint32_t venue = Ps2FastRead32(rdram, kMatchVenue);
            ModArena *m = inEffect();
            if (m && venue != m->venue && venue < 28u && replacementFor(venue) == m)
                Ps2FastWrite32(rdram, kMatchVenue, m->venue);
            g_originalMatchInit(rdram, ctx, runtime);
        }

        uint32_t venueNamed(std::string name);

        // "cage" or "cell": {"colour": [r, g, b]}, each 0 to 255 (128 the steel's picture as it is). False: none there, or it
        // can't be used (a mods.log line, <paramref name="where"/> naming the file).
        bool readCageColour(const vendetta_mods::Json &json, const char *which, const std::string &where, float out[3])
        {
            const vendetta_mods::Json *part = json.find(which);
            if (!part)
                return false;
            const vendetta_mods::Json *colour = part->isObject() ? part->find("colour") : nullptr;
            bool ok = colour && colour->isArray() && colour->items.size() == 3u;
            for (int i = 0; ok && i < 3; ++i)
            {
                const vendetta_mods::Json &v = colour->items[i];
                ok = v.type == vendetta_mods::Json::Type::Number && v.number >= 0.0 && v.number <= 255.0;
                out[i] = ok ? static_cast<float>(v.number) : 128.0f;
            }
            if (!ok)
                vendetta_mods::problem() << "[arenas] " << where << " \"" << which << "\" needs \"colour\": [r, g, b], "
                                         << "each 0 to 255: the " << which << " is drawn without it" << std::endl;
            return ok;
        }

        // The game's own arenas' cage and cell colours: game\standard\game-arenas.json, {"<arena>": {"cage": {"colour":
        // [r, g, b]}, "cell": ...}, ...}, an arena left out as it is. Read at each set-up, so a changed file shows at the
        // next match.
        void gameCageColours(uint32_t venue, bool has[2], float colour[2][3])
        {
            if (const char *v = std::getenv("VENDETTA_STANDARD"); v && *v == '0')
                return;
            const std::filesystem::path file = PS2Runtime::getIoPaths().elfDirectory / "standard" / "game-arenas.json";
            std::vector<uint8_t> bytes;
            std::error_code ec;
            if (!std::filesystem::is_regular_file(file, ec) || !vendetta_mods::readWhole(file, bytes))
                return;
            vendetta_mods::Json json;
            std::string error;
            if (!vendetta_mods::parseJson(std::string(bytes.begin(), bytes.end()), json, error) || !json.isObject())
            {
                std::cerr << "[arenas] " << file.string() << " can't be read (" << error << ")" << std::endl;
                return;
            }
            for (const auto &[name, arena] : json.members)
                if (venueNamed(name) == venue && arena.isObject())
                {
                    has[0] = readCageColour(arena, "cage", "game-arenas.json, " + name + ":", colour[0]);
                    has[1] = readCageColour(arena, "cell", "game-arenas.json, " + name + ":", colour[1]);
                }
        }

        void setUp(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            const uint32_t venue = getRegU32(ctx, 4);
            restoreFlyIn(rdram);
            restoreLights(rdram);
            restoreSpots(rdram);
            for (ModArena &m : g_modArenas)
                if (&m != g_current)
                    std::vector<uint8_t>().swap(m.file);
            g_current = nullptr;
            g_gameArena = nullptr;
            if (g_pending && g_pending->venue == venue)
                g_current = g_pending; // Battle: a new stage, or a stage replaced by an arena made from this venue
            else
                // a replacement of this arena (one at most: a second is refused at start); a new arena's stage (12 on) is
                // never a venue here, 12 to 27 being the Low Poly and story copies
                for (ModArena &m : g_modArenas)
                    if (!m.isNew && m.stage == venue)
                        g_current = &m;

            g_pending = nullptr;
            if (g_current && g_current->venue != venue)
            {
                static std::unordered_set<const ModArena *> told;
                if (told.insert(g_current).second)
                    vendetta_mods::problem() << "[arenas] " << g_current->what << ": made from another arena (venue "
                                             << g_current->venue << "), but venue " << venue << " was loaded (a load our code "
                                             << "doesn't know): the game's own arena is used there" << std::endl;
                g_current = nullptr;
            }
            if (g_current && g_current->gameModel)
            {
                // the game's own arena: the game loaded it and draws it as ever; the mod's sounds, fly-in and lights still used
                g_gameArena = g_current;
                g_current = nullptr;
                redirectFlyIn(rdram, *g_gameArena);
                const bool lit = useLights(rdram, *g_gameArena, getRegU32(ctx, 5) & PS2_RAM_MASK);
                std::cerr << "[arenas] " << g_gameArena->what << ": the game's own arena, " << venueName(g_gameArena->venue)
                          << (g_redirectedPath != ~0u ? ", its own fly-in" : "") << (lit ? ", its own lights" : "") << std::endl;
            }
            if (g_current && !loadModArena(rdram, *g_current))
                g_current = nullptr;
            if (g_current)
            {
                SET_GPR_U32(ctx, 5, g_current->sceneAt);
                redirectFlyIn(rdram, *g_current);
                if (useLights(rdram, *g_current, g_current->sceneAt))
                    std::cerr << "[arenas] " << g_current->what << ": its own lights, from its arena.json" << std::endl;
                if (venue < 12u)
                    followPosts(rdram, *g_current);
                cornerSpots(*g_current);
                if (g_redirectedPath != ~0u)
                    std::cerr << "[arenas] " << g_current->what << ": its own fly-in (camera path " << g_redirectedPath << ")"
                              << std::endl;
            }
            else
            {
                std::memcpy(vendetta_store::host(kCrowd), rdram + kGameCrowd, kGameCrowdBytes);
                std::memcpy(vendetta_store::host(vendetta_store::kCrowdClips), rdram + kGameClips, kGameClipsBytes);
                vendetta_ring::setCornerSpots({});
            }
            const ModArena *ringFrom = g_current ? g_current : g_gameArena;
            vendetta_ring::setArena(ringFrom && ringFrom->hasRing ? &ringFrom->ring : nullptr);
            vendetta_walls::setArena(ringFrom && ringFrom->hasWalls ? &ringFrom->walls : nullptr);
            // the cage's and the cell's colour: the mod arena's own; with none, a game arena's (its model drawn by the game,
            // a mod's or not) from the recomp's file
            float colour[2][3];
            bool has[2] = {false, false};
            if (!g_current)
                gameCageColours(g_gameArena ? g_gameArena->venue : venue, has, colour);
            if (ringFrom && ringFrom->hasCageColour)
                std::copy_n(ringFrom->cageColour, 3, colour[0]), has[0] = true;
            if (ringFrom && ringFrom->hasCellColour)
                std::copy_n(ringFrom->cellColour, 3, colour[1]), has[1] = true;
            vendetta_cage::setArenaColours(has[0] ? colour[0] : nullptr, has[1] ? colour[1] : nullptr);
            g_originalSetUp(rdram, ctx, runtime);
        }

        // The game's arenas by the names a mod uses (Choose Stage's), and their venues
        uint32_t venueNamed(std::string name)
        {
            std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return char(std::tolower(c)); });
            if (name.rfind("the ", 0) == 0)
                name = name.substr(4);
            static const std::pair<const char *, uint32_t> names[] = {
                {"bounty club", 0}, {"junkyard", 1}, {"warehouse", 2}, {"grimeyville", 3}, {"dragon house", 4},
                {"da bridge", 5}, {"club luda", 6}, {"face club", 7}, {"face club after hours", 8}, {"after hours", 8}, {"sanctuary", 9},
                {"def jam", 10}, {"def jam vendetta", 11}};
            for (const auto &[n, v] : names)
                if (name == n)
                    return v;
            return ~0u;
        }

        // arena.json's "sounds" as the game's pieces: {"crowd": "big" | "small indoors" | "small outdoors" | "none",
        // "arena sounds": a game arena (its effects bank: its background recordings, its loop, its floor outside), "flex": a
        // game arena (his welcome line for it, then his commentary) | "unused line 1" .. "unused line 3" (a welcome line
        // recorded for no arena: selectors 1, 3, 8) | "no welcome line" | "silent" (nothing from him all match)}. A piece left out or unusable: the made-from arena's, with a mods.log line.
        void readSoundPieces(ModArena &m, const vendetta_mods::Json &sounds, const std::string &base)
        {
            m.mixed = true;
            auto lower = [](std::string text) {
                std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return char(std::tolower(c)); });
                return text;
            };
            static const char *const crowds[] = {"big", "small indoors", "small outdoors", "none"};
            if (const vendetta_mods::Json *crowd = sounds.find("crowd"))
            {
                for (int k = 0; k < 4 && crowd->isString(); ++k)
                    if (lower(crowd->text) == crowds[k])
                        m.crowd = k;
                if (m.crowd < 0)
                    vendetta_mods::problem() << "[arenas] " << m.what << ": arena.json's \"crowd\" is not big, small indoors, "
                                             << "small outdoors or none: the crowd of " << base << std::endl;
            }
            else
                vendetta_mods::problem() << "[arenas] " << m.what << ": arena.json's \"sounds\" has no \"crowd\": the crowd of "
                                         << base << std::endl;
            if (const vendetta_mods::Json *arena = sounds.find("arena sounds"))
            {
                const uint32_t venue = arena->isString() ? venueNamed(arena->text) : ~0u;
                if (venue == ~0u)
                    vendetta_mods::problem() << "[arenas] " << m.what << ": arena.json's \"arena sounds\" is not one of the "
                                             << "game's arenas: those of " << base << std::endl;
                else
                    m.arenaSounds = venue;
            }
            else
                vendetta_mods::problem() << "[arenas] " << m.what << ": arena.json's \"sounds\" has no \"arena sounds\": those of "
                                         << base << std::endl;
            if (const vendetta_mods::Json *flex = sounds.find("flex"))
            {
                const std::string text = flex->isString() ? lower(flex->text) : std::string();
                const uint32_t venue = flex->isString() ? venueNamed(flex->text) : ~0u;
                if (text == "no welcome line")
                    m.flex = ModArena::Flex::NoWelcomeLine;
                else if (text == "silent")
                    m.flex = ModArena::Flex::Silent;
                else if (text == "unused line 1" || text == "unused line 2" || text == "unused line 3")
                {
                    m.flex = ModArena::Flex::Unused;
                    m.flexUnused = static_cast<uint32_t>(text.back() - '0');
                }
                else if (venue != ~0u)
                {
                    m.flex = ModArena::Flex::Arena;
                    m.flexArena = venue;
                }
                else
                    vendetta_mods::problem() << "[arenas] " << m.what << ": arena.json's \"flex\" is not one of the game's "
                                             << "arenas, \"unused line 1\" to \"3\", \"no welcome line\" or \"silent\": Flex as in " << base << std::endl;
            }
            else
                vendetta_mods::problem() << "[arenas] " << m.what << ": arena.json's \"sounds\" has no \"flex\": Flex as in "
                                         << base << std::endl;
        }

        // arena.json's "lights": {"sets": [set, ...]}, a set four slots [light 1, light 2, light 3, ambient], a slot null or
        // {"type": "directional" | "point" | "camera" | "ambient", "time", "loop", "start", "keys": [{"t", "at": [x, y, z]
        // (directional: where it shines from; point: where it is), "colour": [r, g, b], "full", "zero" (point)}, ...]}: set 0
        // the fight, 1 the fly-in, intros, victories and close-ups, 2 on the crowd. Written in the game's own form: "LIT ",
        // u32 the bytes after it, u32 slots, each slot's self-relative offset (-1 none), then the lights {u32 type, f32
        // time, loop, start, u32 keys, the keys}. False and why when a part can't be used.
        bool makeLights(const vendetta_mods::Json &lights, std::vector<uint8_t> &out, std::string &why)
        {
            using Json = vendetta_mods::Json;
            auto put = [&out](const auto &value) {
                const auto *p = reinterpret_cast<const uint8_t *>(&value);
                out.insert(out.end(), p, p + sizeof(value));
            };
            auto number = [](const Json *j, float &v) {
                if (!j || j->type != Json::Type::Number || !std::isfinite(static_cast<float>(j->number)))
                    return false;
                v = static_cast<float>(j->number);
                return true;
            };
            auto three = [&](const Json *j, float v[3]) {
                return j && j->isArray() && j->items.size() == 3u && number(&j->items[0], v[0]) && number(&j->items[1], v[1]) &&
                       number(&j->items[2], v[2]);
            };
            const Json *sets = lights.find("sets");
            if (!sets || !sets->isArray() || sets->items.empty() || sets->items.size() > 64u)
            {
                why = "it needs \"sets\", 1 to 64 of them";
                return false;
            }
            const uint32_t slots = 4u * static_cast<uint32_t>(sets->items.size());
            out.clear();
            put(uint32_t(0x2054494C)); // "LIT "
            put(uint32_t(0));
            put(slots);
            out.resize(0xCu + 4u * slots, 0xFFu);
            for (uint32_t s = 0; s < slots / 4u; ++s)
            {
                const Json &set = sets->items[s];
                if (!set.isArray() || set.items.size() > 4u)
                {
                    why = "set " + std::to_string(s) + " is not a list of up to 4 lights";
                    return false;
                }
                for (uint32_t k = 0; k < set.items.size(); ++k)
                {
                    const Json &light = set.items[k];
                    if (light.type == Json::Type::Null)
                        continue;
                    const std::string where = "set " + std::to_string(s) + "'s " + (k == 3u ? "ambient" : "light " + std::to_string(k + 1u));
                    const Json *type = light.find("type"), *keys = light.find("keys");
                    const std::string name = type && type->isString() ? type->text : std::string();
                    const uint32_t kind = name == "directional" ? 0u : name == "point" ? 1u : name == "camera" ? 2u : name == "ambient" ? 100u : ~0u;
                    if (kind == ~0u || (kind == 100u) != (k == 3u))
                    {
                        why = where + " has no type that fits it (\"directional\", \"point\" or \"camera\"; \"ambient\" in the fourth place)";
                        return false;
                    }
                    if (!keys || !keys->isArray() || keys->items.empty())
                    {
                        why = where + " has no \"keys\"";
                        return false;
                    }
                    const uint32_t at = 0xCu + 4u * (4u * s + k), offset = static_cast<uint32_t>(out.size()) - at;
                    std::memcpy(out.data() + at, &offset, 4);
                    float clock[3] = {};
                    number(light.find("time"), clock[0]);
                    number(light.find("loop"), clock[1]);
                    number(light.find("start"), clock[2]);
                    put(kind);
                    put(clock);
                    put(static_cast<uint32_t>(keys->items.size()));
                    for (const Json &key : keys->items)
                    {
                        float t = 0, place[3] = {}, colour[3] = {}, range[2] = {};
                        number(key.find("t"), t);
                        if (!three(key.find("colour"), colour) || (kind < 2u && !three(key.find("at"), place)) ||
                            (kind == 1u && (!number(key.find("full"), range[0]) || !number(key.find("zero"), range[1]))))
                        {
                            why = where + " has a key without all its numbers (\"colour\"; \"at\" for a directional or point light; \"full\" and \"zero\" for a point light)";
                            return false;
                        }
                        put(t);
                        if (kind < 2u)
                            put(place);
                        put(colour);
                        if (kind == 1u)
                            put(range);
                    }
                    if (out.size() > vendetta_store::kArenaLightsRoom)
                    {
                        why = "they are too big";
                        return false;
                    }
                }
            }
            const uint32_t after = static_cast<uint32_t>(out.size()) - 8u;
            std::memcpy(out.data() + 4, &after, 4);
            return true;
        }

        // arena.json: the sounds (a game arena named, or its pieces mixed) and the fly-in (camera keys). Missing (the file
        // or a key) or unusable: those of the arena its model was made from (the venue loaded behind it), with a mods.log
        // line.
        void readArenaJson(ModArena &m)
        {
            const std::string base = "the arena it was made from (" + venueName(m.venue) + ")";
            std::vector<uint8_t> bytes;
            std::error_code ec;
            if (!std::filesystem::is_regular_file(m.folder / "arena.json", ec) || !vendetta_mods::readWhole(m.folder / "arena.json", bytes))
            {
                vendetta_mods::problem() << "[arenas] " << m.what << ": no arena.json: the sounds and the fly-in of " << base << std::endl;
                return;
            }
            vendetta_mods::Json json;
            std::string error;
            if (!vendetta_mods::parseJson(std::string(bytes.begin(), bytes.end()), json, error) || !json.isObject())
            {
                vendetta_mods::problem() << "[arenas] " << m.what << ": arena.json can't be read (" << error
                                         << "): the sounds and the fly-in of " << base << std::endl;
                return;
            }
            if (const vendetta_mods::Json *ring = json.find("ring"))
                m.hasRing = vendetta_ring::parse(*ring, m.what, m.ring);
            if (const vendetta_mods::Json *lights = json.find("lights"))
            {
                std::string why;
                if (!makeLights(*lights, m.lights, why))
                {
                    m.lights.clear();
                    vendetta_mods::problem() << "[arenas] " << m.what << ": arena.json's \"lights\" can't be used (" << why
                                             << "): the model's own lights are used" << std::endl;
                }
            }
            m.hasCageColour = readCageColour(json, "cage", m.what + ": arena.json's", m.cageColour);
            m.hasCellColour = readCageColour(json, "cell", m.what + ": arena.json's", m.cellColour);
            if (const vendetta_mods::Json *walls = json.find("walls"))
                m.hasWalls = vendetta_walls::parse(*walls, m.what, m.walls);
            if (const vendetta_mods::Json *sounds = json.find("sounds"); sounds && sounds->isObject())
                readSoundPieces(m, *sounds, base);
            else if (sounds)
            {
                const uint32_t venue = sounds->isString() ? venueNamed(sounds->text) : ~0u;
                if (venue == ~0u)
                    vendetta_mods::problem() << "[arenas] " << m.what << ": arena.json's \"sounds\" is not one of the game's "
                                             << "arenas: the sounds of " << base << std::endl;
                else
                    m.soundsVenue = venue;
            }
            else
                // a standard arena means to: a line on stderr, not a problem for the player
                if (m.standard)
                    std::cerr << "[arenas] " << m.what << ": the sounds of " << base << std::endl;
                else
                    vendetta_mods::problem() << "[arenas] " << m.what << ": arena.json has no \"sounds\": the sounds of " << base
                                             << std::endl;
            const vendetta_mods::Json *flyIn = json.find("fly-in");
            if (!flyIn)
            {
                // a standard arena means to: a line on stderr, not a problem for the player
                if (m.standard)
                    std::cerr << "[arenas] " << m.what << ": the fly-in of " << base << std::endl;
                else
                    vendetta_mods::problem() << "[arenas] " << m.what << ": arena.json has no \"fly-in\": the fly-in of " << base
                                             << std::endl;
                return;
            }
            const vendetta_mods::Json *frames = flyIn->find("frames"), *keys = flyIn->find("keys");
            auto number = [](const vendetta_mods::Json *j) { return j && j->type == vendetta_mods::Json::Type::Number; };
            auto vec3 = [&](const vendetta_mods::Json *j, float out[3]) {
                if (!j || !j->isArray() || j->items.size() != 3u)
                    return false;
                for (int i = 0; i < 3; ++i)
                {
                    if (!number(&j->items[i]))
                        return false;
                    out[i] = static_cast<float>(j->items[i].number);
                }
                return true;
            };
            std::vector<uint8_t> path;
            bool ok = number(frames) && frames->number >= 1.0 && keys && keys->isArray() && !keys->items.empty() &&
                      keys->items.size() <= 1024u;
            int32_t last = -1;
            if (ok)
            {
                const int32_t lastFrame = static_cast<int32_t>(frames->number);
                const uint32_t count = static_cast<uint32_t>(keys->items.size());
                path.resize(8u + 0x24u * count);
                std::memcpy(path.data(), &lastFrame, 4);
                std::memcpy(path.data() + 4, &count, 4);
                for (uint32_t k = 0; k < count && ok; ++k)
                {
                    const vendetta_mods::Json &key = keys->items[k];
                    float eye[3], target[3];
                    const vendetta_mods::Json *frame = key.find("frame"), *roll = key.find("roll"), *fov = key.find("fov");
                    ok = number(frame) && vec3(key.find("eye"), eye) && vec3(key.find("target"), target) && number(roll) &&
                         number(fov) && static_cast<int32_t>(frame->number) > last && frame->number <= frames->number;
                    if (!ok)
                        break;
                    last = static_cast<int32_t>(frame->number);
                    const float values[8] = {eye[0], eye[1], eye[2], target[0], target[1], target[2],
                                             static_cast<float>(roll->number), static_cast<float>(fov->number)};
                    uint8_t *at = path.data() + 8u + 0x24u * k;
                    std::memcpy(at, &last, 4);
                    std::memcpy(at + 4, values, 32);
                }
            }
            if (!ok || path.size() > vendetta_store::kArenaFlyInRoom)
            {
                vendetta_mods::problem() << "[arenas] " << m.what << ": arena.json's \"fly-in\" can't be used (\"frames\", then "
                                         << "\"keys\" in frame order, each with \"frame\", \"eye\", \"target\", \"roll\", "
                                         << "\"fov\"): the fly-in of " << base << std::endl;
                return;
            }
            m.flyIn = std::move(path);
        }

        // A file pictures.json names, inside textures\ (empty if it leaves the folder or isn't there)
        std::filesystem::path pictureFile(const std::filesystem::path &textures, const std::string &name)
        {
            std::error_code ec;
            const std::filesystem::path base = std::filesystem::weakly_canonical(textures, ec);
            const std::filesystem::path full = std::filesystem::weakly_canonical(textures / name, ec);
            const std::filesystem::path inside = full.lexically_relative(base);
            if (ec || inside.empty() || *inside.begin() == ".." || !std::filesystem::is_regular_file(full, ec))
                return {};
            return full;
        }

        std::vector<std::filesystem::path> standardFolders();
        std::string plainName(std::string name);

        // arena.json's "from the game": {"model", "picture", "thumbnail", "name"}, each a game arena by its Choose Stage name,
        // or one of the standard arenas the recomp brings (by its name, as Choose Stage shows it); a game arena's stage
        // (0-11) each, ~0u when not named or a standard arena's (its folder then in <paramref name="standard"/>); a name
        // that is neither: a mods.log line, the mod's own used
        std::array<uint32_t, 4> fromTheGame(const std::filesystem::path &folder, const std::string &what,
                                            std::array<std::filesystem::path, 4> *standard = nullptr)
        {
            std::array<uint32_t, 4> picks = {~0u, ~0u, ~0u, ~0u};
            std::vector<uint8_t> bytes;
            std::error_code ec;
            vendetta_mods::Json json;
            std::string error;
            if (!std::filesystem::is_regular_file(folder / "arena.json", ec) || !vendetta_mods::readWhole(folder / "arena.json", bytes) ||
                !vendetta_mods::parseJson(std::string(bytes.begin(), bytes.end()), json, error))
                return picks;
            const vendetta_mods::Json *from = json.find("from the game");
            if (!from || !from->isObject())
                return picks;
            const char *parts[4] = {"model", "picture", "thumbnail", "name"};
            for (int i = 0; i < 4; ++i)
                if (const vendetta_mods::Json *v = from->find(parts[i]))
                {
                    picks[i] = v->isString() ? venueNamed(v->text) : ~0u;
                    if (picks[i] == ~0u && v->isString() && standard)
                        for (const std::filesystem::path &f : standardFolders())
                            if (plainName(f.filename().string()) == plainName(v->text))
                                (*standard)[i] = f;
                    if (picks[i] == ~0u && (!standard || (*standard)[i].empty()))
                        vendetta_mods::problem() << "[arenas] " << what << ": arena.json's \"from the game\" " << parts[i]
                                                 << " is not one of the game's arenas: the mod's own is used" << std::endl;
                }
            return picks;
        }

        // The standard arenas: the ones the recomp brings for every player (its standard\arenas\<name>\, finished), copied by
        // the setup into the game's folder on every install and update: game\standard\arenas\<name>\, each in a mod arena's
        // form. Each is a place on Choose Stage after the game's 12 and before the mods' new arenas, in
        // every project, mods or none; a mod's "replace" naming one takes its place. VENDETTA_STANDARD=0: none (tests).
        std::vector<std::filesystem::path> standardFolders()
        {
            std::vector<std::filesystem::path> out;
            if (const char *v = std::getenv("VENDETTA_STANDARD"); v && *v == '0')
                return out;
            std::error_code ec;
            const std::filesystem::path root = PS2Runtime::getIoPaths().elfDirectory / "standard" / "arenas";
            if (std::filesystem::is_directory(root, ec))
                for (const auto &f : std::filesystem::directory_iterator(root, ec))
                    if (f.is_directory(ec) && std::filesystem::is_regular_file(f.path() / "model.arena", ec))
                        out.push_back(f.path());
            std::sort(out.begin(), out.end());
            return out;
        }

        // An arena's name as names are compared: in capitals, a leading "THE " left off
        std::string plainName(std::string name)
        {
            std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return char(std::toupper(c)); });
            while (!name.empty() && name.front() == ' ')
                name.erase(name.begin());
            while (!name.empty() && name.back() == ' ')
                name.pop_back();
            return name.rfind("THE ", 0) == 0 ? name.substr(4) : name;
        }

        struct ArenaEntry
        {
            std::string owner;            // the mod's name, or "the recomp" for a standard arena
            std::string name;             // the arena it replaces; empty = a new place
            std::string label;            // its folder as named, for messages
            std::filesystem::path folder; // empty: the mod names no folder
            bool standard = false;
            uint32_t newPlace = 0;        // a mod's new place: its number among the new places asked for, from 1
        };

        void takeStagePictures(ModArena &m);

        // The project's "stage order" (project.json): [ "THE FACE CLUB", "THE FACE CLUB SIX SIDES", { "new place": 1 }, ... ],
        // Choose Stage's places left to right: a game arena by its Choose Stage name, a standard arena by its name, a new
        // place by its number in "new places" (else among the mods' "new" arenas). The places it leaves out follow in
        // their own order. A name twice or not a place stops the project.
        void readStageOrder(uint32_t newPlacesAsked)
        {
            const vendetta_mods::Project *const project = vendetta_mods::currentProject();
            const vendetta_mods::Json *const list = project ? project->manifest.find("stage order") : nullptr;
            if (!list)
                return;
            const auto bad = [&](const std::string &why, const std::string &forPlayer)
            {
                vendetta_mods::problem() << "[arenas] " << project->name << ": " << why << std::endl;
                vendetta_mods::blocking(project->name + ": " + forPlayer);
            };
            if (!list->isArray())
            {
                bad("\"stage order\" should be a list of places", "its stage order can't be read.");
                return;
            }
            std::vector<uint32_t> stages;
            for (const vendetta_mods::Json &item : list->items)
            {
                std::string label = "?";
                uint32_t stage = ~0u;
                bool made = true;
                if (item.isString())
                {
                    label = item.text;
                    for (const ModArena &m : g_modArenas)
                        if (!m.standardName.empty() && m.standardName == plainName(item.text))
                            stage = m.stage;
                    if (stage == ~0u)
                        stage = venueNamed(item.text);
                }
                else if (const vendetta_mods::Json *n = item.isObject() ? item.find("new place") : nullptr;
                         n && n->type == vendetta_mods::Json::Type::Number)
                {
                    label = "new place " + std::to_string(static_cast<long long>(n->number));
                    if (n->number >= 1.0 && n->number == std::floor(n->number) && n->number <= newPlacesAsked)
                    {
                        made = false;
                        for (const ModArena &m : g_modArenas)
                            if (m.newPlace == static_cast<uint32_t>(n->number) && m.isNew)
                            {
                                stage = m.stage;
                                made = true;
                            }
                    }
                }
                if (!made)
                {
                    vendetta_mods::problem() << "[arenas] " << project->name << ": \"stage order\": " << label
                                             << " wasn't made: left out" << std::endl;
                    continue;
                }
                if (stage == ~0u)
                {
                    bad("\"stage order\": \"" + label + "\" isn't a Choose Stage place",
                        "its stage order names " + label + ", which isn't on Choose Stage.");
                    continue;
                }
                if (std::find(stages.begin(), stages.end(), stage) != stages.end())
                {
                    bad("\"stage order\": " + label + " is in it twice", "its stage order has " + label + " twice.");
                    continue;
                }
                stages.push_back(stage);
            }
            g_stageOrder = std::move(stages);
            g_ownStageOrder = true;
            std::cerr << "[arenas] " << project->name << "'s own stage order: " << list->items.size() << " place(s) named first"
                      << std::endl;
        }

        // The arenas: the standard ones, then the mods' ("replace": {"arenas": {"<arena>": "<folder>"}}, "new": {"arenas":
        // [...]}), read at start (their files at each load)
        void findModArenas()
        {
            uint32_t nextStage = 12; // the new arenas' stages, in load order after the game's 12
            std::map<uint32_t, std::string> replacedBy; // a stage -> the mod replacing its arena (the first one)
            std::map<std::string, size_t> standard;     // a standard arena's plain name -> its place in g_modArenas
            std::vector<ArenaEntry> list;
            for (const std::filesystem::path &folder : standardFolders())
                list.push_back({"the recomp", "", folder.filename().string(), folder, true});
            // A project with its own list of stages says which arena is where (project.json):
            //   "stages": { "<game arena>": { "mod": "<a mod's id>", "arena": "<its folder in that mod>" }, ... }
            //   "new places": [ { "mod": ..., "arena": ... }, ... ]      after the game's and the recomp's own, in this order
            // With either key the mods' own "replace" / "new" arenas say nothing: they are only where a mod was made to go.
            const vendetta_mods::Project *const project = vendetta_mods::currentProject();
            const vendetta_mods::Json *const stages = project ? project->manifest.find("stages") : nullptr;
            const vendetta_mods::Json *const places = project ? project->manifest.find("new places") : nullptr;
            const bool listed = stages || places;
            uint32_t newPlacesAsked = 0; // a mod's new place's number ("new places", else the mods' "new" arenas in load order)
            if (listed)
            {
                const auto entry = [&](const std::string &stage, const vendetta_mods::Json &value, const std::string &where)
                {
                    const vendetta_mods::Json *const id = value.isObject() ? value.find("mod") : nullptr;
                    const vendetta_mods::Json *const arena = value.isObject() ? value.find("arena") : nullptr;
                    const std::string idText = id && id->isString() ? id->text : std::string();
                    const vendetta_mods::Mod *const mod = vendetta_mods::modWithId(idText);
                    if (!mod)
                    {
                        vendetta_mods::problem() << "[arenas] " << project->name << ": " << where << ": the mod \"" << idText
                                                 << "\" isn't on in this project" << std::endl;
                        vendetta_mods::blocking(project->name + ": " + where + " uses " + vendetta_mods::nameOfId(idText) +
                                                ", which is off or isn't in the project.");
                        return;
                    }
                    std::error_code ec;
                    const std::string text = arena && arena->isString() ? arena->text : std::string();
                    const std::filesystem::path folder = text.empty() || text.find("..") != std::string::npos ? std::filesystem::path() : mod->folder / text;
                    if (folder.empty() || !std::filesystem::is_directory(folder, ec))
                    {
                        vendetta_mods::problem() << "[arenas] " << project->name << ": " << where << ": " << mod->name
                                                 << " has no arena folder \"" << text << "\"" << std::endl;
                        vendetta_mods::blocking(project->name + ": " + where + " uses an arena " + mod->name + " doesn't have.");
                        return;
                    }
                    list.push_back({mod->name, stage, text, folder, false});
                };
                if (stages && stages->isObject())
                    for (const auto &[name, value] : stages->members)
                        entry(name, value, name + (!name.empty() && (name.back() == 's' || name.back() == 'S') ? "' place" : "'s place"));
                if (places && places->isArray())
                    for (size_t i = 0; i < places->items.size(); ++i)
                    {
                        const size_t before = list.size();
                        entry(std::string(), places->items[i], "new place " + std::to_string(i + 1u));
                        if (list.size() > before)
                            list.back().newPlace = static_cast<uint32_t>(i + 1u);
                    }
                newPlacesAsked = places && places->isArray() ? static_cast<uint32_t>(places->items.size()) : 0u;
            }
            for (const vendetta_mods::Mod &mod : vendetta_mods::loadedMods())
            {
                if (listed)
                    break;
                const vendetta_mods::Json *replace = mod.manifest.find("replace");
                const vendetta_mods::Json *arenas = replace ? replace->find("arenas") : nullptr;
                // "new": {"arenas": ["<folder>", ...]}: each a place of its own after the game's 12
                std::vector<std::pair<std::string, vendetta_mods::Json>> entries;
                if (arenas && arenas->isObject())
                    entries = arenas->members;
                const vendetta_mods::Json *added = mod.manifest.find("new");
                const vendetta_mods::Json *newArenas = added ? added->find("arenas") : nullptr;
                if (newArenas && newArenas->isArray())
                    for (const vendetta_mods::Json &folder : newArenas->items)
                        entries.push_back({"", folder});
                for (const auto &[name, value] : entries)
                {
                    list.push_back({mod.name, name, value.isString() ? value.text : std::string(),
                                    value.isString() ? vendetta_mods::fileNamed(mod.folder, value.text) : std::filesystem::path(),
                                    false});
                    if (name.empty())
                        list.back().newPlace = ++newPlacesAsked;
                }
            }
            for (const ArenaEntry &e : list)
            {
                {
                    const std::string &name = e.name;
                    // a mod replacing a standard arena takes its place (a new place, the standard one's stage)
                    int takeOver = -1;
                    if (!name.empty())
                        if (const auto s = standard.find(plainName(name)); s != standard.end())
                            takeOver = static_cast<int>(s->second);
                    const bool isNew = name.empty() || takeOver >= 0;
                    const std::string what = e.owner + ": " + (e.label.empty() ? name : e.label);
                    const uint32_t venue = takeOver >= 0 ? g_modArenas[size_t(takeOver)].stage : name.empty() ? nextStage : venueNamed(name);
                    if (venue == ~0u)
                    {
                        vendetta_mods::problem() << "[arenas] " << what << ": \"" << name << "\" is not one of the game's arenas"
                                                 << std::endl;
                        vendetta_mods::blocking(e.owner + " replaces the arena \"" + name + "\", which isn't in the game.");
                        continue;
                    }
                    if (const auto was = replacedBy.find(venue); !name.empty() && was != replacedBy.end())
                    {
                        const std::string replaced = takeOver >= 0 ? name : venueName(venue);
                        vendetta_mods::problem() << "[arenas] " << what << " is skipped: " << was->second << " already replaces "
                                                 << replaced << " (earlier in the load order)" << std::endl;
                        vendetta_mods::blocking(was->second + " and " + e.owner + " both replace " + replaced + ".");
                        continue;
                    }
                    const std::filesystem::path &folder = e.folder;
                    std::error_code ec;
                    std::array<std::filesystem::path, 4> standardFrom;
                    const std::array<uint32_t, 4> game = folder.empty() || e.standard ? std::array<uint32_t, 4>{~0u, ~0u, ~0u, ~0u}
                                                                                      : fromTheGame(folder, what, &standardFrom);
                    // a standard arena's model named: its files, unchanged (the mod's own model.arena left aside)
                    const std::filesystem::path modelFolder = !standardFrom[0].empty() ? standardFrom[0] : folder;
                    const bool hasFile = !folder.empty() && std::filesystem::is_regular_file(modelFolder / "model.arena", ec);
                    if (!standardFrom[0].empty() && std::filesystem::is_regular_file(folder / "model.arena", ec))
                        vendetta_mods::problem() << "[arenas] " << what << ": arena.json names the recomp's "
                                                 << standardFrom[0].filename().string() << "'s model: its own model.arena is left aside"
                                                 << std::endl;
                    if (folder.empty() || (!hasFile && game[0] == ~0u))
                    {
                        vendetta_mods::problem() << "[arenas] " << what << ": no model.arena in its folder: "
                                                 << (isNew ? std::string("left out") : name + " stays the game's") << std::endl;
                        continue;
                    }
                    ModArena m;
                    m.what = what;
                    m.folder = folder;
                    m.modelFolder = modelFolder;
                    m.standard = e.standard;
                    m.standardName = e.standard ? plainName(e.label) : takeOver >= 0 ? g_modArenas[size_t(takeOver)].standardName : std::string();
                    m.newPlace = e.newPlace;
                    m.stage = venue;
                    m.isNew = isNew;
                    m.gamePicture = game[1];
                    m.gameThumbnail = game[2];
                    m.gameName = game[3];
                    if (game[0] != ~0u)
                    {
                        // a game arena's model: that arena loaded and drawn by the game, nothing of a file
                        m.gameModel = true;
                        m.venue = game[0];
                        if (hasFile)
                            vendetta_mods::problem() << "[arenas] " << what << ": arena.json names " << venueName(game[0])
                                                     << "'s model from the game: its model.arena is left aside" << std::endl;
                    }
                    // the venue its file was made from (the header's + 0x0C): the game loads that one behind it
                    else
                    {
                        std::ifstream in(modelFolder / "model.arena", std::ios::binary);
                        char head[0x40] = {};
                        in.read(head, sizeof(head));
                        uint32_t made = ~0u;
                        if (in.gcount() == 0x40 && std::memcmp(head, "DJARENA1", 8) == 0)
                            std::memcpy(&made, head + 0x0C, 4);
                        if (made >= 12u)
                        {
                            vendetta_mods::problem() << "[arenas] " << what << ": model.arena is not an arena in the game's format "
                                                     << "made from one of the 12 Choose Stage arenas: "
                                                     << (isNew ? std::string("left out") : name + " stays the game's") << std::endl;
                            continue;
                        }
                        m.venue = made;
                    }
                    // textures\: pictures.json {"pictures": [{"file", "dbp"}, ...]}, else PNGs named "@<address>" (none for a
                    // game arena's model: the game's own textures)
                    const std::filesystem::path textures = m.gameModel ? std::filesystem::path() : modelFolder / "textures";
                    std::vector<uint8_t> list;
                    if (!textures.empty() && std::filesystem::is_regular_file(textures / "pictures.json", ec) &&
                        vendetta_mods::readWhole(textures / "pictures.json", list))
                    {
                        vendetta_mods::Json json;
                        std::string error;
                        const vendetta_mods::Json *pictures = nullptr;
                        if (vendetta_mods::parseJson(std::string(list.begin(), list.end()), json, error) &&
                            (pictures = json.find("pictures")) != nullptr && pictures->isArray())
                        {
                            for (const vendetta_mods::Json &picture : pictures->items)
                            {
                                const vendetta_mods::Json *file = picture.find("file"), *dbp = picture.find("dbp");
                                if (!file || !file->isString() || !dbp || dbp->type != vendetta_mods::Json::Type::Number)
                                    continue;
                                const std::filesystem::path png = pictureFile(textures, file->text);
                                if (png.empty())
                                    vendetta_mods::problem() << "[arenas] " << what << ": textures\\pictures.json names "
                                                             << file->text << ", which isn't in textures\\: the model file's "
                                                             << "own texture is used" << std::endl;
                                else
                                    m.pictures[static_cast<uint32_t>(dbp->number)] = png;
                            }
                        }
                        else
                            vendetta_mods::problem() << "[arenas] " << what << ": textures\\pictures.json can't be read ("
                                                     << (error.empty() ? std::string("no \"pictures\" list") : error)
                                                     << "): the model file's own textures are used" << std::endl;
                    }
                    // a PNG named "@<address>": the texture's GS address in hexadecimal, as the mod kit's plugin writes it
                    // ("@2251.png" = 0x2251); pictures.json wins where both name one
                    if (!textures.empty() && std::filesystem::is_directory(textures, ec))
                        for (const auto &f : std::filesystem::directory_iterator(textures, ec))
                        {
                            const std::string n = f.path().stem().string();
                            if (f.path().extension() != ".png" || n.size() < 2 || n[0] != '@')
                                continue;
                            char *end = nullptr;
                            const unsigned long dbp = std::strtoul(n.c_str() + 1, &end, 16);
                            if (end && *end == '\0' && dbp < 0x4000ul)
                                m.pictures.emplace(static_cast<uint32_t>(dbp), f.path());
                            else
                                vendetta_mods::problem() << "[arenas] " << what << ": textures\\" << f.path().filename().string()
                                                         << ": no texture address after the @ (hexadecimal, as @2251.png): "
                                                         << "left out" << std::endl;
                        }
                    readArenaJson(m);
                    if (e.standard)
                        takeStagePictures(m);
                    // Choose Stage's pictures (the GS textures' shapes: 256 x 128, 64 x 64; the name a 256 x 32 row); a game
                    // arena's named in arena.json wins over the file
                    // a standard arena's picture named: that arena's file
                    const std::filesystem::path pictureFolder = !standardFrom[1].empty() ? standardFrom[1] : folder,
                                                thumbnailFolder = !standardFrom[2].empty() ? standardFrom[2] : folder,
                                                nameFolder = !standardFrom[3].empty() ? standardFrom[3] : folder;
                    if (m.gamePicture == ~0u && std::filesystem::is_regular_file(pictureFolder / "picture.png", ec))
                        m.picture = vendetta_pictures::add(pictureFolder / "picture.png", 256u, 128u, 4u);
                    if (m.gameThumbnail == ~0u && std::filesystem::is_regular_file(thumbnailFolder / "thumbnail.png", ec))
                        m.thumbnail = vendetta_pictures::add(thumbnailFolder / "thumbnail.png", 64u, 64u, 4u);
                    if (m.gameName == ~0u && std::filesystem::is_regular_file(nameFolder / "name.png", ec))
                        m.name = nameFolder / "name.png";
                    if (isNew)
                    {
                        const uint32_t named[3] = {m.gamePicture, m.gameThumbnail, m.gameName};
                        int k = 0;
                        for (const char *file : {"picture.png", "thumbnail.png", "name.png"})
                            if (named[k++] == ~0u && !std::filesystem::is_regular_file(folder / file, ec))
                                vendetta_mods::problem() << "[arenas] " << what << ": no " << file << ": Choose Stage shows "
                                                         << (std::string(file) == "thumbnail.png" ? "the \"?\" tile"
                                                             : std::string(file) == "name.png" ? "no name" : "no picture")
                                                         << std::endl;
                        if (takeOver < 0)
                            ++nextStage;
                    }
                    std::cerr << "[arenas] " << what << ": " << (takeOver >= 0 ? "replaces " + name + ", stage " + std::to_string(m.stage)
                                                 : isNew ? "a new place, stage " + std::to_string(m.stage)
                                                         : "replaces " + name)
                              << (m.gameModel ? " (the game's own arena, venue " : " (made from venue ") << m.venue << "; "
                              << m.pictures.size()
                              << " textures of its own; " << (m.flyIn.empty() ? "the arena's fly-in" : "its own fly-in")
                              << (m.mixed ? std::string(", its sounds mixed from the game's pieces")
                                          : ", the sounds of venue " + std::to_string(m.soundsVenue == ~0u ? m.venue : m.soundsVenue))
                              << ")" << std::endl;
                    if (!name.empty())
                        replacedBy[venue] = e.owner;
                    if (e.standard)
                        standard[plainName(e.label)] = g_modArenas.size();
                    if (takeOver >= 0)
                        g_modArenas[size_t(takeOver)] = std::move(m);
                    else
                        g_modArenas.push_back(std::move(m));
                }
            }
            readStageOrder(newPlacesAsked);
        }

        // ------------------------------------------------------------------ a standard arena's Choose Stage pictures
        //
        // VENDETTA_STAGE_PICTURES=<the arena's folder>|<eye x,y,z,target x,y,z,roll,fov>|<the big picture's cut u0,v0,u1,v1>|
        // <the thumbnail's cut u0,v0,u1,v1> (a tool for making an arena's pictures: a test match on the arena with
        // VENDETTA_PRESENT=opengl, so the window's pictures come back to the host). The arena's fly-in is held at that
        // camera; once the window has shown the camera there kPictureFrames pictures in a row, the picture is cut (the
        // shares of its width and height) into picture.png (1024 x 512, four times Choose Stage's 256 x 128) and
        // thumbnail.png (256 x 256), written into the folder, and the game ends.
        std::filesystem::path g_picturesFolder;
        float g_pictureCamera[8] = {};
        float g_pictureCuts[2][4] = {};
        std::atomic<int> g_pictureSteady{0};
        std::atomic<bool> g_picturesTaken{false};
        constexpr int kPictureFrames = 40;
        constexpr uint32_t kCameraEye = 0x258090u; // the camera's place in the world (the posts' fade measures from it)

        uint32_t crc32Of(const uint8_t *data, size_t size, uint32_t crc)
        {
            static uint32_t table[256];
            static bool made = false;
            if (!made)
            {
                for (uint32_t n = 0; n < 256u; ++n)
                {
                    uint32_t c = n;
                    for (int k = 0; k < 8; ++k)
                        c = (c & 1u) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
                    table[n] = c;
                }
                made = true;
            }
            for (size_t i = 0; i < size; ++i)
                crc = table[(crc ^ data[i]) & 0xFFu] ^ (crc >> 8);
            return crc;
        }

        // A PNG (8-bit RGBA, its picture stored in zlib's plain blocks: no compression needed for a picture written once)
        bool writePng(const std::filesystem::path &file, uint32_t width, uint32_t height, const std::vector<uint8_t> &rgba)
        {
            std::vector<uint8_t> raw;
            raw.reserve(size_t(width * 4u + 1u) * height);
            for (uint32_t y = 0; y < height; ++y)
            {
                raw.push_back(0);
                raw.insert(raw.end(), rgba.begin() + ptrdiff_t(size_t(y) * width * 4u), rgba.begin() + ptrdiff_t(size_t(y + 1u) * width * 4u));
            }
            std::vector<uint8_t> z = {0x78, 0x01};
            uint32_t a = 1, b = 0;
            for (const uint8_t c : raw)
            {
                a = (a + c) % 65521u;
                b = (b + a) % 65521u;
            }
            for (size_t at = 0; at < raw.size();)
            {
                const size_t n = std::min<size_t>(65535u, raw.size() - at);
                z.push_back(at + n == raw.size() ? 1u : 0u);
                z.push_back(uint8_t(n & 0xFFu));
                z.push_back(uint8_t(n >> 8));
                z.push_back(uint8_t(~n & 0xFFu));
                z.push_back(uint8_t((~n >> 8) & 0xFFu));
                z.insert(z.end(), raw.begin() + ptrdiff_t(at), raw.begin() + ptrdiff_t(at + n));
                at += n;
            }
            const uint32_t adler = (b << 16) | a;
            for (int k = 3; k >= 0; --k)
                z.push_back(uint8_t(adler >> (8 * k)));
            std::vector<uint8_t> out = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
            auto chunk = [&](const char *kind, const std::vector<uint8_t> &data) {
                const uint32_t n = static_cast<uint32_t>(data.size());
                for (int k = 3; k >= 0; --k)
                    out.push_back(uint8_t(n >> (8 * k)));
                const size_t start = out.size();
                out.insert(out.end(), kind, kind + 4);
                out.insert(out.end(), data.begin(), data.end());
                const uint32_t crc = crc32Of(out.data() + start, out.size() - start, 0xFFFFFFFFu) ^ 0xFFFFFFFFu;
                for (int k = 3; k >= 0; --k)
                    out.push_back(uint8_t(crc >> (8 * k)));
            };
            std::vector<uint8_t> header;
            for (const uint32_t v : {width, height})
                for (int k = 3; k >= 0; --k)
                    header.push_back(uint8_t(v >> (8 * k)));
            header.insert(header.end(), {8, 6, 0, 0, 0});
            chunk("IHDR", header);
            chunk("IDAT", z);
            chunk("IEND", {});
            std::ofstream f(file, std::ios::binary | std::ios::trunc);
            f.write(reinterpret_cast<const char *>(out.data()), std::streamsize(out.size()));
            return bool(f);
        }

        // A part of a picture (shares of its width and height) made `width` x `height`, each pixel the average of what it covers
        std::vector<uint8_t> cutPicture(const uint8_t *rgba, uint32_t w, uint32_t h, const float cut[4], uint32_t width, uint32_t height)
        {
            std::vector<uint8_t> out(size_t(width) * height * 4u);
            const float x0 = cut[0] * float(w), y0 = cut[1] * float(h), sx = (cut[2] - cut[0]) * float(w) / float(width),
                        sy = (cut[3] - cut[1]) * float(h) / float(height);
            for (uint32_t j = 0; j < height; ++j)
                for (uint32_t i = 0; i < width; ++i)
                {
                    const int ax = std::clamp(int(x0 + sx * float(i)), 0, int(w) - 1);
                    const int bx = std::clamp(int(std::ceil(x0 + sx * float(i + 1u))), ax + 1, int(w));
                    const int ay = std::clamp(int(y0 + sy * float(j)), 0, int(h) - 1);
                    const int by = std::clamp(int(std::ceil(y0 + sy * float(j + 1u))), ay + 1, int(h));
                    uint32_t sum[3] = {};
                    for (int y = ay; y < by; ++y)
                        for (int x = ax; x < bx; ++x)
                            for (int c = 0; c < 3; ++c)
                                sum[c] += rgba[(size_t(y) * w + size_t(x)) * 4u + size_t(c)];
                    const uint32_t n = uint32_t((bx - ax) * (by - ay));
                    uint8_t *o = &out[(size_t(j) * width + i) * 4u];
                    for (int c = 0; c < 3; ++c)
                        o[c] = uint8_t((sum[c] + n / 2u) / n);
                    o[3] = 255;
                }
            return out;
        }

        void stagePictureTap(const uint8_t *rgba, uint32_t width, uint32_t height)
        {
            if (g_picturesTaken.load() || !g_runtime || width < 64u || height < 64u)
                return;
            float eye[3];
            std::memcpy(eye, g_runtime->memory().getRDRAM() + kCameraEye, sizeof(eye));
            const float dx = eye[0] - g_pictureCamera[0], dy = eye[1] - g_pictureCamera[1], dz = eye[2] - g_pictureCamera[2];
            if (dx * dx + dy * dy + dz * dz > 1.0f)
            {
                g_pictureSteady = 0;
                return;
            }
            if (++g_pictureSteady < kPictureFrames || g_picturesTaken.exchange(true))
                return;
            if (const char *full = std::getenv("VENDETTA_STAGE_PICTURES_FULL"); full && *full) // the whole picture too (a test)
            {
                const float all[4] = {0.0f, 0.0f, 1.0f, 1.0f};
                writePng(full, width, height, cutPicture(rgba, width, height, all, width, height));
            }
            const bool big = writePng(g_picturesFolder / "picture.png", 1024u, 512u,
                                      cutPicture(rgba, width, height, g_pictureCuts[0], 1024u, 512u));
            std::vector<uint8_t> tile = cutPicture(rgba, width, height, g_pictureCuts[1], 256u, 256u);
            // Choose Stage's tiles are slanted: every one of the game's thumbnails is see-through in a corner cut at the
            // top left (6 of 64 across, running out 21 down) and the same at the bottom right
            for (uint32_t y = 0; y < 256u; ++y)
                for (uint32_t x = 0; x < 256u; ++x)
                {
                    auto cut = [](float down) { return down < 84.0f ? 24.0f * (1.0f - down / 84.0f) : 0.0f; };
                    const float fx = float(x) + 0.5f, fy = float(y) + 0.5f;
                    const float in = std::min(fx - cut(fy), (256.0f - fx) - cut(256.0f - fy));
                    tile[(size_t(y) * 256u + x) * 4u + 3u] = uint8_t(std::clamp(in, 0.0f, 1.0f) * 255.0f);
                }
            const bool thumb = writePng(g_picturesFolder / "thumbnail.png", 256u, 256u, tile);
            std::cerr << "[arenas] stage pictures " << (big && thumb ? "saved" : "not saved") << " into "
                      << g_picturesFolder.string() << " from a " << width << "x" << height << " picture" << std::endl;
            std::fflush(stderr);
            std::_Exit(big && thumb ? 0 : 2);
        }

        // VENDETTA_STAGE_PICTURES read: false when it isn't set (or can't be used, said on stderr)
        bool startStagePictures()
        {
            const char *value = std::getenv("VENDETTA_STAGE_PICTURES");
            if (!value || !*value)
                return false;
            std::vector<std::string> parts;
            std::string part;
            for (const char *c = value;; ++c)
                if (*c == '|' || *c == '\0')
                {
                    parts.push_back(part);
                    part.clear();
                    if (*c == '\0')
                        break;
                }
                else
                    part += *c;
            auto numbers = [](const std::string &text, float *out, int count) {
                const char *s = text.c_str();
                for (int i = 0; i < count; ++i)
                {
                    char *end = nullptr;
                    out[i] = std::strtof(s, &end);
                    if (end == s)
                        return false;
                    s = *end == ',' ? end + 1 : end;
                }
                return true;
            };
            if (parts.size() != 4u || !numbers(parts[1], g_pictureCamera, 8) || !numbers(parts[2], g_pictureCuts[0], 4) ||
                !numbers(parts[3], g_pictureCuts[1], 4))
            {
                std::cerr << "[arenas] VENDETTA_STAGE_PICTURES can't be used (<folder>|<8 camera numbers>|<4 cut>|<4 cut>)" << std::endl;
                return false;
            }
            g_picturesFolder = parts[0];
            PS2Runtime::setFrameTap(stagePictureTap);
            std::thread([] {
                std::this_thread::sleep_for(std::chrono::minutes(4));
                std::cerr << "[arenas] stage pictures: the camera was never seen there, nothing saved" << std::endl;
                std::fflush(stderr);
                std::_Exit(3);
            }).detach();
            std::cerr << "[arenas] stage pictures for " << g_picturesFolder.string() << ": the fly-in held at the camera"
                      << std::endl;
            return true;
        }

        // The standard arena whose pictures are being taken: its fly-in a still shot at the camera
        void takeStagePictures(ModArena &m)
        {
            std::error_code ec;
            if (g_picturesFolder.empty() || !std::filesystem::equivalent(m.folder, g_picturesFolder, ec))
                return;
            const int32_t last = 900, count = 2;
            std::vector<uint8_t> path(8u + 0x24u * 2u);
            std::memcpy(path.data(), &last, 4);
            std::memcpy(path.data() + 4, &count, 4);
            for (int k = 0; k < 2; ++k)
            {
                const int32_t frame = k ? last : 0;
                std::memcpy(path.data() + 8u + 0x24u * k, &frame, 4);
                std::memcpy(path.data() + 12u + 0x24u * k, g_pictureCamera, 32);
            }
            m.flyIn = std::move(path);
        }
    }

    // The stages a match can be set to: the game's 12, then the mods' new arenas (the test match's "arena")
    uint32_t stageCount()
    {
        uint32_t n = 12;
        for (const ModArena &m : g_modArenas)
            if (m.isNew)
                ++n;
        return n;
    }

    void install(PS2Runtime &runtime)
    {
        g_runtime = &runtime;
        // The sound set-up's "NU" test (Flex's commentary off for a crowdless set) reads a set's +0x14 since
        // config/patches.toml: each game set gets its crowd name's first word there, so every game set keeps its
        // commentary as before (the program's data is in place before it runs; nothing else reads +0x14)
        for (uint32_t set = 0; set < kSoundSetCount; ++set)
        {
            uint8_t *record = vendetta_store::host(kSoundSets + kSoundSetBytes * set);
            std::memcpy(record + 0x14u, record + 0x18u, 4);
        }
        if (std::memcmp(vendetta_store::host(kSoundSets + kSoundSetBytes * 11u) + 0x18u, "CRNULL", 6) != 0)
            std::cerr << "[arenas] sound set 11's crowd isn't CRNULL: not the original program?" << std::endl;
        // the 3-D crowd is always read from the store (the game's own copied there at each venue's set-up)
        const uint32_t crowdAt = kCrowd - vendetta_store::kFixedArea, clipsAt = vendetta_store::kCrowdClips - vendetta_store::kFixedArea;
        const uint32_t sceneAt = vendetta_store::kArenaScene - vendetta_store::kFixedArea;
        g_originalSetUp = runtime.lookupFunction(kSetUp);
        if (!g_originalSetUp || !vendetta_store::fixed(crowdAt, vendetta_store::kCrowdRoom, "the arena's crowd") ||
            !vendetta_store::fixed(clipsAt, vendetta_store::kCrowdRoom, "the arena's crowd clips") ||
            !vendetta_store::fixed(sceneAt, vendetta_store::kArenaSceneRoom, "a mod arena's stand-in") ||
            !vendetta_store::fixed(vendetta_store::kArenaFlyIn - vendetta_store::kFixedArea, vendetta_store::kArenaFlyInRoom,
                                   "a mod arena's fly-in") ||
            !vendetta_store::fixed(vendetta_store::kArenaLights - vendetta_store::kFixedArea, vendetta_store::kArenaLightsRoom,
                                   "a mod arena's lights"))
        {
            std::cerr << "[arenas] the arena's set-up or the store's room not found: the 3-D crowd can't be read" << std::endl;
            return;
        }
        runtime.replaceFunction(kSetUp, setUp);
        for (const uint32_t at : {vendetta_store::kStageOrder, vendetta_store::kStagePictures, vendetta_store::kStageThumbs,
                                  vendetta_store::kStageFlags})
            vendetta_store::fixed(at - vendetta_store::kFixedArea, vendetta_store::kStageRoom, "Choose Stage's places");
        if ((g_originalChooseStage = runtime.lookupFunction(kChooseStage)) != nullptr)
        {
            runtime.replaceFunction(kChooseStage, chooseStage);
            runtime.replaceFunction(kLeft, helperLeft);
            runtime.replaceFunction(kRight, helperRight);
            runtime.replaceFunction(kAnyLeft, helperAnyLeft);
            runtime.replaceFunction(kAnyRight, helperAnyRight);
        }
        if ((g_originalSounds = runtime.lookupFunction(kSounds)) != nullptr)
            runtime.replaceFunction(kSounds, sounds);
        g_fullStandIn = std::getenv("VENDETTA_ARENA_FULLSTANDIN") && *std::getenv("VENDETTA_ARENA_FULLSTANDIN") != '0';
        startStagePictures();
        findModArenas();
        const char *value = std::getenv("VENDETTA_ARENADRAW");
        const bool off = !value || !*value || std::string(value) == "0";
        if (off && g_modArenas.empty() && !vendetta_cutaway::on())
            return;
        if (!g_modArenas.empty() && (g_originalPicture = runtime.lookupFunction(kPicture)) != nullptr)
            runtime.replaceFunction(kPicture, picture);
        if (!g_modArenas.empty() && (g_originalMatchSetUp = runtime.lookupFunction(kMatchSetUp)) != nullptr)
            runtime.replaceFunction(kMatchSetUp, matchSetUp);
        // Story and Survival show a replaced arena too (Battle's is matchSetUp's)
        if (std::any_of(g_modArenas.begin(), g_modArenas.end(), [](const ModArena &m) { return !m.isNew; }) &&
            (g_originalLoader = runtime.lookupFunction(kLoader)) != nullptr &&
            (g_originalMatchInit = runtime.lookupFunction(kMatchInit)) != nullptr)
        {
            runtime.replaceFunction(kLoader, loader);
            runtime.replaceFunction(kMatchInit, matchInit);
        }
        if (std::any_of(g_modArenas.begin(), g_modArenas.end(), [](const ModArena &m) { return m.mixed; }))
        {
            if ((g_originalFlexLine = runtime.lookupFunction(kFlexLine)) != nullptr)
                runtime.replaceFunction(kFlexLine, flexLine);
            if ((g_originalChants = runtime.lookupFunction(kChants)) != nullptr)
                runtime.replaceFunction(kChants, chants);
        }
        if (!g_modArenas.empty() && (g_originalPictureAndName = runtime.lookupFunction(kPictureAndName)) != nullptr)
            runtime.replaceFunction(kPictureAndName, pictureAndName);
        const std::string v = off ? "" : value;
        if (off)
            g_mode = Mode::Off; // our draw only for the mods' arenas
        else if (v == "vram")
        {
            g_mode = Mode::Vram;
            g_vramTextures = true;
        }
        else if (v == "flip")
            g_mode = Mode::Flip;
        else if (v == "check")
        {
            g_mode = Mode::Check;
            runtime.gs().setGifTap(gifTap, nullptr);
        }
        else if (v.rfind("ab", 0) == 0)
        {
            g_mode = Mode::Ab;
            g_vramTextures = v.rfind("abvram", 0) == 0;
            const size_t colon = v.find(':');
            if (colon != std::string::npos)
                g_abSeconds = std::max(0.25, std::atof(v.c_str() + colon + 1));
        }
        else
            g_mode = Mode::Host;
        if (const char *ids = std::getenv("VENDETTA_ARENA_GAMEIDS"))
            for (const char *p = ids; *p;)
            {
                char *end = nullptr;
                const long id = std::strtol(p, &end, 10);
                if (end == p)
                    break;
                g_gameIds.push_back(static_cast<int32_t>(id));
                p = *end ? end + 1 : end;
            }
        if (const char *n = std::getenv("VENDETTA_ARENA_STRESS"))
            g_stress = static_cast<uint32_t>(std::clamp(std::atoi(n), 1, 100));
        if (const char *n = std::getenv("VENDETTA_ARENA_SPLIT"))
            g_split = static_cast<uint32_t>(std::clamp(std::atoi(n), 1, 100));
        if (const char *t = std::getenv("VENDETTA_ARENA_TESTTEX"); t && std::strncmp(t, "checker", 7) == 0)
        {
            g_checker = t[7] == ':' ? static_cast<uint32_t>(std::clamp(std::atoi(t + 8), 1, 64)) : 1u;
            g_texScale = 8;
        }
        if (const char *k = std::getenv("VENDETTA_ARENA_TEXSCALE"))
            g_texScale = static_cast<uint32_t>(std::clamp(std::atoi(k), 1, 16));
        g_log = std::getenv("VENDETTA_ARENALOG") && *std::getenv("VENDETTA_ARENALOG") != '0';
        g_originalDraw = runtime.lookupFunction(kDraw);
        g_originalDrawScrolled = runtime.lookupFunction(kDrawScrolled);
        g_originalDrawShadow = runtime.lookupFunction(kDrawShadow);
        g_originalUpload = runtime.lookupFunction(kUpload);
        g_originalDrawPost = runtime.lookupFunction(kDrawPost);
        g_originalDrawPart = runtime.lookupFunction(kDrawPart);
        if (!g_originalDraw || !g_originalDrawScrolled || !g_originalDrawShadow || !g_originalUpload ||
            !g_originalDrawPost || !g_originalDrawPart)
        {
            std::cerr << "[arenas] the game's draw routines not found: off" << std::endl;
            g_mode = Mode::Off;
            return;
        }
        runtime.replaceFunction(kDraw, draw);
        runtime.replaceFunction(kDrawScrolled, drawScrolled);
        if ((g_originalArenaPass = runtime.lookupFunction(kArenaPass)) != nullptr)
            runtime.replaceFunction(kArenaPass, arenaPass);
        runtime.replaceFunction(kDrawShadow, drawShadow);
        runtime.replaceFunction(kDrawPost, drawPostHook);
        // installed before the wrestlers' draw, which hooks the same routine and passes the arena's calls on to this one
        runtime.replaceFunction(kDrawPart, drawPartHook);
        runtime.replaceFunction(kUpload, upload);
        if (vendetta_cutaway::on() && (g_originalCrowdDraw = runtime.lookupFunction(kCrowdDraw)) != nullptr)
            runtime.replaceFunction(kCrowdDraw, crowdDraw);
        if (g_log && (g_originalIntros = runtime.lookupFunction(kIntros)) != nullptr)
            runtime.replaceFunction(kIntros, intros);
        if (g_mode == Mode::Off)
        {
            const size_t own = std::count_if(g_modArenas.begin(), g_modArenas.end(), [](const ModArena &m) { return !m.gameModel; });
            std::cerr << "[arenas] the mods' arenas drawn by our code (" << own << "), drawn by the game (a game arena's model: "
                      << g_modArenas.size() - own << ")" << std::endl;
            return;
        }
        std::cerr << "[arenas] on: the arena drawn by our code ("
                  << (g_mode == Mode::Vram ? "the game's uploaded textures" : g_mode == Mode::Ab ? "in turn with the game's"
                      : g_mode == Mode::Flip ? "F9 swaps it with the game's" : "textures as host images")
                  << ")" << std::endl;
    }
}

void vendetta_arenas::drawFading(uint8_t *rdram) { drawFadingPieces(rdram); }

void installVendettaArenas(PS2Runtime &runtime) { vendetta_arenas::install(runtime); }
