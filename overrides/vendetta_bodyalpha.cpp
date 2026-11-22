// Def Jam Vendetta (USA, SLUS-20639) - the wrestlers' bodies drawn with the alpha test, so a picture's see-through margin
// isn't drawn (the light line round Briggs' hair at a large picture).
// Copied into ps2xRuntime/src/runner/ by tools/sync_generated.py; edit this file in the repo's overrides/ folder.
//
// Each match picture FUN_001a28d8 sets TEST_2 0x50000 for the wrestlers' bodies (FUN_001b8998(0x48, 0, 0x50000),
// returning to 0x1A2920): the depth test and no alpha test. The bodies (PRIM 0x21C strips / 0x21B triangles, not blended)
// are then drawn solid, their pictures' alpha ignored, so where a model's polygons reach past a painted shape (the hair)
// the picture's margin round it is drawn as its colour. On the PS2 that was a sliver under a pixel; magnified and
// filtered at our sizes it is a visible line (light round Briggs' hair, against a dark post most of all).
// Here that one call is given the alpha test "at least kAlpha" (half opaque), AFAIL KEEP: a texel under it isn't drawn.
// VENDETTA_BODYALPHA=0: the game's own (no alpha test). VENDETTA_BODYALPHA=<1-128>: that alpha instead.
#include "ps2_runtime.h"
#include "ps2_runtime_macros.h"

#include <algorithm>
#include <cstdlib>
#include <iostream>

namespace vendetta_bodyalpha
{
    constexpr uint32_t kOneRegister = 0x1B8998u;   // FUN_001b8998(reg, high, low): one GS register, synchronous
    constexpr uint32_t kBodyTestReturn = 0x1A2920u; // its call in FUN_001a28d8 (TEST_2 for the bodies) returns here
    constexpr uint32_t kTest2 = 0x48u;              // TEST_2 (the bodies draw in context 2)
    constexpr long kAlpha = 64;                     // half opaque (128 is 1.0)
    PS2Runtime::RecompiledFunction g_next = nullptr;
    uint64_t g_test = 0;

    void oneRegister(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        if (getRegU32(ctx, 31) == kBodyTestReturn && getRegU32(ctx, 4) == kTest2)
            SET_GPR_U64(ctx, 6, g_test);
        g_next(rdram, ctx, runtime);
    }
}

void installVendettaBodyAlpha(PS2Runtime &runtime)
{
    using namespace vendetta_bodyalpha;
    long alpha = kAlpha;
    if (const char *v = std::getenv("VENDETTA_BODYALPHA"); v && *v)
        alpha = std::min(128L, std::strtol(v, nullptr, 10));
    if (alpha <= 0)
    {
        std::cerr << "[bodyalpha] VENDETTA_BODYALPHA=0: the wrestlers' bodies drawn as the game draws them" << std::endl;
        return;
    }
    // the game's 0x50000 (ZTE, depth >=) with ATE, ATST GEQUAL (5), AREF alpha, AFAIL KEEP
    g_test = 0x50000u | 1u | (5u << 1) | (static_cast<uint64_t>(alpha) << 4);
    g_next = runtime.lookupFunction(kOneRegister);
    if (!g_next)
    {
        std::cerr << "[bodyalpha] FUN_001b8998 not found: the bodies drawn as the game draws them" << std::endl;
        return;
    }
    runtime.replaceFunction(kOneRegister, oneRegister);
}
