// Def Jam Vendetta (USA, SLUS-20639) - the defence by body area: each of a wrestler's five defence values (head, body,
// arms, legs, whole body) in its own place. On by default; settings.toml gameplay.defence_by_area = false
// (VENDETTA_DEFENCE_BY_AREA=0) leaves the game exactly as it is: no hook is put in.
// Copied into ps2xRuntime/src/runner/ by tools/sync_generated.py; edit this file in the repo's overrides/ folder.
//
// A fight record (WPAR) is unpacked by FUN_0011ccb8(dest = fighter + 0x810, the record) into the fighter: the attack
// by area into +0x834 + 4 x area, then the defence by area, which its loop (0x11CE60-0x11CE80) stores five times into
// the same word, `sw $v0, 0x38($s1)` with $s1 never moved: +0x848 keeps the last, the whole body, and +0x84C-+0x858 stay
// 0. The damage (FUN_00117868, 0x117940) reads the receiver's defence at +0x848 + 4 x the move's area (its +0x23), so
// head hits take the whole-body defence off and every other hit nothing. The record is read twice per fighter by
// FUN_0013e838 (the wrestler's, then a hero's build over it), and after each it calls FUN_0013e8c0(fighter) (the
// heroes' stats); here each load's dest and record are noted at FUN_0011ccb8's start and, at FUN_0013e8c0's, the five
// values are read from the record's bits and written each to its place, before the game's routine runs on.
//
// The record: "WPAR", its size, then the bits, most significant first (as the game's bit reader FUN_0011c2f8 and the
// mod wrestlers' packer read and write them): 23 bits of styles, the attack 5 x 4, the defence 5 x 4. A record whose
// fifth defence value is not what the game left at +0x848 is left alone (the loader read something else).
//
// VENDETTA_DEFENCELOG=1: each fighter's five values as written; =2 also every hit's damage call (attacker, receiver,
// the move's areas and hit, the attack and defence it reads, the receiver's health before it).
#include "ps2_runtime.h"
#include "ps2_runtime_macros.h"

#include <array>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>

namespace vendetta_defence
{
    constexpr uint32_t kLoad = 0x11CCB8u;   // FUN_0011ccb8(dest, record): a fight record unpacked
    constexpr uint32_t kAfter = 0x13E8C0u;  // FUN_0013e8c0(fighter): run straight after each load
    constexpr uint32_t kDamage = 0x117868u; // FUN_00117868(attacker, receiver, partner, move copy, ...): a hit's damage
    constexpr uint32_t kDest = 0x810u;      // the fighter's unpacked record
    constexpr uint32_t kAttack = 0x834u, kDefence = 0x848u, kHealth = 0x3A8u, kSlot = 0x30u;
    constexpr uint32_t kDefenceBit = 23u + 5u * 4u; // the styles, then the attack by area
    constexpr uint32_t kRecordSize = 0xE0u;
    constexpr uint32_t kTag = 0x52415057u;  // "WPAR"

    PS2Runtime::RecompiledFunction g_load = nullptr, g_after = nullptr, g_damage = nullptr;
    uint32_t g_dest = 0, g_record = 0; // the last load's
    int g_log = 0;

    uint32_t bitsAt(uint8_t *rdram, uint32_t bytes, uint32_t bit, uint32_t width)
    {
        uint32_t v = 0;
        for (uint32_t i = 0; i < width; ++i, ++bit)
            v = (v << 1) | ((rdram[(bytes + (bit >> 3)) & PS2_RAM_MASK] >> (7u - (bit & 7u))) & 1u);
        return v;
    }

    void load(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        g_dest = getRegU32(ctx, 4);
        g_record = getRegU32(ctx, 5);
        g_load(rdram, ctx, runtime);
    }

