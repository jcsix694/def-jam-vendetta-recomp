// Def Jam Vendetta (USA, SLUS-20639) - a wrestler's own movement: stance, walking, run, block, dodge, pin and the ring
// climbs (vendetta_movement.h).
// Copied into ps2xRuntime/src/runner/ by tools/sync_generated.py; edit this file in the repo's overrides/ folder.
//
// How the game picks them:
// - FUN_00102008(fighter, kind), the style picker, is the only fight code that reads the style fields (+0x810 stance,
//   +0x814 block and dodge, +0x818 run, +0x81C pin). Kind 0 the walk (0x2727 + 2 x stance; the caller adds 1 for the
//   walk back), 1 and 2 the stance (0x2710 + stance; A120 0x271A on the apron), 3 the block (0x275A + b), 4 a blocked
//   hit (0x2760 + 3 x b + the side: 1 the body when the hit's +0x5A4 has 0x140, else 2 the legs when 0x80, else 0 the
//   head), 5 / 6 / 7 the run's start, loop, stop (0x2744 / 0x2749 / 0x274E + r; the apron's own by +0x5B2 0x4), 8 the
//   dodge (0x2773 + b), 9 the pin (0x285A + 10 x p: the pinner's five, then the pinned's five, each part a step from
//   the last), anything else 0x2710. It is a leaf: here it is answered in full for a fighter whose wrestler has rows
//   of its own, the game's routine run for the rest.
// - FUN_00123170 (state 14, out through the ropes) and FUN_001233e8 (state 15, into the ring) pick the ring climbs from
//   the ring flags (+0x8BC: 0x8 / 0x20 / 0x40 athletic A / B / C, 0x10 heavy, 0x80 woman; the athletic ones only above
//   half health, +0x3A8 > +0x3AC x 0.5) and step on from the clip playing (+0xFC). Their calls of the clip starter
//   FUN_00132158(fighter, clip, flags) are known by their return addresses, and the clip is changed there:
//     0x123380  out: the routine's step +0x44 = 1 through the ropes (I101 / I104 / I107 / I121), = 2 the step on from
//               it (+ 1 stays on the apron, + 2 down to the floor)
//     0x123508  in from the apron (I114 / I115 / I117 / I118 / I116 / I119)
//     0x12358C  in from the floor, the climb up (I111 / I124)
//     0x123634  ... over the ropes (+ 2, a heavy wrestler's - 1: I110)
//     0x123650  ... the short one that stops on the apron (+ 1)
// A row the wrestler doesn't have plays as the game picks it; when the game would take it as a step from a set's clip
// (down to the floor after through the ropes, over the ropes after the climb), the game's own pick from the ring flags.
// A mod's set plays at any health (the game's athletic sets turn plain at half health; a row naming one of those keeps
// that rule).
//
// Nothing else in the game compares a fighter's clip with these families' numbers, so a mod's set is new clips (2003
// and up, added each match in the order of its parts: vendetta_moves.h).
//
// VENDETTA_MOVEMENT=0: none of it (the game's picks). VENDETTA_MOVEMENTLOG=1: each match's rows as clips; =2 also each
// clip answered.
#include "vendetta_movement.h"

#include "ps2_runtime.h"
#include "ps2_runtime_macros.h"
#include "vendetta_moves.h"
#include "vendetta_wrestlers.h"

#include <cstdlib>
#include <cstring>
#include <iostream>
#include <map>

namespace vendetta_movement
{
    namespace
    {
        constexpr uint32_t kPicker = 0x102008u;   // FUN_00102008(fighter, kind): the style picker
        constexpr uint32_t kPlayClip = 0x132158u; // FUN_00132158(fighter, clip, flags)
        constexpr uint32_t kFighters = 0x22FE08u, kFighterBytes = 0xCD8u;
        constexpr uint32_t kRecord = 0x34u, kStep = 0x44u, kClip = 0xFCu, kHealth = 0x3A8u, kMaxHealth = 0x3ACu;
        constexpr uint32_t kHitFlags = 0x5A4u, kPlace = 0x5ACu, kApronRun = 0x5B2u;

        // the ring routines' calls of the clip starter, by return address
        constexpr uint32_t kAtOut = 0x123380u, kAtFromApron = 0x123508u, kAtClimb = 0x12358Cu, kAtOver = 0x123634u,
                           kAtShort = 0x123650u;

        // the game's ring sets' clips
        constexpr uint32_t kOutNormal = 0x27E5u, kOutAthletic = 0x27E8u, kOutHeavy = 0x27EBu, kOutWoman = 0x27F9u;
        constexpr uint32_t kClimbNormal = 0x27EFu, kClimbWoman = 0x27FCu;
        constexpr uint32_t kInApron[] = {0x27F2u, 0x27F3u, 0x27F5u, 0x27F6u, 0x27F4u, 0x27F7u}; // normal, A, B, C, heavy, woman

