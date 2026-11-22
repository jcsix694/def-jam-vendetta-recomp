// Def Jam Vendetta (USA, SLUS-20639) - the wrestlers drawn without a light line round their edges (Briggs' hair and
// shoulders against a dark post, at a large picture). Two passes of the game's are changed:
// Copied into ps2xRuntime/src/runner/ by tools/sync_generated.py; edit this file in the repo's overrides/ folder.
//
// 1. The bodies. Each match picture FUN_001a28d8 sets TEST_2 0x50000 for the wrestlers' bodies (FUN_001b8998(0x48, 0,
//    0x50000), returning to 0x1A2920): the depth test and no alpha test. The bodies (PRIM 0x21C strips / 0x21B
//    triangles, not blended) are then drawn solid, their pictures' alpha ignored, so where a model's polygons reach past
//    a painted shape (the hair) the picture's margin round it is drawn as its colour. On the PS2 that was a sliver under
//    a pixel; magnified and filtered at our sizes it is a visible line. That one call is given the alpha test "at least
//    kAlpha", AFAIL KEEP: a texel under it isn't drawn.
// 2. The see-through parts. FUN_001b2088 (each fighter's see-through parts: one GIF packet of blended triangles, PRIM
//    0x25B) draws after the arena and before the ring's posts and ropes (and the cage or the cell), with TEST_2 0x5001B:
//    the alpha test "at least 1" and the depth written. So a faint edge pixel is blended onto the floor drawn so far and
//    writes its depth: a post drawn after it, behind it, can't fill in there, and the floor's colour stays as a light
//    line round the wrestler. The pass runs with TEST_2 0x5180B instead: the same tests, but a pixel under kEdge (fully
//    opaque) is still drawn without writing its depth (AFAIL FB_ONLY), so what is drawn after it behind fills in. The
//    game's 0x5001B is put back right after the pass (FUN_001b2088 sends its packet before it returns), each register
//    write a GIF packet of ours in order in the game's stream.
// VENDETTA_BODYALPHA=0: the bodies as the game draws them; =<1-128>: that alpha instead.
// VENDETTA_SOFTEDGES=0: the see-through parts as the game draws them; =<1-128>: the alpha from which they write depth.
#include "ps2_runtime.h"
#include "ps2_runtime_macros.h"
#include "vendetta_gsdraw.h"

#include <algorithm>
#include <cstdlib>
#include <iostream>

namespace vendetta_bodyalpha
{
    constexpr uint32_t kOneRegister = 0x1B8998u;   // FUN_001b8998(reg, high, low): one GS register, synchronous
    constexpr uint32_t kBodyTestReturn = 0x1A2920u; // its call in FUN_001a28d8 (TEST_2 for the bodies) returns here
    constexpr uint32_t kSeeThrough = 0x1B2088u;     // FUN_001b2088(fighter): its see-through parts
    constexpr uint32_t kTest2 = 0x48u;              // TEST_2 (the wrestlers draw in context 2)
    constexpr uint64_t kGameSeeThroughTest = 0x5001Bu; // ATE, alpha >= 1, AFAIL KEEP; ZTE, depth >=
    constexpr long kAlpha = 64;                     // half (128 is 1.0)
    constexpr long kEdge = 128;                     // fully opaque
    PS2Runtime::RecompiledFunction g_nextRegister = nullptr;
    PS2Runtime::RecompiledFunction g_nextSeeThrough = nullptr;
    uint64_t g_bodyTest = 0;
    uint64_t g_seeThroughTest = 0;

    void oneRegister(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        if (getRegU32(ctx, 31) == kBodyTestReturn && getRegU32(ctx, 4) == kTest2)
            SET_GPR_U64(ctx, 6, g_bodyTest);
        g_nextRegister(rdram, ctx, runtime);
    }

    void sendTest2(PS2Runtime *runtime, uint64_t test)
    {
        vendetta_gsdraw::Packet packet;
        packet.ad(kTest2, test);
        packet.end();
        runtime->memory().submitChainGif(reinterpret_cast<const uint8_t *>(packet.q.data()),
                                         static_cast<uint32_t>(packet.q.size() * 8u));
    }

    void seeThrough(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        const uint32_t ra = getRegU32(ctx, 31), sp = getRegU32(ctx, 29);
        sendTest2(runtime, g_seeThroughTest);
        g_nextSeeThrough(rdram, ctx, runtime);
        // the game's own back once the pass has returned (one the scheduler left half way: the next pass sets TEST_2
        // again; until then only faint pixels differ)
        if (ctx->pc == ra && getRegU32(ctx, 29) == sp)
            sendTest2(runtime, kGameSeeThroughTest);
    }

    long fromEnv(const char *name, long fallback)
    {
        if (const char *v = std::getenv(name); v && *v)
            return std::min(128L, std::strtol(v, nullptr, 10));
        return fallback;
    }
}

void installVendettaBodyAlpha(PS2Runtime &runtime)
{
    using namespace vendetta_bodyalpha;
    const long alpha = fromEnv("VENDETTA_BODYALPHA", kAlpha);
    if (alpha <= 0)
        std::cerr << "[bodyalpha] VENDETTA_BODYALPHA=0: the wrestlers' bodies drawn as the game draws them" << std::endl;
    else if (!(g_nextRegister = runtime.lookupFunction(kOneRegister)))
        std::cerr << "[bodyalpha] FUN_001b8998 not found: the bodies drawn as the game draws them" << std::endl;
    else
    {
        // the game's 0x50000 (ZTE, depth >=) with ATE, ATST GEQUAL (5), AREF alpha, AFAIL KEEP
        g_bodyTest = 0x50000u | 1u | (5u << 1) | (static_cast<uint64_t>(alpha) << 4);
        runtime.replaceFunction(kOneRegister, oneRegister);
    }

    const long edge = fromEnv("VENDETTA_SOFTEDGES", kEdge);
    if (edge <= 0)
        std::cerr << "[bodyalpha] VENDETTA_SOFTEDGES=0: the see-through parts drawn as the game draws them" << std::endl;
    else if (!(g_nextSeeThrough = runtime.lookupFunction(kSeeThrough)))
        std::cerr << "[bodyalpha] FUN_001b2088 not found: the see-through parts drawn as the game draws them" << std::endl;
    else
    {
        // ATE, ATST GEQUAL (5), AREF edge, AFAIL FB_ONLY (1); ZTE, ZTST GEQUAL (2)
        g_seeThroughTest = 1u | (5u << 1) | (static_cast<uint64_t>(edge) << 4) | (1u << 12) | (1u << 16) | (2u << 17);
        runtime.replaceFunction(kSeeThrough, seeThrough);
    }
}