    void after(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        const uint32_t fighter = getRegU32(ctx, 4);
        if (g_record && g_dest == fighter + kDest)
        {
            // the bits after the tag and size, or straight from the pointer if a record has none
            const uint32_t bytes = Ps2FastRead32(rdram, g_record) == kTag ? g_record + 8u : g_record;
            std::array<int32_t, 5> values{};
            for (uint32_t area = 0; area < 5u; ++area)
                values[area] = static_cast<int32_t>(bitsAt(rdram, bytes, kDefenceBit + 4u * area, 4u));
            const int32_t kept = static_cast<int32_t>(Ps2FastRead32(rdram, fighter + kDefence));
            if (values[4] == kept)
            {
                for (uint32_t area = 0; area < 5u; ++area)
                    Ps2FastWrite32(rdram, fighter + kDefence + 4u * area, static_cast<uint32_t>(values[area]));
                if (g_log)
                    std::fprintf(stderr, "[defence] fighter %d: head %d, body %d, arms %d, legs %d, whole body %d (the game "
                                         "kept %d at the head)\n",
                                 static_cast<int32_t>(Ps2FastRead32(rdram, fighter + kSlot)), values[0], values[1], values[2],
                                 values[3], values[4], kept);
            }
            else
                std::fprintf(stderr, "[defence] fighter %d: the record's whole-body defence %d is not the game's %d: left as "
                                     "the game has it\n",
                             static_cast<int32_t>(Ps2FastRead32(rdram, fighter + kSlot)), values[4], kept);
            g_dest = g_record = 0;
        }
        g_after(rdram, ctx, runtime);
    }

    void damage(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        const uint32_t attacker = getRegU32(ctx, 4), receiver = getRegU32(ctx, 5), move = getRegU32(ctx, 7);
        const int32_t from = static_cast<int8_t>(rdram[(move + 0x22u) & PS2_RAM_MASK]);
        const int32_t to = static_cast<int8_t>(rdram[(move + 0x23u) & PS2_RAM_MASK]);
        const int32_t hit = static_cast<int16_t>(Ps2FastRead16(rdram, move + 0x1Cu));
        const auto at = [&](uint32_t base, uint32_t offset, int32_t area) {
            return area >= 0 && area < 5 ? static_cast<int32_t>(Ps2FastRead32(rdram, base + offset + 4u * static_cast<uint32_t>(area))) : -1;
        };
        std::fprintf(stderr, "[defence] hit: fighter %d on %d, area %d on %d, hit %d, attack %d, defence %d, health %.2f\n",
                     static_cast<int32_t>(Ps2FastRead32(rdram, attacker + kSlot)),
                     static_cast<int32_t>(Ps2FastRead32(rdram, receiver + kSlot)), from, to, hit,
                     at(attacker, kAttack, from), at(receiver, kDefence, to),
                     std::bit_cast<float>(Ps2FastRead32(rdram, receiver + kHealth)));
        g_damage(rdram, ctx, runtime);
    }

    bool enabled()
    {
        const char *value = std::getenv("VENDETTA_DEFENCE_BY_AREA");
        return !value || !*value || value[0] != '0'; // on unless switched off
    }
}

void installVendettaDefence(PS2Runtime &runtime)
{
    using namespace vendetta_defence;
    const char *log = std::getenv("VENDETTA_DEFENCELOG");
    g_log = log && *log ? std::atoi(log) : 0;
    if (g_log >= 2)
    {
        g_damage = runtime.lookupFunction(kDamage);
        if (g_damage)
            runtime.replaceFunction(kDamage, damage);
    }
    if (!enabled())
    {
        std::cerr << "[defence] off: the game's own defence (only the whole-body value, on head hits)" << std::endl;
        return;
    }
    g_load = runtime.lookupFunction(kLoad);
    g_after = runtime.lookupFunction(kAfter);
    if (!g_load || !g_after)
    {
        std::cerr << "[defence] the game's record loader was not found: the game's own defence" << std::endl;
        return;
    }
    runtime.replaceFunction(kLoad, load);
    runtime.replaceFunction(kAfter, after);
    std::cerr << "[defence] on: each body area's own defence" << std::endl;
}