        // a ring row: the game's set (its word's place in the row's words) or a set's first clip
        struct Ring
        {
            int word = -1;
            int clip = -1;
            bool any() const { return word >= 0 || clip >= 0; }
        };

        // a record's rows as clips (-1: the game's pick)
        struct Rows
        {
            int stance = -1, walk = -1, runStart = -1, runLoop = -1, runStop = -1, block = -1, hits = -1, dodge = -1, pin = -1;
            Ring through, down, climb, over, fromApron;
        };

        PS2Runtime::RecompiledFunction g_picker = nullptr, g_play = nullptr;
        std::map<uint32_t, Rows> g_rows; // this match's, by record
        int g_log = 0;

        const Rows *rowsOf(uint8_t *rdram, uint32_t fighter)
        {
            if (g_rows.empty() || fighter < kFighters || fighter >= kFighters + 4u * kFighterBytes)
                return nullptr;
            const auto found = g_rows.find(Ps2FastRead32(rdram, fighter + kRecord));
            return found == g_rows.end() ? nullptr : &found->second;
        }

        int indexOf(uint32_t fighter) { return static_cast<int>((fighter - kFighters) / kFighterBytes); }

        bool healthy(uint8_t *rdram, uint32_t fighter)
        {
            float health, most;
            const uint32_t h = Ps2FastRead32(rdram, fighter + kHealth), m = Ps2FastRead32(rdram, fighter + kMaxHealth);
            std::memcpy(&health, &h, 4);
            std::memcpy(&most, &m, 4);
            return most * 0.5f < health;
        }

        // the ring set the game itself picks for a fighter from the record's ring flags (+0x8BC, a halfword: the women's
        // over heavy over athletic, FUN_00123170 / FUN_001233e8), as the rows' words: for a row left to the game whose
        // clip the game would take as a step from a set's (the game adds to the clip playing)
        constexpr uint32_t kRingFlags = 0x8BCu;
        int gameOutWord(uint8_t *rdram, uint32_t fighter) // normal, athletic, heavy, woman
        {
            const uint32_t f = Ps2FastRead16(rdram, fighter + kRingFlags);
            return (f & 0x80u) ? 3 : (f & 0x10u) ? 2 : (f & 0x68u) ? 1 : 0;
        }
        int gameOverWord(uint8_t *rdram, uint32_t fighter) // normal, heavy, woman
        {
            const uint32_t f = Ps2FastRead16(rdram, fighter + kRingFlags);
            return (f & 0x80u) ? 2 : (f & 0x10u) ? 1 : 0;
        }

        // "ring out" rows' words: normal, athletic, heavy, woman
        uint32_t outClip(int word, bool fit)
        {
            switch (word)
            {
            case 1: return fit ? kOutAthletic : kOutNormal;
            case 2: return kOutHeavy;
            case 3: return kOutWoman;
            default: return kOutNormal;
            }
        }

        // the row's clip for one of the ring routines' calls, or -1
        int ringClip(uint8_t *rdram, uint32_t fighter, const Rows &r, uint32_t at, uint32_t asked)
        {
            switch (at)
            {
            case kAtOut:
            {
                const uint32_t step = Ps2FastRead32(rdram, fighter + kStep);
                if (step == 1u && r.through.any())
                    return r.through.clip >= 0 ? r.through.clip : static_cast<int>(outClip(r.through.word, healthy(rdram, fighter)));
                // the step on: the row's, or (through the ropes a set's) the game's own from the ring flags
                if (step == 2u && (r.down.any() || r.through.clip >= 0))
                {
                    const int k = static_cast<int>(asked - Ps2FastRead32(rdram, fighter + kClip)); // 1 the apron, 2 the floor
                    if (k != 1 && k != 2)
                        return -1;
                    if (r.down.clip >= 0)
                        return r.down.clip + k - 1;
                    const int word = r.down.word >= 0 ? r.down.word : gameOutWord(rdram, fighter);
                    return static_cast<int>(outClip(word, healthy(rdram, fighter))) + k;
                }
                return -1;
            }
            case kAtFromApron:
                if (!r.fromApron.any())
                    return -1;
                if (r.fromApron.clip >= 0)
                    return r.fromApron.clip;
                // normal, athletic A / B / C (above half health), heavy, woman
                if (r.fromApron.word >= 1 && r.fromApron.word <= 3 && !healthy(rdram, fighter))
                    return static_cast<int>(kInApron[0]);
                return static_cast<int>(kInApron[r.fromApron.word]);
            case kAtClimb:
                if (!r.climb.any())
                    return -1;
                return r.climb.clip >= 0 ? r.climb.clip : static_cast<int>(r.climb.word == 1 ? kClimbWoman : kClimbNormal);
            case kAtOver:
            case kAtShort:
            {
                // the row's, or (the climb a set's) the game's own from the ring flags
                if (!r.over.any() && r.climb.clip < 0)
                    return -1;
                const bool over = at == kAtOver;
                if (r.over.clip >= 0)
                    return r.over.clip + (over ? 1 : 0); // its parts: stops on the apron, over the ropes
                // normal, heavy, woman: over I113 / I110 / I126, the short one I112 / I112 / I125
                const int word = r.over.word >= 0 ? r.over.word : gameOverWord(rdram, fighter);
                const uint32_t climb = word == 2 ? kClimbWoman : kClimbNormal;
                if (word == 1)
                    return static_cast<int>(over ? kClimbNormal - 1u : kClimbNormal + 1u);
                return static_cast<int>(climb + (over ? 2u : 1u));
            }
            default:
                return -1;
            }
        }

        // FUN_00102008(fighter, kind), answered for a fighter with rows of its own; the game's for the rest
        void picker(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            const uint32_t fighter = getRegU32(ctx, 4), kind = getRegU32(ctx, 5);
            const Rows *r = rowsOf(rdram, fighter);
            int clip = -1;
            if (r && kind < 10u)
            {
                const bool apron = (Ps2FastRead16(rdram, fighter + kPlace) & 0x8u) != 0u;
                switch (kind)
                {
                case 0: clip = r->walk; break;
                case 1:
                case 2: clip = apron ? -1 : r->stance; break;
                case 3: clip = r->block; break;
                case 4:
                    if (r->hits >= 0)
                    {
                        const uint32_t hit = Ps2FastRead16(rdram, fighter + kHitFlags);
                        clip = r->hits + static_cast<int>((hit & 0x140u) ? 1u : ((hit >> 6) & 2u));
                    }
                    break;
                case 5: clip = apron ? -1 : r->runStart; break;
                case 6: clip = apron ? -1 : r->runLoop; break;
                case 7: clip = apron ? -1 : r->runStop; break;
                case 8: clip = r->dodge; break;
                case 9: clip = r->pin; break;
                }
            }
            if (clip < 0)
            {
                g_picker(rdram, ctx, runtime);
                return;
            }
            if (g_log >= 2)
                std::cerr << "[movement] player " << indexOf(fighter) << ": kind " << kind << " -> clip " << clip << std::endl;
            SET_GPR_U64(ctx, 2, static_cast<uint64_t>(clip));
            ctx->pc = getRegU32(ctx, 31);
        }

        // FUN_00132158(fighter, clip, flags): the ring routines' calls given the wrestler's own climbs
        void play(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
        {
            const uint32_t at = getRegU32(ctx, 31);
            if (!g_rows.empty() && (at == kAtOut || at == kAtFromApron || at == kAtClimb || at == kAtOver || at == kAtShort))
            {
                const uint32_t fighter = getRegU32(ctx, 4);
                if (const Rows *r = rowsOf(rdram, fighter))
                {
                    const uint32_t asked = getRegU32(ctx, 5);
                    const int clip = ringClip(rdram, fighter, *r, at, asked);
                    if (clip >= 0)
                    {
                        if (g_log >= 2)
                            std::cerr << "[movement] player " << indexOf(fighter) << ": ring clip 0x" << std::hex << asked
                                      << " (at 0x" << at << ") -> 0x" << clip << std::dec << " (" << clip << ")" << std::endl;
                        SET_GPR_U64(ctx, 5, static_cast<uint64_t>(clip));
                    }
                }
            }
            g_play(rdram, ctx, runtime);
        }

        int wordIndex(const std::string &row, const std::string &word)
        {
            for (const vendetta_wrestlers::MovementRow &r : vendetta_wrestlers::movementRows())
                if (row == r.key)
                    for (size_t i = 0; i < r.words.size(); ++i)
                        if (word == r.words[i])
                            return static_cast<int>(i);
            return -1;
        }
    }

    std::set<std::string> setNames(const std::set<uint32_t> &records)
    {
        std::set<std::string> names;
        for (uint32_t record : records)
            if (const vendetta_wrestlers::Movement *m = vendetta_wrestlers::movement(record))
                for (const auto &[row, pick] : m->rows)
                    if (!pick.set.empty())
                        names.insert(pick.set);
        return names;
    }

    void matchLoaded(const std::set<uint32_t> &records)
    {
        g_rows.clear();
        for (uint32_t record : records)
        {
            const vendetta_wrestlers::Movement *m = vendetta_wrestlers::movement(record);
            if (!m)
                continue;
            Rows r;
            for (const auto &[row, pick] : m->rows)
            {
                int first = -1;
                if (!pick.set.empty())
                {
                    first = vendetta_moves::setClip(pick.set);
                    if (first < 0)
                    {
                        std::cerr << "[movement] " << m->modName << ": " << m->wrestler << ": \"" << row << "\": " << pick.set
                                  << " isn't in this match: the game's own is played" << std::endl;
                        continue;
                    }
                }
                const int s = pick.style;
                const auto either = [&](int fromStyle, int fromSet) { return first >= 0 ? fromSet : s >= 0 ? fromStyle : -1; };
                if (row == "stance")
                    r.stance = either(0x2710 + s, first);
                else if (row == "walking")
                    r.walk = either(0x2727 + 2 * s, first);
                else if (row == "run")
                {
                    r.runStart = either(0x2744 + s, first);
                    r.runLoop = either(0x2749 + s, first + 1);
                    r.runStop = either(0x274E + s, first + 2);
                }
                else if (row == "block")
                {
                    r.block = either(0x275A + s, first);
                    r.hits = either(0x2760 + 3 * s, first + 1);
                }
                else if (row == "dodge")
                    r.dodge = either(0x2773 + s, first);
                else if (row == "pin")
                    r.pin = either(0x285A + 10 * s, first);
                else
                {
                    Ring ring;
                    ring.clip = first;
                    if (first < 0)
                        ring.word = wordIndex(row, pick.word);
                    if (row == "ring out: through the ropes")
                        r.through = ring;
                    else if (row == "ring out: down to the floor")
                        r.down = ring;
                    else if (row == "ring in: climb up from the floor")
                        r.climb = ring;
                    else if (row == "ring in: over the ropes")
                        r.over = ring;
                    else if (row == "ring in: from the apron")
                        r.fromApron = ring;
                }
            }
            g_rows[record] = r;
            if (g_log)
            {
                const auto ring = [](const Ring &g) {
                    return g.clip >= 0 ? "clip " + std::to_string(g.clip) : g.word >= 0 ? "word " + std::to_string(g.word) : std::string("game");
                };
                std::cerr << "[movement] record " << record << " (" << m->wrestler << "): stance " << r.stance << ", walk "
                          << r.walk << ", run " << r.runStart << "/" << r.runLoop << "/" << r.runStop << ", block " << r.block
                          << ", hits " << r.hits << ", dodge " << r.dodge << ", pin " << r.pin << "; out " << ring(r.through)
                          << " / " << ring(r.down) << ", in " << ring(r.climb) << " / " << ring(r.over) << " / "
                          << ring(r.fromApron) << " (-1, game: the game's pick)" << std::endl;
            }
        }
    }

    int stanceClip(uint8_t *rdram, uint32_t fighter)
    {
        const Rows *r = rowsOf(rdram, fighter);
        return r ? r->stance : -1;
    }

    bool ringOutToApron(uint8_t *rdram, uint32_t fighter, uint32_t &through, uint32_t &apron)
    {
        const Rows *r = rowsOf(rdram, fighter);
        if (!r || (!r->through.any() && !r->down.any()))
            return false;
        // a row it doesn't have: as the game's flags give it (athletic as normal), as the cage's door takes it
        const uint16_t flags = Ps2FastRead16(rdram, fighter + 0x8BCu);
        const uint32_t own = (flags & 0x80u) ? kOutWoman : (flags & 0x10u) ? kOutHeavy : kOutNormal;
        through = r->through.clip >= 0  ? static_cast<uint32_t>(r->through.clip)
                  : r->through.any() ? outClip(r->through.word == 1 ? 0 : r->through.word, false)
                                      : own;
        apron = r->down.clip >= 0  ? static_cast<uint32_t>(r->down.clip)
                : r->down.any() ? outClip(r->down.word == 1 ? 0 : r->down.word, false) + 1u
                                : own + 1u;
        return true;
    }
}

void installVendettaMovement(PS2Runtime &runtime)
{
    using namespace vendetta_movement;
    const char *on = std::getenv("VENDETTA_MOVEMENT");
    if (on && *on == '0')
    {
        std::cerr << "[movement] off: the game's own picks for every wrestler" << std::endl;
        return;
    }
    const char *log = std::getenv("VENDETTA_MOVEMENTLOG");
    g_log = log && *log ? std::atoi(log) : 0;
    g_picker = runtime.lookupFunction(kPicker);
    g_play = runtime.lookupFunction(kPlayClip);
    if (!g_picker || !g_play)
    {
        std::cerr << "[movement] the style picker or the clip starter was not found: the game's own picks" << std::endl;
        return;
    }
    runtime.replaceFunction(kPicker, picker);
    runtime.replaceFunction(kPlayClip, play);
}
