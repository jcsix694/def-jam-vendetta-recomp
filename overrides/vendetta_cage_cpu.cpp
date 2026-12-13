// Def Jam Vendetta (USA, SLUS-20639) - the cage match: the computer's wrestlers in it (climbing out, shaking a climber,
// never climbing by accident).
// Copied into ps2xRuntime/src/runner/ by tools/sync_generated.py; edit this file in the repo's overrides/ folder.
//
// The game's computer plays through a pad of its own: each picture its brain (0x22BDE8 + 0x3C0 x the fighter, B below)
// runs its current action B+0x0C through the table 0x27A928 with a0 = B, a1 = the fighter; the action writes the held
// and pressed buttons B+0x1C / B+0x20, which FUN_00107410 copies into the fighter's +0x668 / +0x66C before the state
// routines run. Every action is started by FUN_0010fcf0(B, fighter, n). The thinker (action 0, FUN_00109610) runs while
// no other action does, and acts only while the fighter's class B+0x44 is 1 or 0xA (the cage's state 102 is class 0xA).
//
// In a cage match:
// - FUN_0010fcf0 replaced: the actions that press triangle toward the ropes or try to leave the ring are not started
//   (57, backing into the ropes from a Blazin' opponent, becomes 3, the plain back away; 41, the apron move, and 54,
//   off the apron, become 4, wait; 45, after him out of the ring, becomes the shake when he is on the cage, else 4).
// - Action 16 (0x1079A0, an empty routine nothing starts) is the cage's own: CLIMB walks to a side and presses
//   triangle with the stick toward it; SHAKE walks to the climber's side and presses cross toward it; once on the cage,
//   shaking or waiting outside it presses nothing (the climb's own state makes a computer's inputs there).
// - The thinker wrapped: a computer in the cage's state is given action 16; with an opponent on the cage that can be
//   shaken, by a chance (the game's own answer to a turnbuckle climber: skill x 0.7 + 0.5, a third at level 0) it goes
//   to shake, and at the latest after "computer: seconds at most watching a climber" (by its level: all of it at 0,
//   two thirds at 1, a third at 2; a random part of that: the roll alone left a computer that kept failing it standing
//   there, the game's own thinker having nothing to do with an opponent on the cage); with ESCAPE on, by a chance a second (much higher while every opponent is down and hurt, as No Mercy's
//   trigger), it goes to climb out; with ESCAPE off, by a chance a second while an opponent is down, it climbs the
//   side nearest that opponent to dive off the top onto it (on the truss the climb's state presses cross: the
//   wrestler's own top-rope dive; none fitting, it climbs back down); otherwise the game's thinker, as the routine's
//   last call.
// - The climb's state lets a computer onto the cage only from action 16's CLIMB (vendetta_cage::cpuMayClimb).
// In a Hell in a Cell match (none of the above runs: they test the cage's rule bit):
// - The game's computer walks straight at its opponent, so with the cell's wall between them (vendetta_cell::apart) it
//   would press into the mesh. FUN_00107410 wrapped: a computer standing on the floor whose opponent is across the wall
//   is given action 16 and walked by vendetta_cell::cpuWay: round the cell's corners on the inside floor or the strip
//   outside, through the broken door's doorway, or, from inside with the door shut, to the door to break it (the stick
//   toward it, cross: the door's own shake then runs, the taps by cpuTap). Shut out (outside, the door shut) it waits
//   by the door. When nothing is between them any more (for kCellClearPictures) the game's thinker has it back.
//   Its walks of ours (the floor, the strip, the roof) turn as a walker turns: a way kept while it fits, a corner taken
//   round the diagonal, its facing turned toward the way it walks (walkToward / walkTurn); the game's walk alone turned
//   it over 24 pictures at each new way while the body already went that way, a slide. On the floor and in the ring
//   (to the door, the wall, round the cell) it faces its target all the way, as the game's walk does near it (walkHook),
//   forward or backward: the game's pick of the backward walk made again once the angle crosses 120 degrees.
// - An opponent on the cell's wall that can be shaken: by the cage's chances (a roll a second, the watch's most) the
//   computer goes for it, and chooses once a climb by cell.json's "computer: a climber: the chance it climbs too, in
//   place of shaking": it goes to the strip below the climber (by the door from inside), the stick into the wall and
//   cross: the cell's shake; or it climbs too, from the place to climb nearest itself on the strip outside (from inside,
//   out by the door), not near the climber (the user, 2026-11-26: "if the computer decides to climb up the cell, they
//   dont need to walk near the player climbing and climb near them, they should be able to climb to the nearest cell
//   wall"); the climber up on the roof first, it goes on up after it; the climber off the wall below the roof, it stops.
//   One on the wall that can't be shaken (getting on, on the cell's top): it waits below.
// - The roof (stage 5b-3): with its opponent standing on the cell's roof, after a moment (cell.json's "computer: seconds
//   before following its opponent up") it walks to the nearest place on the strip outside to climb from
//   (vendetta_cell::climbPlace; from inside, out by the door) and climbs (the stick into the wall, triangle:
//   vendetta_cage::cellCpuMayClimb lets it on); the climb's state holds up and stands it up on the top. Standing on the
//   strip outside with nobody standing near, it climbs by itself now and then (a roll a second, cell.json's chances,
//   much higher while every opponent is down and hurt). On the roof with an opponent there, the game's own thinker
//   fights (FUN_0010fcf0's actions of the ring and the apron turned into waits for a fighter on the roof; its pin try
//   let through, vendetta_cell.cpp); an opponent climbing up, it waits; with none on the roof it waits a little (longer
//   if it came up alone), walks to the roof's edge nearest its opponent (vendetta_cell::roofEdgePlace), the stick out
//   through it and triangle: the climb down, holding down to the rope hold and letting go. With a hole in the roof (a
//   broken panel) between it and where it goes (its opponent up there, the edge to climb down), it walks round the
//   hole by its nearest corner (vendetta_cell::holeDetour), then the game's thinker again.
// - Six sides: the strip outside is cut at the cell's two side corners (too near the outside walls for a body), so it is
//   two halves. vendetta_cell::cpuWay never walks through a cut; when its opponent (or, for an opponent inside, the
//   door) is on the other half it answers Over, and the computer climbs over the cell (kClimbOver, from the wall
//   nearest it on its own half); on the roof, by cell.json's "computer: climbed over the cell, the chance it stays on
//   the roof", it stays a while as one alone, else it goes straight down the far side (for an opponent inside, at the
//   edge over the door's half).
// - An opponent shaking the door on its side of the wall: the game's thinker takes state 102 for a taunt (class 0xA)
//   and mostly waits, circles or taunts back; after a moment (cell.json's "computer: seconds before going at its
//   opponent shaking the door") a computer on the floor close to the shaker goes at it with the game's own actions:
//   10 / 11 (a weak / strong grab, each walking in) or 9 (a hard strike). Not close (in the ring, or on the floor
//   farther off) it makes its own choice once a shake, by "computer: a door shaker not close: the chance it goes to
//   the door": it goes to the door (in the ring 45, out after it; on the floor our walk; then, close, the grab or the
//   strike), or it waits, left to the game's thinker. (The user, 2026-11-25: "if they are right near them, then they
//   can grapple/hit them. but if they are in the ring they can do what they want, either wait or go to the door";
//   the floor farther off: "treat it like the ring".)
// - In state 102 (shaking the door or a climber) the brain presses nothing: those states make a computer's taps.
// - Throws into the cage: the computer's lock-up (action 12) never presses triangle; its Irish whip is circle, pressed
//   when its 18 pictures are up. FUN_00107410 (the brain's buttons copied to the fighter's pad words) is wrapped: for
//   a computer holding an opponent from the front (state 35), both in the ring, whose brain presses circle, once a
//   lock-up by the cage file's chance the whip is made a throw into the cage: circle and its direction taken out of
//   the held and pressed words, triangle put in with the direction of the side the opponent stands nearest (the
//   lock-up's commit and the throw's own routine then run as for a player's press).
#include "ps2_runtime.h"
#include "ps2_runtime_macros.h"
#include "vendetta_cage.h"
#include "vendetta_cage_file.h"
#include "vendetta_callthen.h"
#include "vendetta_cell.h"
#include "vendetta_ring.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <random>
#include <string>

bool vendetta_testmatch_dummy(uint32_t player); // vendetta_testmatch.cpp: a test match's dummy (left alone)

namespace vendetta_cage_cpu
{
    constexpr uint32_t kStartAction = 0x10FCF0u; // FUN_0010fcf0(B, fighter, n): an action started (a leaf)
    constexpr uint32_t kThinker = 0x109610u;     // FUN_00109610(B, fighter): action 0, the thinker
    constexpr uint32_t kAction16 = 0x1079A0u;    // action 16: jr ra, never started by the game

    constexpr uint32_t kBrains = 0x22BDE8u, kBrainBytes = 0x3C0u;
    constexpr uint32_t kLevel = 0x00u, kSkill = 0x04u, kBaseSkill = 0x08u, kAction = 0x0Cu, kStep = 0x10u, kSpare = 0x14u,
                       kHeldOut = 0x1Cu, kPressedOut = 0x20u, kMyClass = 0x44u, kMyStateThen = 0x54u,
                       kHisStateThen = 0x84u, kFlags = 0xB6u, kTimer = 0xC4u;
    constexpr uint32_t kFighters = 0x22FE08u, kFighterBytes = 0xCD8u;
    constexpr uint32_t kRuleWord = 0x2361CCu, kMatchKind = 0x2361CEu, kMatchStep = 0x22FBD4u;
    constexpr uint32_t kMatchFlags = 0x22FDE4u, kDecided = 0x1000u;
    // the fighter's fields
    constexpr uint32_t kTarget = 0x0u, kPlayer = 0x30u, kState = 0x40u, kX = 0xCCu, kZ = 0xD4u, kHips = 0x15Cu, kHealth = 0x3A8u,
                       kFullHealth = 0x3ACu, kMomentum = 0x3B8u, kPlace = 0x5ACu, kOut = 0x5BBu, kPlay = 0x5BCu,
                       kBlazin = 0x5C3u;
    constexpr uint16_t kInRing = 4u;
    constexpr uint8_t kOutOfMatch = 0x10u, kInPlay = 2u, kTeamB = 4u, kComputer = 1u;
    constexpr uint32_t kStanding = 2u, kCageState = 102u, kOutOfRing = 14u; // 14: getting out through the ropes
    constexpr uint32_t kUp = 1u, kRight = 2u, kDown = 4u, kLeft = 8u, kTriangle = 0x1000u, kCross = 0x4000u;
    constexpr uint32_t kOwnAction = 16u;
    constexpr uint32_t kPadOut = 0x107410u;  // FUN_00107410(fighter index): the brain's buttons to the pad words
    constexpr uint32_t kCircle = 0x2000u, kLockUp = 35u, kGrapple = 0x5A6u, kFromBehind = 0x200u;

    PS2Runtime::RecompiledFunction g_startAction = nullptr, g_thinker = nullptr, g_padOut = nullptr;
    int g_whipChoice[4] = {};   // this lock-up's whip: 0 not rolled, 1 the whip kept, 2 a throw into the cage
    uint32_t g_throwWay[4] = {}; // the throw's direction bits

    enum class Mode { None, Climb, Shake, Wait };
    struct Cpu
    {
        Mode mode = Mode::None;
        float nx = 0.0f, nz = 1.0f, along = 0.0f; // CLIMB: the side and the place along it
        float pictures = 0.0f;                   // in this action
        float sinceRoll = 0.0f;                  // the climb's clock: a roll a second
        float sinceShakeRoll = 0.0f;
        float sinceTried = 1e9f;                 // pictures since the last climb tried
        bool climbNext = false;                  // a passed climb roll, used at the next think
        bool beenOnCage = false;                 // this action has had the fighter in the cage's state: done once out
        uint32_t diveAt = 0;                     // ESCAPE off: the opponent down that the passed roll is for
        float watching = 0.0f;                   // pictures standing in the ring with an opponent on the cage to shake
        float watchLimit = -1.0f;                // this watch's most, picked when it starts (-1: none started)
    };
    Cpu g_cpu[4];
    float g_fight = 0.0f; // pictures of this cage match's fight
    std::mt19937 g_random{0xC4A6Eu};

    bool cageMatch(uint8_t *rdram) { return (Ps2FastRead16(rdram, kRuleWord) & vendetta_cage::kRuleCage) != 0u; }
    bool escapeOn(uint8_t *rdram) { return (Ps2FastRead16(rdram, kRuleWord) & vendetta_cage::kRuleEscape) != 0u; }
    uint32_t fighterAt(uint32_t i) { return kFighters + kFighterBytes * i; }
    int indexOf(uint32_t fighter)
    {
        const uint32_t i = (fighter - kFighters) / kFighterBytes;
        return (fighter >= kFighters && i < 4u) ? static_cast<int>(i) : -1;
    }
    float readFloat(uint8_t *rdram, uint32_t a) { float f; uint32_t v = Ps2FastRead32(rdram, a); std::memcpy(&f, &v, 4); return f; }
    bool roll(float chance) { return std::uniform_real_distribution<float>(0.0f, 1.0f)(g_random) < chance; }
    const vendetta_cage::CpuNumbers &num() { return vendetta_cage::cageFile().cpu; }

    // a fighter fighting in the ring: in the match, in play, not out, not waiting outside or leaving by the door
    bool fighting(uint8_t *rdram, uint32_t f)
    {
        return static_cast<int32_t>(Ps2FastRead32(rdram, f + kPlayer)) != -1 && (Ps2FastRead8(rdram, f + kPlay) & kInPlay) &&
               !(Ps2FastRead8(rdram, f + kOut) & kOutOfMatch) && !vendetta_cage::waitingOutside(rdram, f) &&
               !vendetta_cage::outByFall(rdram, f);
    }
    // the other side: another team in tag and handicap, anyone in one on one and all against all
    bool opponents(uint8_t *rdram, uint32_t a, uint32_t b)
    {
        if (a == b)
            return false;
        if (!(Ps2FastRead8(rdram, kMatchKind) & 0x32u))
            return true;
        return ((Ps2FastRead8(rdram, a + kPlay) ^ Ps2FastRead8(rdram, b + kPlay)) & kTeamB) != 0u;
    }

    // the stick's bits toward a direction in the world (up -z, right +x, down +z, left -x)
    uint32_t bitsToward(float dx, float dz)
    {
        const float len = std::sqrt(dx * dx + dz * dz);
        if (len < 0.0001f)
            return 0u;
        dx /= len, dz /= len;
        return (dz < -0.38f ? kUp : 0u) | (dz > 0.38f ? kDown : 0u) | (dx < -0.38f ? kLeft : 0u) | (dx > 0.38f ? kRight : 0u);
    }

    // the ring's side nearest a place, leaving out a side an opponent is climbing (a race on another side): its outward
    // normal, and how far the ropes run each way from its middle
    void nearestSide(uint8_t *rdram, uint32_t fighter, float x, float z, float &nx, float &nz, float &half)
    {
        const int sides = vendetta_ring::activeSides() == 6 ? 6 : 4;
        float best = -1e9f;
        for (int k = 0; k < sides; ++k)
        {
            const float a = (sides == 6 ? 60.0f - 60.0f * k : 90.0f * k) * 3.14159265f / 180.0f;
            const float sx = std::sin(a), sz = std::cos(a);
            float d = x * sx + z * sz;
            for (uint32_t j = 0; j < 4u; ++j)
            {
                const uint32_t o = fighterAt(j);
                float onx = 0.0f, onz = 0.0f, along = 0.0f;
                if (opponents(rdram, fighter, o) && vendetta_cage::climbing(rdram, o) &&
                    vendetta_cage::climberSide(rdram, o, onx, onz, along) && onx * sx + onz * sz > 0.99f)
                    d -= 1000.0f;
            }
            if (d > best)
                best = d, nx = sx, nz = sz;
        }
        half = sides == 6 ? 35.0f * 0.57735f : 35.0f;
    }

    // the action's start, as FUN_0010fcf0 writes it (our own writes: no game call)
    void startAction(uint8_t *rdram, uint32_t brain, uint32_t fighter, uint32_t n)
    {
        const uint32_t target = Ps2FastRead32(rdram, fighter + kTarget);
        Ps2FastWrite32(rdram, brain + kAction, n);
        Ps2FastWrite32(rdram, brain + kStep, 0u);
        Ps2FastWrite32(rdram, brain + kSpare, 0u);
        Ps2FastWrite32(rdram, brain + kMyStateThen, Ps2FastRead32(rdram, fighter + kState));
        Ps2FastWrite32(rdram, brain + kHisStateThen, target ? Ps2FastRead32(rdram, target + kState) : 0u);
        Ps2FastWrite16(rdram, brain + kFlags, static_cast<uint16_t>((Ps2FastRead16(rdram, brain + kFlags) & 0xFFECu) | 1u));
    }
    void startOwn(uint8_t *rdram, uint32_t brain, uint32_t fighter, int index, Mode mode, const char *why)
    {
        Cpu &c = g_cpu[index];
        c.mode = mode;
        c.pictures = 0.0f;
        c.beenOnCage = Ps2FastRead32(rdram, fighter + kState) == kCageState;
        startAction(rdram, brain, fighter, kOwnAction);
        if (mode == Mode::Climb || mode == Mode::Shake)
            std::cerr << "[cage] cpu: player " << index
                      << (mode == Mode::Shake ? " goes to shake" : escapeOn(rdram) ? " goes to climb out" : " goes to climb to dive")
                      << " (" << why << ")" << std::endl;
    }

    // momentum for every step to the top hold, or Blazin'
    bool enoughMomentum(uint8_t *rdram, uint32_t fighter)
    {
        const auto &numbers = vendetta_cage::cageFile().numbers;
        const float need = numbers.stepCost * static_cast<float>(numbers.steps);
        return readFloat(rdram, fighter + kMomentum) >= need || (Ps2FastRead8(rdram, fighter + kBlazin) & 2u);
    }

    // the opponent nearest this fighter that is on the cage and can be shaken
    uint32_t climberToShake(uint8_t *rdram, uint32_t fighter)
    {
        uint32_t best = 0;
        float bestD = 1e30f;
        const float x = readFloat(rdram, fighter + kX), z = readFloat(rdram, fighter + kZ);
        for (uint32_t j = 0; j < 4u; ++j)
        {
            const uint32_t o = fighterAt(j);
            float nx = 0.0f, nz = 0.0f, along = 0.0f;
            if (!opponents(rdram, fighter, o) || static_cast<int32_t>(Ps2FastRead32(rdram, o + kPlayer)) == -1 ||
                !vendetta_cage::climberToShake(rdram, o, nx, nz, along))
                continue;
            const float dx = readFloat(rdram, o + kX) - x, dz = readFloat(rdram, o + kZ) - z;
            if (dx * dx + dz * dz < bestD)
                bestD = dx * dx + dz * dz, best = o;
        }
        return best;
    }

    // ---- FUN_0010fcf0: in a cage match, nothing that presses triangle toward the ropes or leaves the ring
    void startHook(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        if (cageMatch(rdram))
        {
            const uint32_t brain = getRegU32(ctx, 4), fighter = getRegU32(ctx, 5), n = getRegU32(ctx, 6);
            const int index = indexOf(fighter);
            uint32_t to = n;
            if (n == 57u)
                to = 3u;
            else if (n == 41u || n == 54u || ((n == 23u || n == 24u) && (Ps2FastRead16(rdram, fighter + kPlace) & kInRing)))
                to = 4u;
            else if (n == 45u)
            {
                const uint32_t target = Ps2FastRead32(rdram, fighter + kTarget);
                float nx = 0.0f, nz = 0.0f, along = 0.0f;
                if (index >= 0 && target && vendetta_cage::climberToShake(rdram, target, nx, nz, along))
                {
                    startOwn(rdram, brain, fighter, index, Mode::Shake, "after him onto the cage: the shake");
                    ctx->pc = getRegU32(ctx, 31);
                    return;
                }
                to = 4u;
            }
            SET_GPR_U64(ctx, 6, to);
        }
        else if (vendetta_cell::cellMatch(rdram) && vendetta_cell::onRoof(rdram, getRegU32(ctx, 5)))
        {
            // on the cell's roof: nothing of the ring's or the apron's (back in 23 / 24, the turnbuckle 39 / 53, the rope
            // move 40, the apron 41 / 54, out after him 45: a wait instead; 57, backing into the ropes, the plain back away)
            const uint32_t n = getRegU32(ctx, 6);
            uint32_t to = n;
            if (n == 57u)
                to = 3u;
            else if (n == 23u || n == 24u || n == 39u || n == 40u || n == 41u || n == 45u || n == 53u || n == 54u)
                to = 4u;
            SET_GPR_U64(ctx, 6, to);
        }
        g_startAction(rdram, ctx, runtime);
    }

    // ---- action 16, the cage's own
    void ownAction(uint8_t *rdram, R5900Context *ctx, PS2Runtime *)
    {
        const uint32_t brain = getRegU32(ctx, 4), fighter = getRegU32(ctx, 5);
        const int index = indexOf(fighter);
        ctx->pc = getRegU32(ctx, 31);
        if (!cageMatch(rdram) || index < 0)
            return;
        Cpu &c = g_cpu[index];
        const float step = readFloat(rdram, kMatchStep);
        c.pictures += step;
        const uint32_t state = Ps2FastRead32(rdram, fighter + kState);
        const float x = readFloat(rdram, fighter + kX), z = readFloat(rdram, fighter + kZ);
        uint32_t held = 0, pressed = 0;
        auto end = [&](const char *why) {
            if (why && (c.mode == Mode::Climb || c.mode == Mode::Shake))
                std::cerr << "[cage] cpu: player " << index << " stops: " << why << std::endl;
            c.mode = Mode::None;
            startAction(rdram, brain, fighter, 0u);
        };
        if (state == kCageState)
        {
            // on the cage, shaking or waiting outside: the cage's state makes a computer's inputs; until it is done
            c.beenOnCage = true;
            Ps2FastWrite32(rdram, brain + kHeldOut, 0u);
            Ps2FastWrite32(rdram, brain + kPressedOut, 0u);
            return;
        }
        if (c.beenOnCage)
            return end(nullptr); // the climb or the shake is over (down, shaken off, let go, the bar full)
        if ((Ps2FastRead16(rdram, kMatchFlags) & kDecided) || c.mode == Mode::None || c.mode == Mode::Wait ||
            state != kStanding || !(Ps2FastRead16(rdram, fighter + kPlace) & kInRing))
        {
            end(state != kStanding ? nullptr : "the match is decided or nothing to do");
            return;
        }
        float tx = 0.0f, tz = 0.0f, nx = c.nx, nz = c.nz;
        if (c.mode == Mode::Climb)
        {
            if (c.pictures > num().climbGiveUp)
                return end("couldn't reach the ropes in time");
            if (!enoughMomentum(rdram, fighter))
                return end("not enough momentum left for the steps");
            tx = nx * 37.0f + nz * c.along; // into the ropes, at the place along the side
            tz = nz * 37.0f - nx * c.along;
        }
        else // Shake
        {
            const uint32_t target = Ps2FastRead32(rdram, fighter + kTarget);
            float along = 0.0f;
            if (!target || !vendetta_cage::climberToShake(rdram, target, nx, nz, along))
                return end("nobody to shake");
            if (c.pictures > num().shakeGiveUp)
                return end("couldn't reach the climber's side in time");
            along += along > 0.0f ? -12.0f : 12.0f; // beside the climber, toward the side's middle
            tx = nx * 37.0f + nz * along;
            tz = nz * 37.0f - nx * along;
        }
        const float out = x * nx + z * nz;
        if (out >= 30.0f)
        {
            // at the ropes: the stick toward the cage, the button pressed now and then (a press is one picture)
            held = bitsToward(nx, nz);
            if (std::fmod(c.pictures, 8.0f) < step)
                pressed = c.mode == Mode::Climb ? kTriangle : kCross;
            // along the side, still far from the place: keep walking to it
            const float alongNow = x * nz - z * nx, target = c.mode == Mode::Climb ? c.along : alongNow;
            if (std::fabs(alongNow - target) > 6.0f)
                held = bitsToward(tx - x, tz - z), pressed = 0u;
        }
        else
            held = bitsToward(tx - x, tz - z);
        Ps2FastWrite32(rdram, brain + kHeldOut, held);
        Ps2FastWrite32(rdram, brain + kPressedOut, pressed);
        static const bool log = []() { const char *v = std::getenv("VENDETTA_CAGECLIMBLOG"); return v && v[0] >= '1'; }();
        if (log && std::fmod(c.pictures, 60.0f) < step)
            std::cerr << "[cage] cpu: player " << index << (c.mode == Mode::Climb ? " walking to climb" : " walking to shake")
                      << " at " << x << " " << z << " (out " << out << "), held 0x" << std::hex << held << " pressed 0x"
                      << pressed << std::dec << ", touched wall " << (Ps2FastRead32(rdram, fighter + 0x7A0u) ? "yes" : "no")
                      << std::endl;
    }

    // the climb's chance this second for a computer standing in the ring; 0 = not now. ESCAPE on: the climb out;
    // ESCAPE off: the climb to dive, only while an opponent is down (diveAt: the nearest one down)
    float climbChance(uint8_t *rdram, uint32_t fighter, uint32_t brain, const char *&why, uint32_t &diveAt)
    {
        const bool escape = escapeOn(rdram);
        diveAt = 0;
        float nearestDown = 1e30f;
        const vendetta_cage::CpuNumbers &n = num();
        if (!enoughMomentum(rdram, fighter))
            return 0.0f;
        bool anyOpponent = false, allDown = true, mateIn = false, mateGone = false;
        const float x = readFloat(rdram, fighter + kX), z = readFloat(rdram, fighter + kZ);
        for (uint32_t j = 0; j < 4u; ++j)
        {
            const uint32_t o = fighterAt(j);
            if (o == fighter || static_cast<int32_t>(Ps2FastRead32(rdram, o + kPlayer)) == -1)
                continue;
            if (!opponents(rdram, fighter, o))
            {
                if (fighting(rdram, o) && !vendetta_cage::climbing(rdram, o))
                    mateIn = true;
                else
                    mateGone = true;
                continue;
            }
            if (!fighting(rdram, o))
                continue;
            anyOpponent = true;
            const uint32_t s = Ps2FastRead32(rdram, o + kState);
            const bool down = s == 21u || s == 22u || s == 23u || s == 29u;
            const float health = readFloat(rdram, o + kHealth), full = std::max(readFloat(rdram, o + kFullHealth), 1.0f);
            if (!down || health / full > n.downHurt)
                allDown = false;
            const float dx = readFloat(rdram, o + kX) - x, dz = readFloat(rdram, o + kZ) - z;
            if (down && dx * dx + dz * dz < nearestDown)
                nearestDown = dx * dx + dz * dz, diveAt = o;
            if (!down && dx * dx + dz * dz < 15.0f * 15.0f)
                return 0.0f; // someone standing right by me
        }
        if (!anyOpponent || (!escape && !diveAt))
            return 0.0f;
        const float skill = std::clamp(readFloat(rdram, brain + kSkill), 0.0f, 1.0f);
        // VENDETTA_CAGETEST_CLIMB=<chance a second> (tests): every computer climbs that often, whatever else
        static const float testChance = []() { const char *v = std::getenv("VENDETTA_CAGETEST_CLIMB"); return v && *v ? static_cast<float>(std::atof(v)) : -1.0f; }();
        if (testChance >= 0.0f)
        {
            why = "the test's chance";
            return testChance;
        }
        if (!escape)
        {
            if (readFloat(rdram, fighter + kMomentum) < n.diveMomentum && !(Ps2FastRead8(rdram, fighter + kBlazin) & 2u))
                return 0.0f;
            why = "an opponent down: the dive";
            return std::min(n.dive * (0.5f + skill), 1.0f);
        }
        float p = allDown ? n.climbDown : std::min(n.climb + n.climbMore * g_fight / 3600.0f, n.climbMost);
        why = allDown ? "every opponent down and hurt" : "a chance";
        p *= 0.5f + skill;
        if (mateIn)
            p *= 0.5f;
        if (mateGone)
            p *= 3.0f;
        return std::min(p, 1.0f);
    }

    // ---- the thinker (action 0), in a cage match
    void thinkerHook(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        const uint32_t brain = getRegU32(ctx, 4), fighter = getRegU32(ctx, 5);
        const int index = indexOf(fighter);
        if (!cageMatch(rdram) || index < 0 || (Ps2FastRead16(rdram, kMatchFlags) & kDecided))
        {
            g_thinker(rdram, ctx, runtime);
            return;
        }
        Cpu &c = g_cpu[index];
        const uint32_t state = Ps2FastRead32(rdram, fighter + kState);
        // in the cage's state (on the cage, shaking, waiting outside): action 16 holds the pad still
        if (state == kCageState)
        {
            startOwn(rdram, brain, fighter, index, vendetta_cage::climbing(rdram, fighter) ? Mode::Climb : Mode::Wait, "");
            ctx->pc = getRegU32(ctx, 31);
            return;
        }
        const bool standingIn = state == kStanding && (Ps2FastRead16(rdram, fighter + kPlace) & kInRing) &&
                                fighting(rdram, fighter) && Ps2FastRead32(rdram, brain + kMyClass) == 1u;
        if (standingIn)
        {
            const float skill = std::clamp(readFloat(rdram, brain + kSkill), 0.0f, 1.0f);
            const uint32_t level = Ps2FastRead32(rdram, brain + kLevel);
            // an opponent on the cage: the shake, by a roll each second (at once after coming down to shake)
            const bool cameDown = vendetta_cage::cpuDroppedToShake(rdram, fighter);
            const bool watchedLongEnough = c.watchLimit >= 0.0f && c.watching >= c.watchLimit;
            // VENDETTA_CAGETEST_NOSHAKE=1 (tests): no shake by chance (coming down to shake still does)
            static const bool noShake = []() { const char *v = std::getenv("VENDETTA_CAGETEST_NOSHAKE"); return v && v[0] == '1'; }();
            if (const uint32_t climber = climberToShake(rdram, fighter);
                climber && (cameDown || (!noShake && (c.sinceShakeRoll >= 60.0f || watchedLongEnough))))
            {
                c.sinceShakeRoll = 0.0f;
                float p = (skill * 0.7f + 0.5f) * num().shake;
                if (level == 0u)
                    p *= 0.35f;
                if (cameDown || watchedLongEnough || roll(p))
                {
                    Ps2FastWrite32(rdram, fighter + kTarget, climber);
                    std::cerr << "[cage] cpu: player " << index << " watched the climber " << c.watching / 60.0f
                              << " s (its most " << c.watchLimit / 60.0f << " s, level " << level << ")" << std::endl;
                    startOwn(rdram, brain, fighter, index, Mode::Shake,
                             watchedLongEnough && !cameDown ? "an opponent on the cage, watched long enough" : "an opponent on the cage");
                    ctx->pc = getRegU32(ctx, 31);
                    return;
                }
            }
            // the climb: ESCAPE on, out, from the side nearest; ESCAPE off, to dive, from the side nearest the
            // opponent down (still fighting), at its place along the side, that opponent made the target
            const bool toDive = !escapeOn(rdram);
            if (c.climbNext && ((toDive && !(c.diveAt && fighting(rdram, c.diveAt) && opponents(rdram, fighter, c.diveAt))) ||
                                !enoughMomentum(rdram, fighter)))
                c.climbNext = false;
            if (c.climbNext)
            {
                c.climbNext = false;
                c.sinceTried = 0.0f;
                float nx = 0.0f, nz = 1.0f, half = 35.0f;
                float x = readFloat(rdram, fighter + kX), z = readFloat(rdram, fighter + kZ);
                if (toDive)
                {
                    x = readFloat(rdram, c.diveAt + kX), z = readFloat(rdram, c.diveAt + kZ);
                    Ps2FastWrite32(rdram, fighter + kTarget, c.diveAt);
                }
                nearestSide(rdram, fighter, x, z, nx, nz, half);
                c.nx = nx, c.nz = nz;
                c.along = std::clamp(x * nz - z * nx, -(half - 9.0f), half - 9.0f);
                startOwn(rdram, brain, fighter, index, Mode::Climb, toDive ? "an opponent down" : "its chance came");
                ctx->pc = getRegU32(ctx, 31);
                return;
            }
        }
        g_thinker(rdram, ctx, runtime);
    }

    // the direction bits (up -z, right +x, down +z, left -x, and the four between) that point best at a side
    uint32_t wayToward(float nx, float nz)
    {
        uint32_t best = 0;
        float most = -2.0f;
        for (uint32_t bits = 1; bits < 16u; ++bits)
        {
            if ((bits & (kUp | kDown)) == (kUp | kDown) || (bits & (kLeft | kRight)) == (kLeft | kRight))
                continue;
            float dx = ((bits & kRight) ? 1.0f : 0.0f) - ((bits & kLeft) ? 1.0f : 0.0f);
            float dz = ((bits & kDown) ? 1.0f : 0.0f) - ((bits & kUp) ? 1.0f : 0.0f);
            const float length = std::sqrt(dx * dx + dz * dz), d = (dx * nx + dz * nz) / length;
            if (d > most)
            {
                most = d;
                best = bits;
            }
        }
        return best;
    }

    // ---- Hell in a Cell (stage 5)
    constexpr uint16_t kOnFloor = 0x10u;
    constexpr float kCellClearPictures = 20.0f; // nothing between it and its goal this long: the game's thinker again
    constexpr float kShakeBelow = 1.5f;          // the shaker's goal: this much further out than the climber's hips
    constexpr float kStripMost = 72.0f;          // a goal on the strip kept off the barricade (77, the body's box)
    struct CellCpu
    {
        bool on = false;          // action 16 is ours, walking round the cell
        int turn = 0, leg = 0;    // vendetta_cell::cpuWay's, kept
        float clear = 0.0f;       // pictures with nothing between it and its opponent
        bool shaking = false;     // going to shake a climber off the cell
        uint32_t climber = 0;
        float sinceShakeRoll = 0.0f, watching = 0.0f, watchLimit = -1.0f, pictures = 0.0f;
        float doorWatch = 0.0f, doorWait = -1.0f; // an opponent shaking the door: watched so long, the moment to go
        bool doorGoing = false;   // walking (our action 16, round the ring on the floor) to the door's shaker
        int doorChoice = -1;      // not close to the shaker: -1 not chosen yet this shake, 0 waits, 1 goes to the door
        bool hitOff = false;      // its strike started at an opponent balancing at an edge (once a balance)
        uint32_t climbChoice = 0; // the climber it has chosen for (shake or climb too), until no one is on the wall
        int told = -1;            // the last way said in the log
        // the roof (stage 5b-3)
        int climb = 0;            // kFollowUp / kClimbAlone: going to climb the cell; kClimbDown: off the roof
        float gx = 0.0f, gz = 0.0f, nx = 0.0f, nz = 1.0f; // where to climb (the wall's or the edge's outward normal)
        float climbPictures = 0.0f;
        float follow = -1.0f;     // pictures left before following its opponent up (-1: not started)
        float sinceClimbRoll = 0.0f, fight = 0.0f;
        float roofWait = 0.0f, roofWaitLimit = -1.0f;
        bool hadCompany = false;  // an opponent has been on the roof with it (or it followed one up)
        int climbTurn = 0, climbLeg = 0;
        bool paused = false;      // its own climb paused by a hit or a grab (said once)
        bool over = false;        // its climb was to get by a cut in the strip (kClimbOver): on the roof, stay or go on
        bool throughHole = false; // its climb down is through a hole in the roof (into the ring), not off the edge
    };
    CellCpu g_cellCpu[4];
    // kClimbOver: no walk on the strip reaches where it is going (six sides: the strip cut at its two side corners, its
    // opponent or the door on the other half): up the wall nearest it, then down the far side
    enum CellClimb { kNoClimb = 0, kFollowUp = 1, kClimbAlone = 2, kClimbDown = 3, kClimbToo = 4, kClimbOver = 5 };

    bool cellLog()
    {
        static const bool log = []() { const char *v = std::getenv("VENDETTA_CELLLOG"); return v && v[0] >= '1'; }();
        return log;
    }

    // an opponent of this fighter on the cell's wall (the nearest), and whether it can be shaken
    uint32_t cellClimberOf(uint8_t *rdram, uint32_t fighter, float &x, float &z, float &nx, float &nz, bool &canShake)
    {
        uint32_t best = 0;
        float bestD = 1e30f;
        const float fx = readFloat(rdram, fighter + kX), fz = readFloat(rdram, fighter + kZ);
        for (uint32_t j = 0; j < 4u; ++j)
        {
            const uint32_t o = fighterAt(j);
            float ox, oz, onx, onz;
            bool can = false;
            if (!opponents(rdram, fighter, o) || static_cast<int32_t>(Ps2FastRead32(rdram, o + kPlayer)) == -1 ||
                !vendetta_cage::cellClimber(rdram, o, ox, oz, onx, onz, can))
                continue;
            const float d = (ox - fx) * (ox - fx) + (oz - fz) * (oz - fz) - (can ? 1e6f : 0.0f); // one to shake first
            if (d < bestD)
                bestD = d, best = o, x = ox, z = oz, nx = onx, nz = onz, canShake = can;
        }
        return best;
    }

    // the strip below a climber, beside it toward its side's middle, not by the door (no shake starts there)
    void belowClimber(float x, float z, float nx, float nz, float &gx, float &gz)
    {
        const float tx = -nz, tz = nx, along = x * tx + z * tz, way = along > 0.0f ? -1.0f : 1.0f;
        for (float off : {6.0f, -6.0f, 14.0f, -14.0f, 22.0f, -22.0f})
        {
            gx = std::clamp(x + nx * kShakeBelow + tx * way * off, -kStripMost, kStripMost);
            gz = std::clamp(z + nz * kShakeBelow + tz * way * off, -kStripMost, kStripMost);
            float top = 0.0f;
            if (!vendetta_cell::overDoor(gx - nx * kShakeBelow, gz - nz * kShakeBelow, top))
                return;
        }
    }

    // ---- the computer's walks round the cell (the floor and the roof): turned as a walker turns, never slid sideways
    // The game's walk (FUN_0013d8a0, state 2) moves the anchor the stick's way at once and, far from its opponent
    // (+0x558 not under 20), turns the facing toward that way by the angle / (24 - timer + step), the timer +0x438 reset
    // by every new way: a new way is reached over 24 pictures; near, it turns toward the opponent's heading +0x55C
    // (a climber on the wall, an opponent just across the mesh), the forward walk clip going sideways. Our walks round
    // the cell change way at each corner of the way (90 degrees on the square), and by a way's edge between two of the
    // stick's eight the stick changed back and forth, each change the 24 pictures again: the computer walked sideways to
    // its facing for up to half a second, a slide (the user, 2026-12-13). So a computer's walk here: the way it walks kept while where it is going is within
    // kWalkKeep of it; a change of more than 45 degrees taken a way at a time (a corner round the diagonal); a change made
    // once the facing has come round to the way it walks (at most kWalkHoldMost pictures held); and its facing turned
    // toward the way at most kWalkTurn a picture (walkTurn, the game's own turn on top of it).
    constexpr float kWalkKeep = 35.0f, kWalkTurn = 9.0f, kWalkSettled = 12.0f, kWalkHoldMost = 15.0f;
    constexpr float kWalkNear = 6.0f; // nearer its goal than this: the plain way (no kept way to circle the goal with)
    constexpr uint32_t kFacing = 0xDCu, kClipFacing = 0x148u, kOpponentDistance = 0x558u, kOpponentHeading = 0x55Cu,
                       kWalkReference = 0x56Cu, kWalkTimer = 0x438u;
    constexpr float kWalkFacesOpponent = 20.0f; // the game's walk faces its opponent nearer than this (0x13DA74)
    constexpr float kBackwardFrom = 120.0f, kForwardFrom = 105.0f; // the game's backward walk past 120 (0x13DB80)
    constexpr float kFaceHold = 10.0f; // a walk facing its target: pictures a way is kept at least (each change a new pick)
    struct WalkWay
    {
        uint32_t bits = 0;  // the way it walks (the stick's bits), 0: no walk of ours last picture
        float held = 0.0f;  // pictures a change has waited for the facing
        bool used = false;  // a walk of ours this picture
        bool face = false;  // this picture's walk faces its target, near or far
        bool facing = false; // this picture: the game's walk made to face the target (walkHook)
        bool nudge = false;  // this picture: the target's heading the walk's pick reads (walkHook), kept backward
        float pickHeading = 0.0f;
        bool wasNear = false; // last picture: a facing walk near its target
        bool back = false;  // the walk the game picked: backward
        uint32_t lastHeld = 0; // last picture's stick way
    };
    WalkWay g_walk[4];

    float degreesOff(float a, float b) { return std::fabs(std::fmod(a - b + 540.0f, 360.0f) - 180.0f); }
    float wayHeading(uint32_t bits) // the stick's way as a facing (degrees, 0 toward +z, 90 toward +x)
    {
        const float dx = ((bits & kRight) ? 1.0f : 0.0f) - ((bits & kLeft) ? 1.0f : 0.0f);
        const float dz = ((bits & kDown) ? 1.0f : 0.0f) - ((bits & kUp) ? 1.0f : 0.0f);
        return std::atan2(dx, dz) * 57.2957795f;
    }
    // VENDETTA_CELLCPU_WALK=0 (tests): the computer's walks round the cell as before (the stick straight at each place,
    // the game's own turn)
    bool walkOn()
    {
        static const bool on = []() { const char *v = std::getenv("VENDETTA_CELLCPU_WALK"); return !(v && *v == '0'); }();
        return on;
    }
    bool walking(uint8_t *rdram, uint32_t f) { return walkOn() && Ps2FastRead32(rdram, f + kState) == kStanding; }

    // the stick for a computer's walk of ours toward (dx, dz), len away from where it is going
    uint32_t walkToward(uint8_t *rdram, uint32_t f, float dx, float dz, float len)
    {
        const uint32_t want = bitsToward(dx, dz);
        const int i = indexOf(f);
        if (i < 0 || !want)
            return want;
        WalkWay &w = g_walk[i];
        w.used = true;
        if (!w.bits || !walking(rdram, f) || len < kWalkNear || want == w.bits)
        {
            w.bits = want, w.held = 0.0f;
            return want;
        }
        const float to = std::atan2(dx, dz) * 57.2957795f, now = wayHeading(w.bits);
        if (degreesOff(to, now) <= kWalkKeep)
            return w.bits; // kept: no flick between two ways
        if (w.face && w.held < kFaceHold)
        {
            w.held += std::max(readFloat(rdram, kMatchStep), 0.25f);
            return w.bits; // facing its target: a way kept a while (no pick of the walk at every picture round a corner)
        }
        if (!w.face && // (facing its target: not waited for)
            degreesOff(readFloat(rdram, f + kFacing), now) > kWalkSettled && w.held < kWalkHoldMost)
        {
            w.held += std::max(readFloat(rdram, kMatchStep), 0.25f);
            return w.bits; // the facing still coming round to the way it walks
        }
        uint32_t next = want;
        if (degreesOff(to, now) > 67.5f)
        {
            // a way at a time: the one 45 degrees round toward where it is going
            const float side = std::fmod(to - now + 540.0f, 360.0f) - 180.0f > 0.0f ? 45.0f : -45.0f;
            const float a = (now + side) / 57.2957795f;
            next = bitsToward(std::sin(a), std::cos(a));
        }
        w.bits = next, w.held = 0.0f;
        return next;
    }

    // after the computer's plan, before its buttons reach its pad words and its state runs: the facing of a computer on a
    // walk of ours turned toward the way it walks, at most kWalkTurn a picture
    void walkTurn(uint8_t *rdram, uint32_t index)
    {
        WalkWay &w = g_walk[index];
        const uint32_t f = fighterAt(index), brain = kBrains + kBrainBytes * index;
        const uint32_t held = Ps2FastRead32(rdram, brain + kHeldOut);
        w.facing = false, w.nudge = false;
        if (!w.used || Ps2FastRead32(rdram, brain + kAction) != kOwnAction || Ps2FastRead32(rdram, brain + kPressedOut) != 0u ||
            (held & ~0xFu) || !(held & 0xFu) || !walking(rdram, f))
        {
            if (!w.used)
                w.bits = 0u, w.held = 0.0f;
            w.wasNear = false, w.lastHeld = 0u;
            return;
        }
        const float heading = wayHeading(held & 0xFu);
        // a walk facing its target (to the cell's door, and on to the wall from it; the user, 2026-12-13: "always be
        // focused on their target whilst walking to the door ... walking backwards as the door is behind them, or walking
        // forward as the target is in front of the door"): the game's own walk as near its target, facing it, forward or
        // backward, at any distance (walkHook: farther than 20 the game's walk faces the way it walks). The game picks the backward walk when the way is more than 120 degrees from
        // the target's heading, only as a way starts (the timer +0x438 reset: 0x13DB28 takes +0x55C into +0x56C, 0x13DB80
        // the 120); a player's stick changes way as the target moves round, the computer's held one way did not, and as
        // it passed its target the angle grew past 120 on the forward walk: its legs walking forward, going backward (the
        // user, 2026-12-13: a glide). So the pick is made again (the timer reset) once the angle crosses 120, back to
        // forward under 105.
        if (w.face)
        {
            w.facing = true;
            const float target = readFloat(rdram, f + kOpponentHeading);
            const float off = degreesOff(heading, target);
            const uint32_t way = held & 0xFu;
            if (!w.wasNear || way != w.lastHeld)
            {
                // a new way (or just started): the game picks this picture itself, by its 120; a backward walk kept down
                // to 105 (the heading its pick reads turned to 121 for this picture's walk)
                const bool back = w.wasNear && w.back ? off >= kForwardFrom : off > kBackwardFrom;
                if (back && off <= kBackwardFrom)
                {
                    const float side = std::fmod(target - heading + 540.0f + 360.0f, 360.0f) - 180.0f >= 0.0f ? 1.0f : -1.0f;
                    w.nudge = true, w.pickHeading = heading + side * (kBackwardFrom + 1.0f);
                }
                w.back = back;
            }
            else if (w.back ? off < kForwardFrom : off > kBackwardFrom)
            {
                w.back = !w.back;
                Ps2FastWrite32(rdram, f + kWalkTimer, 0u); // its pick made again this picture
            }
            w.wasNear = true, w.lastHeld = way;
            return;
        }
        w.wasNear = false, w.lastHeld = held & 0xFu;
        auto put = [&](uint32_t at, float v) {
            v = std::fmod(v + 540.0f + 360.0f, 360.0f) - 180.0f;
            uint32_t bits;
            std::memcpy(&bits, &v, 4);
            Ps2FastWrite32(rdram, f + at, bits);
        };
        // always a forward walk facing the way: the game's walk goes backward (facing the way + 180) when the way is more
        // than 120 degrees from its reference, the opponent's heading +0x55C (written at 0x11AC40 each picture before the
        // brain and this hook), taken into +0x56C when the way changes, and near its opponent faces that heading: round
        // the cell, away from an opponent across the wall, the computer swung round between its backward and forward
        // walks at a corner, and near one it walked sideways. This picture only, the heading is the way it walks (our
        // walks never fight: the wall is between them, or it is on its way below a climber).
        put(kOpponentHeading, heading);
        put(kWalkReference, heading);
        const float facing = readFloat(rdram, f + kFacing);
        const float off = std::fmod(heading - facing + 540.0f + 360.0f, 360.0f) - 180.0f;
        // (far round, as setting off facing away: twice as quick, a pivot as it steps off)
        const float most = kWalkTurn * (std::fabs(off) > 60.0f ? 2.0f : 1.0f) * std::max(readFloat(rdram, kMatchStep), 0.25f);
        const float turn = std::clamp(off, -most, most);
        if (std::fabs(turn) < 0.001f)
            return;
        put(kFacing, facing + turn);
        put(kClipFacing, readFloat(rdram, f + kClipFacing) + turn); // (a walk clip started this picture takes its facing from here)
    }

    // FUN_0013d8a0 (state 2, the walk): for a computer's walk facing its target (walkTurn), the distance to its opponent
    // +0x558 seen as under 20 while it runs, so the walk faces the target (+0x55C) as near it. +0x558 is put back once
    // it returns; FUN_0011aa70 writes it again each picture (0x11AC40).
    PS2Runtime::RecompiledFunction g_walkRoutine = nullptr;
    constexpr uint32_t kWalkRoutine = 0x13D8A0u;
    void walkHook(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        const uint32_t f = getRegU32(ctx, 4);
        const int i = indexOf(f);
        const bool away = i >= 0 && g_walk[i].facing && readFloat(rdram, f + kOpponentDistance) >= kWalkFacesOpponent;
        const bool nudge = i >= 0 && g_walk[i].facing && g_walk[i].nudge;
        if (!away && !nudge)
        {
            g_walkRoutine(rdram, ctx, runtime);
            return;
        }
        auto put = [&](uint32_t at, float v) {
            uint32_t bits;
            std::memcpy(&bits, &v, 4);
            Ps2FastWrite32(rdram, f + at, bits);
        };
        const uint32_t distance = Ps2FastRead32(rdram, f + kOpponentDistance), heading = Ps2FastRead32(rdram, f + kOpponentHeading);
        if (away)
            put(kOpponentDistance, kWalkFacesOpponent - 1.0f);
        if (nudge)
            put(kOpponentHeading, std::fmod(g_walk[i].pickHeading + 540.0f + 360.0f, 360.0f) - 180.0f);
        vendetta_callthen::callThen(rdram, ctx, runtime, g_walkRoutine, [f, distance, heading](uint8_t *rdram, R5900Context *) {
            Ps2FastWrite32(rdram, f + kOpponentDistance, distance);
            Ps2FastWrite32(rdram, f + kOpponentHeading, heading);
        });
    }

    // the stick for a walk on the floor toward (tx, tz). Inside the cell, off the ring, near the apron, the walk is steered
    // out from the ring's side as well until it is clear of it: the stick's eight ways round a walk toward the way's corners
    // to one straight along the apron, the body held against it, and the game's going round the apron (state 2's check
    // 4) then took the walker over at the side's middle (stood there turning, its walk clip started again each picture)
    constexpr float kApronClear = 50.0f; // the ring's sides at 41, the body's box 4.5, and a little: the walk's way is at 53
    uint32_t floorWalk(uint8_t *rdram, uint32_t f, float x, float z, float tx, float tz)
    {
        float dx = tx - x, dz = tz - z;
        const float len = std::sqrt(dx * dx + dz * dz);
        if (len > 0.001f && !(Ps2FastRead16(rdram, f + kPlace) & kInRing) && vendetta_cell::fighterSide(rdram, f) == 0)
        {
            // the ring's side the fighter is furthest out from (its outward normal), as nearestSide's
            const int sides = vendetta_ring::activeSides() == 6 ? 6 : 4;
            float out = -1e9f, nx = 0.0f, nz = 1.0f;
            for (int k = 0; k < sides; ++k)
            {
                const float a = (sides == 6 ? 60.0f - 60.0f * k : 90.0f * k) * 3.14159265f / 180.0f;
                const float d = x * std::sin(a) + z * std::cos(a);
                if (d > out)
                    out = d, nx = std::sin(a), nz = std::cos(a);
            }
            if (out < kApronClear)
                dx += nx * len * 0.6f, dz += nz * len * 0.6f;
        }
        if (const int i = indexOf(f); i >= 0)
            g_walk[i].face = true; // (on the floor: facing its target near it)
        return walkToward(rdram, f, dx, dz, len);
    }

    // ---- the roof (stage 5b-3)
    constexpr float kHoleWay = 8.0f; // its way round a hole in the roof: this far out from the hole's corners
    constexpr float kHitOffReach = 8.5f; // near enough to an opponent balancing at an edge for its strike (bodies stop about 7 apart)
    float pictureSeconds(float seconds, bool spread)
    {
        return seconds * 60.0f * (spread ? std::uniform_real_distribution<float>(0.5f, 1.5f)(g_random) : 1.0f);
    }
    // the nearest opponent standing on the cell's roof (0: none)
    uint32_t opponentOnRoof(uint8_t *rdram, uint32_t f)
    {
        uint32_t best = 0;
        float bestD = 1e30f;
        const float x = readFloat(rdram, f + kHips), z = readFloat(rdram, f + kHips + 8u);
        for (uint32_t j = 0; j < 4u; ++j)
        {
            const uint32_t o = fighterAt(j);
            if (!opponents(rdram, f, o) || static_cast<int32_t>(Ps2FastRead32(rdram, o + kPlayer)) == -1 ||
                !fighting(rdram, o) || !vendetta_cell::onRoof(rdram, o))
                continue;
            const float dx = readFloat(rdram, o + kHips) - x, dz = readFloat(rdram, o + kHips + 8u) - z;
            if (dx * dx + dz * dz < bestD)
                bestD = dx * dx + dz * dz, best = o;
        }
        return best;
    }
    // an opponent on the cell's wall on its way up (not on its way down from the roof)
    bool opponentGoingUp(uint8_t *rdram, uint32_t f)
    {
        for (uint32_t j = 0; j < 4u; ++j)
        {
            const uint32_t o = fighterAt(j);
            if (opponents(rdram, f, o) && static_cast<int32_t>(Ps2FastRead32(rdram, o + kPlayer)) != -1 &&
                vendetta_cage::climbing(rdram, o) && !vendetta_cage::cellClimbingDown(rdram, o))
                return true;
        }
        return false;
    }
    // the chance this second of climbing by itself, standing on the strip outside, or (out) going out from inside the
    // cell to climb it; 0 = not now
    float cellClimbChance(uint8_t *rdram, uint32_t f, uint32_t brain, const CellCpu &c, const char *&why, bool out = false)
    {
        const vendetta_cell::Numbers &n = vendetta_cell::numbers();
        bool anyOpponent = false, allDown = true;
        const float x = readFloat(rdram, f + kHips), z = readFloat(rdram, f + kHips + 8u);
        for (uint32_t j = 0; j < 4u; ++j)
        {
            const uint32_t o = fighterAt(j);
            if (!opponents(rdram, f, o) || static_cast<int32_t>(Ps2FastRead32(rdram, o + kPlayer)) == -1 || !fighting(rdram, o))
                continue;
            if (vendetta_cage::climbing(rdram, o) || vendetta_cell::onRoof(rdram, o))
                return 0.0f; // someone on the cell already: following or shaking is the plan, not this
            anyOpponent = true;
            const uint32_t s = Ps2FastRead32(rdram, o + kState);
            const bool down = s == 21u || s == 22u || s == 23u || s == 29u;
            const float health = readFloat(rdram, o + kHealth), full = std::max(readFloat(rdram, o + kFullHealth), 1.0f);
            if (!down || health / full > num().downHurt)
                allDown = false;
            const float dx = readFloat(rdram, o + kHips) - x, dz = readFloat(rdram, o + kHips + 8u) - z;
            if (!down && dx * dx + dz * dz < n.cpuNear * n.cpuNear)
                return 0.0f; // someone standing near
        }
        if (!anyOpponent)
            return 0.0f;
        // VENDETTA_CELLTEST_CLIMB=<chance a second> (tests): that chance, whatever else
        static const float testChance = []() { const char *v = std::getenv("VENDETTA_CELLTEST_CLIMB"); return v && *v ? static_cast<float>(std::atof(v)) : -1.0f; }();
        if (testChance >= 0.0f)
        {
            why = "the test's chance";
            return testChance;
        }
        const float skill = std::clamp(readFloat(rdram, brain + kSkill), 0.0f, 1.0f);
        why = allDown ? "every opponent down and hurt" : "a chance";
        const float p = out ? (allDown ? n.cpuGoOutHurt : std::min(n.cpuGoOut + n.cpuGoOutMore * c.fight / 3600.0f, n.cpuGoOutMost))
                            : (allDown ? n.cpuClimbHurt : std::min(n.cpuClimb + n.cpuClimbMore * c.fight / 3600.0f, n.cpuClimbMost));
        return std::min(p * (0.5f + skill), 1.0f);
    }

    // the computer and the roof, before the rest of cellPicture: true = this picture is done here
    bool cellRoofPlan(uint8_t *rdram, uint32_t index, uint32_t f, uint32_t brain, CellCpu &c, float step, uint32_t state)
    {
        const vendetta_cell::Numbers &n = vendetta_cell::numbers();
        auto own = [&](uint32_t held, uint32_t pressed) {
            if (Ps2FastRead32(rdram, brain + kAction) != kOwnAction)
                startAction(rdram, brain, f, kOwnAction);
            c.on = true;
            Ps2FastWrite32(rdram, brain + kHeldOut, held);
            Ps2FastWrite32(rdram, brain + kPressedOut, pressed);
        };
        auto say = [&](const std::string &what) {
            if (cellLog())
                std::cerr << "[cell] cpu: player " << index << " " << what << std::endl;
        };
        auto place = [](float x, float z) { return "(" + std::to_string(x) + ", " + std::to_string(z) + ")"; };
        const float hx = readFloat(rdram, f + kHips), hz = readFloat(rdram, f + kHips + 8u);
        const uint32_t up = opponentOnRoof(rdram, f);
        const bool standing = state == kStanding;
        const uint32_t target = Ps2FastRead32(rdram, f + kTarget);
        if (vendetta_cell::onRoof(rdram, f))
        {
            c.follow = -1.0f;
            if (c.climb == kFollowUp || c.climb == kClimbAlone || c.climb == kClimbOver)
                c.climb = kNoClimb;
            if (up)
            {
                // an opponent up here: the game's own thinker fights
                c.hadCompany = true, c.roofWait = 0.0f, c.roofWaitLimit = -1.0f, c.over = false;
                if (c.climb == kClimbDown)
                    c.climb = kNoClimb, say("stays on the roof: an opponent is up here");
                // an opponent balancing at an edge: walk to it (round a hole) and a hard strike (the game's 9): knocked off
                if (standing && vendetta_cell::balancing(rdram, up))
                {
                    const float ux = readFloat(rdram, up + kHips), uz = readFloat(rdram, up + kHips + 8u);
                    const float dx = ux - hx, dz = uz - hz;
                    if (!c.hitOff && dx * dx + dz * dz > kHitOffReach * kHitOffReach)
                    {
                        float wx = 0.0f, wz = 0.0f;
                        const bool round = vendetta_cell::holeDetour(hx, hz, ux, uz, kHoleWay, wx, wz);
                        own(walkToward(rdram, f, round ? wx - hx : dx, round ? wz - hz : dz, std::hypot(round ? wx - hx : dx, round ? wz - hz : dz)), 0u);
                        if (c.told != 23)
                            say("goes to knock player " + std::to_string(indexOf(up)) + " off the edge"), c.told = 23;
                        return true;
                    }
                    if (!c.hitOff)
                    {
                        c.hitOff = true, c.on = false, c.told = -1;
                        Ps2FastWrite32(rdram, f + kTarget, up);
                        startAction(rdram, brain, f, 9u);
                        say("strikes at player " + std::to_string(indexOf(up)) + " balancing at the edge");
                        return true;
                    }
                }
                else
                    c.hitOff = false;
                // the hole between them: round it first (the thinker would walk straight into its rim)
                float wx = 0.0f, wz = 0.0f;
                if (standing && vendetta_cell::holeDetour(hx, hz, readFloat(rdram, up + kHips),
                                                          readFloat(rdram, up + kHips + 8u), kHoleWay, wx, wz))
                {
                    if (c.told != 22)
                        say("walks round the hole toward player " + std::to_string(indexOf(up)) + ", by " + place(wx, wz)),
                            c.told = 22;
                    own(walkToward(rdram, f, wx - hx, wz - hz, std::hypot(wx - hx, wz - hz)), 0u);
                    return true;
                }
                // (our action 16 may be left from the walk to the wall: the climb's state took over from it)
                if (c.on || Ps2FastRead32(rdram, brain + kAction) == kOwnAction)
                {
                    if (Ps2FastRead32(rdram, brain + kAction) == kOwnAction)
                        startAction(rdram, brain, f, 0u);
                    c.on = false, c.told = -1;
                    say("fights on the roof (the game's own)");
                }
                return true;
            }
            if (!standing)
                return true; // knocked about: the game's states
            if (opponentGoingUp(rdram, f))
            {
                // one climbing up to it: it waits (safe until it has stood up)
                c.roofWait = 0.0f;
                if (c.told != 20)
                    say("waits on the roof for the climber"), c.told = 20;
                own(0u, 0u);
                return true;
            }
            if (c.climb != kClimbDown)
            {
                if (c.roofWaitLimit < 0.0f)
                {
                    // climbed over to get by a cut in the strip: by cell.json's chance it stays a while (as one alone),
                    // else straight on down the far side
                    const bool overGoesOn = c.over && !c.hadCompany && !roll(n.cpuOverStay);
                    c.roofWaitLimit = c.hadCompany || overGoesOn ? pictureSeconds(n.cpuAfter, false) : pictureSeconds(n.cpuAlone, true);
                    c.roofWait = 0.0f;
                    say(std::string("on the roof with nobody up here: waits ") + std::to_string(c.roofWaitLimit / 60.0f) +
                        " s" + (c.hadCompany ? " (its opponent went down)" : overGoesOn ? " (climbed over: on down the far side)"
                                                                         : c.over ? " (climbed over: stays a while)" : " (alone)"));
                    c.over = false;
                }
                c.roofWait += step;
                if (c.roofWait < c.roofWaitLimit)
                {
                    own(0u, 0u);
                    return true;
                }
                // down, from the edge nearest its opponent
                float px = hx, pz = hz;
                if (target && indexOf(target) >= 0)
                    px = readFloat(rdram, target + kHips), pz = readFloat(rdram, target + kHips + 8u);
                // its opponent inside the cell, the edge nearest it over a part of the strip the door isn't on (six
                // sides: the back half): the edge nearest the door's outside instead, the way back in
                float doorX = 0.0f, doorZ = 0.0f;
                if (target && indexOf(target) >= 0 && vendetta_cell::fighterSide(rdram, target) == 0 &&
                    vendetta_cell::doorOutside(doorX, doorZ) && vendetta_cell::roofEdgePlace(px, pz, c.gx, c.gz, c.nx, c.nz) &&
                    !vendetta_cell::stripJoined(c.gx, c.gz, doorX, doorZ))
                    px = doorX, pz = doorZ;
                if (!vendetta_cell::roofEdgePlace(px, pz, c.gx, c.gz, c.nx, c.nz))
                {
                    own(0u, 0u);
                    return true;
                }
                // its opponent inside the cell (or none) and a hole open in the roof: down through the hole instead
                // when its rim is nearer than the edge (the hole lands it in the ring; the edge on the strip outside)
                float hgx = 0.0f, hgz = 0.0f, hnx = 0.0f, hnz = 0.0f;
                const bool inside = !target || indexOf(target) < 0 || vendetta_cell::fighterSide(rdram, target) == 0;
                c.throughHole = inside && vendetta_cell::holeClimbPlace(hx, hz, hgx, hgz, hnx, hnz) &&
                                (hgx - hx) * (hgx - hx) + (hgz - hz) * (hgz - hz) <
                                    (c.gx - hx) * (c.gx - hx) + (c.gz - hz) * (c.gz - hz);
                if (c.throughHole)
                    c.gx = hgx, c.gz = hgz, c.nx = hnx, c.nz = hnz;
                c.climb = kClimbDown, c.climbPictures = 0.0f;
                say(std::string(c.throughHole ? "goes to climb down through the hole at " : "goes to climb down off the roof at ") +
                    place(c.gx, c.gz));
            }
            c.climbPictures += step;
            if (c.climbPictures > 600.0f)
            {
                c.climb = kNoClimb, c.roofWaitLimit = -1.0f;
                say("couldn't climb down in time: waits again");
                own(0u, 0u);
                return true;
            }
            float dx = c.gx - hx, dz = c.gz - hz;
            float wx = 0.0f, wz = 0.0f;
            if (!c.throughHole && vendetta_cell::holeDetour(hx, hz, c.gx, c.gz, kHoleWay, wx, wz))
                dx = wx - hx, dz = wz - hz; // round the hole first
            if (dx * dx + dz * dz > 2.0f * 2.0f || (dx != c.gx - hx || dz != c.gz - hz))
                own(walkToward(rdram, f, dx, dz, std::hypot(dx, dz)), 0u);
            else
                own(bitsToward(c.nx, c.nz), std::fmod(c.climbPictures, 8.0f) < step ? kTriangle : 0u); // out through the edge
            return true;
        }
        // on the floor (or knocked about there)
        c.hadCompany = false, c.roofWait = 0.0f, c.roofWaitLimit = -1.0f;
        if (standing && c.climb != kClimbOver)
            c.over = false;
        if (c.climb == kClimbDown)
        {
            // down from the roof (the edge or a hole): it fights a while before its own climbs' chances (the rolls below
            // come once sinceClimbRoll reaches a second's pictures)
            c.climb = kNoClimb, c.sinceClimbRoll = 60.0f - pictureSeconds(n.cpuDownWait, false);
            say("down from the roof: no climb by itself for " + std::to_string(n.cpuDownWait) + " s");
        }
        if (!up)
        {
            c.follow = -1.0f;
            if (c.climb == kFollowUp)
                c.climb = kNoClimb, say("stops going to climb: nobody on the roof now");
        }
        // climbing too while an opponent climbs: on up after it once it is on the roof; it off the wall below, no more
        if (c.climb == kClimbToo)
        {
            if (up)
                c.climb = kFollowUp, say("goes on up: player " + std::to_string(indexOf(up)) + " is on the roof");
            else if (!opponentGoingUp(rdram, f))
                c.climb = kNoClimb, say("stops going to climb: its opponent came off the wall");
        }
        const bool onFloor = standing && (Ps2FastRead16(rdram, f + kPlace) & kOnFloor);
        // the place to climb from: the nearest to it on the strip, or from inside the nearest to the door's outside (its
        // way out)
        float fromX = hx, fromZ = hz;
        if (vendetta_cell::fighterSide(rdram, f) == 0)
            vendetta_cell::doorOutside(fromX, fromZ);
        if (up && c.climb == kNoClimb && onFloor)
        {
            if (c.follow < 0.0f)
                c.follow = pictureSeconds(n.cpuFollow, true);
            c.follow -= step;
            if (c.follow <= 0.0f && vendetta_cell::climbPlace(fromX, fromZ, c.gx, c.gz, c.nx, c.nz))
            {
                c.climb = kFollowUp, c.climbPictures = 0.0f, c.climbTurn = 0, c.climbLeg = 0;
                say("goes to climb up after player " + std::to_string(indexOf(up)) + ", from " + place(c.gx, c.gz));
            }
        }
        // by itself now and then: standing on the strip outside
        c.sinceClimbRoll += step;
        if (!up && c.climb == kNoClimb && onFloor && vendetta_cell::fighterSide(rdram, f) == 1 && c.sinceClimbRoll >= 60.0f)
        {
            c.sinceClimbRoll = 0.0f;
            const char *why = "";
            const float p = cellClimbChance(rdram, f, brain, c, why);
            if (p > 0.0f && roll(p) && vendetta_cell::climbPlace(hx, hz, c.gx, c.gz, c.nx, c.nz))
            {
                c.climb = kClimbAlone, c.climbPictures = 0.0f, c.climbTurn = 0, c.climbLeg = 0;
                say(std::string("goes to climb the cell by itself (") + why + "), from " + place(c.gx, c.gz));
            }
        }
        // by itself now and then from inside the cell (in the ring or on the floor inside), every battle type: out of the
        // ring, out by the door (broken if shut), to the wall nearest the door's outside, and up (the user, 2026-12-07:
        // "cpu in all matches to attempt to break the door and climb the cell, but not all the time")
        if (!up && c.climb == kNoClimb && standing && vendetta_cell::fighterSide(rdram, f) == 0 && c.sinceClimbRoll >= 60.0f)
        {
            c.sinceClimbRoll = 0.0f;
            const char *why = "";
            const float p = cellClimbChance(rdram, f, brain, c, why, true);
            if (p > 0.0f && roll(p) && vendetta_cell::climbPlace(fromX, fromZ, c.gx, c.gz, c.nx, c.nz))
            {
                c.climb = kClimbAlone, c.climbPictures = 0.0f, c.climbTurn = 0, c.climbLeg = 0;
                if (c.on && Ps2FastRead32(rdram, brain + kAction) == kOwnAction)
                    c.on = false; // this plan's walk takes our action over
                say(std::string("goes out to climb the cell by itself (") + why + "), from " + place(c.gx, c.gz));
            }
        }
        if (c.climb == kClimbOver && up)
            c.climb = kFollowUp, say("goes on up: player " + std::to_string(indexOf(up)) + " is on the roof");
        if (c.climb == kClimbOver && onFloor && target && indexOf(target) >= 0)
        {
            // its opponent come round to a place it can walk to: no need to climb over
            float gx = readFloat(rdram, target + kHips), gz = readFloat(rdram, target + kHips + 8u), tx, tz;
            int turn = 0, leg = 0;
            if (vendetta_cell::cpuWay(rdram, f, gx, gz, vendetta_cell::fighterSide(rdram, target), turn, leg, tx, tz) !=
                vendetta_cell::CpuWay::Over)
            {
                c.climb = kNoClimb;
                say("stops going to climb over: it can walk to player " + std::to_string(indexOf(target)) + " now");
                return false;
            }
        }
        if (c.climb != kFollowUp && c.climb != kClimbAlone && c.climb != kClimbToo && c.climb != kClimbOver)
            return false;
        // a climb of its own: a hit or a grab only pauses it (the game's states; its time to the wall not counted), back on
        // its feet it goes on (the user, 2026-12-07: with four fighters a hit ended every one before the wall)
        if (c.climb == kClimbAlone && !standing && state != kOutOfRing)
        {
            if (!c.paused)
                c.paused = true, say("hit or grabbed on its way to climb (state " + std::to_string(state) + "): goes on after");
            return false;
        }
        c.paused = false;
        // in the ring: out first, through the ropes toward the door's outside (the way to the wall): the stick toward it,
        // at a rope triangle (state 2's FUN_0013c1b8: state 14), held so state 14 steps on down to the floor (0x123354)
        if (c.climb == kClimbAlone && (Ps2FastRead16(rdram, f + kPlace) & kInRing))
        {
            c.climbPictures += step;
            if (c.climbPictures > 900.0f)
            {
                c.climb = kNoClimb;
                say("couldn't get out of the ring in time");
                return false;
            }
            if (standing)
            {
                const bool atRope = Ps2FastRead32(rdram, f + 0x7A0u) != 0u; // the wall it touches (a rope)
                c.pictures += step;
                // to the ropes: a walk of ours facing its target near it (forward or backward, walkTurn); at the rope
                // the stick straight
                const float rx = fromX - hx, rz = fromZ - hz;
                g_walk[index].face = true;
                own((atRope ? bitsToward(rx, rz) : walkToward(rdram, f, rx, rz, std::hypot(rx, rz))) | (atRope ? kTriangle : 0u),
                    atRope && std::fmod(c.pictures, 8.0f) < step ? kTriangle : 0u);
            }
            else
                own(state == kOutOfRing ? kTriangle : 0u, 0u); // getting out: triangle held, down to the floor
            return true;
        }
        if (!onFloor)
            return false; // knocked about: the game's states (the plan kept)
        float tx = 0.0f, tz = 0.0f;
        const vendetta_cell::CpuWay way = vendetta_cell::cpuWay(rdram, f, c.gx, c.gz, 1, c.climbTurn, c.climbLeg, tx, tz);
        if (way == vendetta_cell::CpuWay::Walk)
            c.climbPictures += step; // (breaking the door or waiting at it: not counted)
        bool stop = c.climbPictures > 900.0f;
        if (c.climb == kClimbAlone)
            for (uint32_t j = 0; j < 4u && !stop; ++j)
            {
                const uint32_t o = fighterAt(j);
                if (!opponents(rdram, f, o) || static_cast<int32_t>(Ps2FastRead32(rdram, o + kPlayer)) == -1 || !fighting(rdram, o))
                    continue;
                const uint32_t s = Ps2FastRead32(rdram, o + kState);
                const float dx = readFloat(rdram, o + kHips) - hx, dz = readFloat(rdram, o + kHips + 8u) - hz;
                (void)s, (void)dx, (void)dz;
                if (vendetta_cage::climbing(rdram, o))
                    stop = true; // someone else on the wall: following, shaking or climbing too take over
            }
        if (stop)
        {
            c.climb = kNoClimb;
            say(c.climbPictures > 900.0f ? "couldn't reach the wall in time" : "stops going to climb: an opponent on the wall");
            return false;
        }
        const float dgx = c.gx - hx, dgz = c.gz - hz;
        c.pictures += step;
        const bool pressNow = std::fmod(c.pictures, 8.0f) < step;
        if (way == vendetta_cell::CpuWay::BreakDoor)
            own(walkToward(rdram, f, tx - hx, tz - hz, 0.0f), pressNow ? kCross : 0u); // into the door (facing it), cross
        else if (way == vendetta_cell::CpuWay::Wait || way == vendetta_cell::CpuWay::Over)
            own(0u, 0u);
        else if (float top = 0.0f; tx == c.gx && tz == c.gz && dgx * dgx + dgz * dgz < 2.5f * 2.5f &&
                                   !vendetta_cell::overDoor(hx, hz, top))
            own(walkToward(rdram, f, -c.nx, -c.nz, 0.0f), pressNow ? kTriangle : 0u); // at the wall: into it (facing it), triangle
        // (near its place but still beside the door, where the climb counts as over the door and is refused: walked on to
        // the place first; seen 2026-12-13, 2.8 from the post with the place at 5: 3 s of triangles until a sway took it
        // past 3)
        else
            own(floorWalk(rdram, f, hx, hz, tx, tz), 0u);
        return true;
    }

    // an opponent shaking the cell's door on this computer's side of the wall (nothing between them): after a moment,
    // close by on the floor, the game's own actions at it (10 / 11 a grab, 9 a hard strike); not close, its own choice
    // once a shake: to the door (45 out of the ring after it; on the floor our walk, then the grab or strike) or wait
    bool cellDoorPlan(uint8_t *rdram, uint32_t index, uint32_t f, uint32_t brain, CellCpu &c, float step, uint32_t state)
    {
        uint32_t shaker = 0;
        float best = 1e30f;
        const float x = readFloat(rdram, f + kHips), z = readFloat(rdram, f + kHips + 8u);
        for (uint32_t j = 0; j < 4u; ++j)
        {
            const uint32_t o = fighterAt(j);
            if (!opponents(rdram, f, o) || static_cast<int32_t>(Ps2FastRead32(rdram, o + kPlayer)) == -1 ||
                !vendetta_cell::shakingDoor(rdram, o) || vendetta_cell::fighterSide(rdram, o) != vendetta_cell::fighterSide(rdram, f) ||
                vendetta_cell::wayBlocked(rdram, f, o))
                continue;
            const float dx = readFloat(rdram, o + kHips) - x, dz = readFloat(rdram, o + kHips + 8u) - z;
            if (dx * dx + dz * dz < best)
                best = dx * dx + dz * dz, shaker = o;
        }
        const uint32_t action = Ps2FastRead32(rdram, brain + kAction);
        if (!shaker || c.on || vendetta_cell::onRoof(rdram, f))
        {
            if (c.doorGoing && action == kOwnAction)
                startAction(rdram, brain, f, 0u);
            c.doorWatch = 0.0f, c.doorWait = -1.0f, c.doorGoing = false, c.doorChoice = -1;
            return false;
        }
        constexpr float kDoorClose = 9.0f; // from here the game's grab or strike (each walks the last of the way in)
        auto goAt = [&](const char *how) {
            const uint32_t n = best < 7.0f * 7.0f ? (roll(0.5f) ? 9u : 11u) : (roll(0.5f) ? 10u : 11u);
            Ps2FastWrite32(rdram, f + kTarget, shaker);
            startAction(rdram, brain, f, n);
            c.doorGoing = false;
            std::cerr << "[cell] cpu: player " << index << " goes at player " << indexOf(shaker) << " shaking the door (action "
                      << n << ", " << how << ")" << std::endl;
        };
        if (c.doorGoing)
        {
            if (action != kOwnAction)
                c.doorGoing = false; // something of the game's took over (a hit): the watch goes on below
            else if (state != kStanding)
                return true; // knocked about: the game's states, the walk kept
            else if (best < kDoorClose * kDoorClose)
            {
                goAt("there");
                return true;
            }
            else
            {
                Ps2FastWrite32(rdram, brain + kHeldOut,
                               floorWalk(rdram, f, x, z, readFloat(rdram, shaker + kHips), readFloat(rdram, shaker + kHips + 8u)));
                Ps2FastWrite32(rdram, brain + kPressedOut, 0u);
                return true;
            }
        }
        if (c.doorWait < 0.0f)
            c.doorWait = pictureSeconds(vendetta_cell::numbers().cpuDoor, true), c.doorWatch = 0.0f;
        c.doorWatch += step;
        // only from the game's idle ones (the thinker, circling, walking, backing off, waiting, taunting): a grab or a
        // strike under way, or going out after it, runs on
        const bool idle = action == 0u || action == 1u || action == 2u || action == 3u || action == 4u || action == 5u ||
                          action == 6u || action == 15u;
        if (c.doorWatch < c.doorWait || state != kStanding || !idle)
            return false;
        const uint16_t place = Ps2FastRead16(rdram, f + kPlace);
        if (!(place & kInRing) && best < kDoorClose * kDoorClose)
        {
            goAt("close by");
            return true;
        }
        if (c.doorChoice < 0)
        {
            c.doorChoice = roll(vendetta_cell::numbers().cpuDoorGo) ? 1 : 0;
            std::cerr << "[cell] cpu: player " << index << " (" << ((place & kInRing) ? "in the ring" : "on the floor")
                      << ", " << std::sqrt(best) << " from player " << indexOf(shaker) << " shaking the door) "
                      << (c.doorChoice ? "goes to the door" : "waits") << std::endl;
        }
        if (c.doorChoice == 0)
            return false; // waits: the game's own thinker
        if (place & kInRing)
        {
            Ps2FastWrite32(rdram, f + kTarget, shaker);
            startAction(rdram, brain, f, 45u);
            std::cerr << "[cell] cpu: player " << index << " goes out of the ring after player " << indexOf(shaker)
                      << " shaking the door (after " << c.doorWatch / 60.0f << " s)" << std::endl;
        }
        else
        {
            Ps2FastWrite32(rdram, f + kTarget, shaker);
            startAction(rdram, brain, f, kOwnAction);
            c.doorGoing = true;
            std::cerr << "[cell] cpu: player " << index << " walks over to player " << indexOf(shaker)
                      << " shaking the door (after " << c.doorWatch / 60.0f << " s)" << std::endl;
        }
        return true;
    }

    void cellPicture(uint8_t *rdram, uint32_t index)
    {
        const uint32_t f = fighterAt(index), brain = kBrains + kBrainBytes * index;
        CellCpu &c = g_cellCpu[index];
        auto giveBack = [&](const char *why) {
            if (c.on && Ps2FastRead32(rdram, brain + kAction) == kOwnAction)
                startAction(rdram, brain, f, 0u);
            if (c.on && cellLog())
                std::cerr << "[cell] cpu: player " << index << " back to the game's own (" << why << ")" << std::endl;
            c.on = false, c.turn = 0, c.leg = 0, c.told = -1;
        };
        if (!(Ps2FastRead8(rdram, f + kPlay) & kComputer) || static_cast<int32_t>(Ps2FastRead32(rdram, f + kPlayer)) == -1 ||
            vendetta_testmatch_dummy(index))
            return;
        const uint32_t state = Ps2FastRead32(rdram, f + kState);
        if (state == kCageState)
        {
            // shaking the door or a climber: those states press for a computer; its brain nothing
            Ps2FastWrite32(rdram, brain + kHeldOut, 0u);
            Ps2FastWrite32(rdram, brain + kPressedOut, 0u);
            c.shaking = false;
            if (vendetta_cage::climbing(rdram, f) && c.climb != kNoClimb)
            {
                // on the wall: the climb's state makes its inputs from here
                if (c.climb == kFollowUp || c.climb == kClimbToo)
                    c.hadCompany = true;
                c.over = c.climb == kClimbOver;
                c.climb = kNoClimb, c.on = false;
            }
            return;
        }
        if (Ps2FastRead16(rdram, kMatchFlags) & kDecided)
            return giveBack("the match is decided");
        const float step = readFloat(rdram, kMatchStep);
        c.sinceShakeRoll += step;
        c.fight += step;
        if (cellRoofPlan(rdram, index, f, brain, c, step, state))
            return;
        if (!c.on && !c.doorGoing && Ps2FastRead32(rdram, brain + kAction) == kOwnAction)
            startAction(rdram, brain, f, 0u); // left from a climb (its state took over from our walk): the game's own again
        if (cellDoorPlan(rdram, index, f, brain, c, step, state))
            return;
        // an opponent on the cell's wall: the shake, by the cage's chances (a roll a second, the watch's most)
        float cx = 0.0f, cz = 0.0f, cnx = 0.0f, cnz = 1.0f;
        bool canShake = false;
        const uint32_t climber = cellClimberOf(rdram, f, cx, cz, cnx, cnz, canShake);
        const uint32_t level = std::min(Ps2FastRead32(rdram, brain + kLevel), 2u);
        if (c.climb == kClimbToo || c.climb == kClimbOver)
            return; // knocked about on its way to climb: the game's states, the plan kept
        if (climber && canShake && !c.shaking)
        {
            if (c.watchLimit < 0.0f)
            {
                const float most = std::max(num().watchMost, 0.0f) * 60.0f * (3.0f - static_cast<float>(level)) / 3.0f;
                c.watchLimit = std::uniform_real_distribution<float>(0.5f, 1.0f)(g_random) * most;
                c.watching = 0.0f;
            }
            c.watching += step;
            bool go = c.watching >= c.watchLimit;
            if (!go && c.sinceShakeRoll >= 60.0f)
            {
                c.sinceShakeRoll = 0.0f;
                const float skill = std::clamp(readFloat(rdram, brain + kSkill), 0.0f, 1.0f);
                go = roll((skill * 0.7f + 0.5f) * num().shake * (level == 0u ? 0.35f : 1.0f));
            }
            if (go && c.climbChoice != climber)
            {
                // once a climb: shake it off, or climb too from the wall nearest itself
                c.climbChoice = climber;
                float fromX = readFloat(rdram, f + kHips), fromZ = readFloat(rdram, f + kHips + 8u);
                if (vendetta_cell::fighterSide(rdram, f) == 0)
                    vendetta_cell::doorOutside(fromX, fromZ);
                if (opponentGoingUp(rdram, f) && roll(vendetta_cell::numbers().cpuClimbToo) &&
                    vendetta_cell::climbPlace(fromX, fromZ, c.gx, c.gz, c.nx, c.nz))
                {
                    c.climb = kClimbToo, c.climbPictures = 0.0f, c.climbTurn = 0, c.climbLeg = 0;
                    if (c.on && Ps2FastRead32(rdram, brain + kAction) == kOwnAction)
                        c.on = false; // the roof plan's walk takes our action over
                    std::cerr << "[cell] cpu: player " << index << " climbs the cell too, player " << indexOf(climber)
                              << " climbing (watched " << c.watching / 60.0f << " s), from (" << c.gx << ", " << c.gz << ")"
                              << std::endl;
                    c.watching = 0.0f, c.watchLimit = -1.0f;
                    return;
                }
                std::cerr << "[cell] cpu: player " << index << " chooses to shake player " << indexOf(climber) << " off"
                          << std::endl;
            }
            if (go)
            {
                c.shaking = true, c.climber = climber, c.turn = 0, c.leg = 0;
                Ps2FastWrite32(rdram, f + kTarget, climber);
                std::cerr << "[cell] cpu: player " << index << " goes to shake player " << indexOf(climber)
                          << " off the cell (watched " << c.watching / 60.0f << " s)" << std::endl;
            }
        }
        if (!climber || !canShake)
            c.watching = 0.0f, c.watchLimit = -1.0f;
        if (!climber)
            c.climbChoice = 0; // the next climb a new choice
        if (c.shaking && (climber != c.climber || !canShake))
        {
            c.shaking = false;
            if (cellLog())
                std::cerr << "[cell] cpu: player " << index << " stops going to shake (the climber off the wall or out of reach)"
                          << std::endl;
        }
        // where it is going: below a climber to shake it, or to wait (one on the wall it can't shake, its opponent);
        // else its opponent, when the cell's wall is between them
        const uint32_t target = Ps2FastRead32(rdram, f + kTarget);
        float gx = 0.0f, gz = 0.0f;
        int gside = -1;
        bool waitThere = false, shakeThere = false;
        if (c.shaking)
        {
            belowClimber(cx, cz, cnx, cnz, gx, gz);
            gside = 1, shakeThere = true;
        }
        else if (climber && (climber == target || !target))
        {
            belowClimber(cx, cz, cnx, cnz, gx, gz);
            gside = 1, waitThere = true;
        }
        else if (target && indexOf(target) >= 0 && fighting(rdram, target))
        {
            gx = readFloat(rdram, target + kHips), gz = readFloat(rdram, target + kHips + 8u);
            gside = vendetta_cell::fighterSide(rdram, target);
        }
        const bool across = gside >= 0 && !shakeThere && !waitThere && vendetta_cell::wayBlocked(rdram, f, target);
        c.clear = across || shakeThere || waitThere ? 0.0f : c.clear + step;
        const bool standing = state == kStanding && (Ps2FastRead16(rdram, f + kPlace) & kOnFloor);
        if (!standing || gside < 0 || (!c.on && !across && !shakeThere && !waitThere) ||
            (c.on && c.clear >= kCellClearPictures))
        {
            if (c.on && (!standing || c.clear >= kCellClearPictures))
                giveBack(!standing ? "not standing on the floor" : "nothing between it and its opponent");
            return;
        }
        if (!c.on || Ps2FastRead32(rdram, brain + kAction) != kOwnAction)
        {
            startAction(rdram, brain, f, kOwnAction);
            c.on = true, c.pictures = 0.0f;
        }
        c.pictures += step;
        float tx = 0.0f, tz = 0.0f;
        vendetta_cell::CpuWay way = vendetta_cell::cpuWay(rdram, f, gx, gz, gside, c.turn, c.leg, tx, tz);
        const float x = readFloat(rdram, f + kHips), z = readFloat(rdram, f + kHips + 8u);
        if (way == vendetta_cell::CpuWay::Over)
        {
            // no walk reaches it (the strip cut: six sides, the other half): after its opponent, over the cell's roof,
            // from the wall nearest itself (the user, 2026-12-08: "if they go to go in that area, let them climb up");
            // below a climber it can't reach, it waits
            if (!shakeThere && !waitThere && vendetta_cell::climbPlace(x, z, c.gx, c.gz, c.nx, c.nz))
            {
                c.climb = kClimbOver, c.climbPictures = 0.0f, c.climbTurn = 0, c.climbLeg = 0, c.on = false;
                std::cerr << "[cell] cpu: player " << index << " climbs over the cell: no walk on the strip reaches "
                          << (gside == 0 ? "the door" : "player " + std::to_string(indexOf(target))) << ", from (" << c.gx
                          << ", " << c.gz << ")" << std::endl;
                return;
            }
            way = vendetta_cell::CpuWay::Wait;
        }
        const float dgx = gx - x, dgz = gz - z;
        const bool arrived = way == vendetta_cell::CpuWay::Walk && tx == gx && tz == gz && dgx * dgx + dgz * dgz < 2.5f * 2.5f;
        uint32_t held = 0, pressed = 0;
        int told = static_cast<int>(way);
        if (way == vendetta_cell::CpuWay::BreakDoor || (arrived && shakeThere))
        {
            // (into the door or the wall: a walk of ours, facing it, not backward into it)
            held = way == vendetta_cell::CpuWay::BreakDoor ? walkToward(rdram, f, tx - x, tz - z, 0.0f) : walkToward(rdram, f, -cnx, -cnz, 0.0f);
            if (std::fmod(c.pictures, 8.0f) < step)
                pressed = kCross;
            told = way == vendetta_cell::CpuWay::BreakDoor ? 10 : 11;
        }
        else if (way == vendetta_cell::CpuWay::Walk && !arrived)
            held = floorWalk(rdram, f, x, z, tx, tz);
        else
            told = 12; // waiting (shut out, or below one it can't shake)
        Ps2FastWrite32(rdram, brain + kHeldOut, held);
        Ps2FastWrite32(rdram, brain + kPressedOut, pressed);
        if (cellLog() && (told != c.told || std::fmod(c.pictures, 120.0f) < step))
        {
            static const char *const names[] = {"walking", "breaking the door", "waiting"};
            std::cerr << "[cell] cpu: player " << index << " "
                      << (told == 10 ? "breaking the door" : told == 11 ? "shaking the climber's wall" : told == 12 ? "waiting" : names[static_cast<int>(way)])
                      << " at " << x << " " << z << " toward " << tx << " " << tz << " (goal " << gx << " " << gz
                      << (shakeThere ? ", to shake" : waitThere ? ", below a climber" : across ? ", its opponent across the wall" : "")
                      << ")" << std::endl;
            c.told = told;
        }
    }

    void padOutHook(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        const uint32_t index = getRegU32(ctx, 4);
        if (index < 4u && vendetta_cell::cellMatch(rdram))
        {
            g_walk[index].used = false, g_walk[index].face = false;
            cellPicture(rdram, index);
            walkTurn(rdram, index);
        }
        if (index < 4u && cageMatch(rdram))
        {
            const uint32_t f = fighterAt(index), brain = kBrains + kBrainBytes * index, o = Ps2FastRead32(rdram, f + kTarget);
            if (Ps2FastRead32(rdram, f + kState) != kLockUp)
                g_whipChoice[index] = 0;
            else if (indexOf(o) >= 0 && ((Ps2FastRead32(rdram, brain + kHeldOut) | Ps2FastRead32(rdram, brain + kPressedOut)) & kCircle) &&
                     !(Ps2FastRead16(rdram, f + kGrapple) & kFromBehind) && (Ps2FastRead16(rdram, f + kPlace) & kInRing) &&
                     (Ps2FastRead16(rdram, o + kPlace) & kInRing) && vendetta_cage::throwsReady())
            {
                if (g_whipChoice[index] == 0)
                {
                    g_whipChoice[index] = roll(num().whipThrow) ? 2 : 1;
                    if (g_whipChoice[index] == 2)
                    {
                        // the side the opponent stands nearest
                        float nx = 0.0f, nz = 1.0f, half = 0.0f;
                        nearestSide(rdram, o, readFloat(rdram, o + kX), readFloat(rdram, o + kZ), nx, nz, half);
                        g_throwWay[index] = wayToward(nx, nz);
                        static const bool log = []() { const char *v = std::getenv("VENDETTA_CAGECLIMBLOG"); return v && v[0] >= '1'; }();
                        if (log)
                            std::cerr << "[cage] computer: player " << (Ps2FastRead32(rdram, f + kPlayer) & 3u)
                                      << " makes its whip a throw into the cage (the side " << nx << " " << nz << ", the stick "
                                      << g_throwWay[index] << ")" << std::endl;
                    }
                }
                if (g_whipChoice[index] == 2)
                    for (uint32_t word : {brain + kHeldOut, brain + kPressedOut})
                    {
                        const uint32_t v = Ps2FastRead32(rdram, word);
                        if (v & kCircle)
                            Ps2FastWrite32(rdram, word, (v & ~(kCircle | 0xFu)) | kTriangle | g_throwWay[index]);
                    }
            }
        }
        g_padOut(rdram, ctx, runtime);
    }

    void install(PS2Runtime &runtime)
    {
        g_startAction = runtime.lookupFunction(kStartAction);
        g_thinker = runtime.lookupFunction(kThinker);
        if (!g_startAction || !g_thinker || !runtime.lookupFunction(kAction16))
        {
            std::cerr << "[cage] the computer's routines weren't found: the computer plays a cage match as a normal one"
                      << std::endl;
            return;
        }
        runtime.replaceFunction(kStartAction, startHook);
        runtime.replaceFunction(kThinker, thinkerHook);
        runtime.replaceFunction(kAction16, ownAction);
        g_padOut = runtime.lookupFunction(kPadOut);
        if (g_padOut)
            runtime.replaceFunction(kPadOut, padOutHook);
        g_walkRoutine = runtime.lookupFunction(kWalkRoutine);
        if (g_walkRoutine)
            runtime.replaceFunction(kWalkRoutine, walkHook);
    }
}

void vendetta_cage::cpuMatchStarting()
{
    using namespace vendetta_cage_cpu;
    for (Cpu &c : g_cpu)
        c = Cpu();
    for (CellCpu &c : g_cellCpu)
        c = CellCpu();
    g_fight = 0.0f;
}

// once a picture (from the leave's per-picture step): the climb's clock for each computer standing in the ring
void vendetta_cage::cpuEveryPicture(uint8_t *rdram)
{
    using namespace vendetta_cage_cpu;
    if (!cageMatch(rdram) || (Ps2FastRead16(rdram, kMatchFlags) & kDecided))
        return;
    const float step = readFloat(rdram, kMatchStep);
    g_fight += step;
    for (uint32_t i = 0; i < 4u; ++i)
    {
        Cpu &c = g_cpu[i];
        c.sinceShakeRoll += step;
        c.sinceTried += step;
        const uint32_t f = fighterAt(i), brain = kBrains + kBrainBytes * i;
        if (c.mode != Mode::None && Ps2FastRead32(rdram, brain + kAction) != kOwnAction)
        {
            if (c.mode == Mode::Climb || c.mode == Mode::Shake)
                std::cerr << "[cage] cpu: player " << i << " stops: the game started its action "
                          << Ps2FastRead32(rdram, brain + kAction) << " (state " << Ps2FastRead32(rdram, f + kState) << ")"
                          << std::endl;
            c.mode = Mode::None; // the game started another action (knocked down, hit): ours is over
        }
        // the watch: standing in the ring, doing nothing of the cage's, with an opponent on the cage it could shake
        const bool computer = (Ps2FastRead8(rdram, f + kPlay) & kComputer) != 0u;
        const bool standing = Ps2FastRead32(rdram, f + kState) == kStanding && fighting(rdram, f) &&
                              (Ps2FastRead16(rdram, f + kPlace) & kInRing);
        if (computer && c.mode == Mode::None && standing && vendetta_cage_cpu::climberToShake(rdram, f))
        {
            if (c.watchLimit < 0.0f)
            {
                const uint32_t level = std::min(Ps2FastRead32(rdram, brain + kLevel), 2u);
                const float most = std::max(num().watchMost, 0.0f) * 60.0f * (3.0f - static_cast<float>(level)) / 3.0f;
                c.watchLimit = std::uniform_real_distribution<float>(0.5f, 1.0f)(g_random) * most;
                c.watching = 0.0f;
            }
            c.watching += step;
        }
        else if (!computer || c.mode != Mode::None || !vendetta_cage_cpu::climberToShake(rdram, f))
            c.watching = 0.0f, c.watchLimit = -1.0f; // (knocked about while watching: the watch goes on)
        if (!computer || c.mode != Mode::None || !standing || c.sinceTried < num().climbAgain)
            continue;
        c.sinceRoll += step;
        if (c.sinceRoll < 60.0f)
            continue;
        c.sinceRoll = 0.0f;
        const char *why = "";
        uint32_t diveAt = 0;
        const float p = climbChance(rdram, f, brain, why, diveAt);
        if (p > 0.0f && roll(p))
            c.climbNext = true, c.diveAt = diveAt;
    }
}

bool vendetta_cage::cpuMayClimb(uint8_t *rdram, uint32_t fighter)
{
    using namespace vendetta_cage_cpu;
    const int index = indexOf(fighter);
    if (index < 0 || !(Ps2FastRead8(rdram, fighter + kPlay) & kComputer))
        return true; // a player
    const uint32_t brain = kBrains + kBrainBytes * static_cast<uint32_t>(index);
    return Ps2FastRead32(rdram, brain + kAction) == kOwnAction && g_cpu[index].mode == Mode::Climb;
}

bool vendetta_cage::cellCpuMayClimb(uint8_t *rdram, uint32_t fighter)
{
    using namespace vendetta_cage_cpu;
    const int index = indexOf(fighter);
    if (index < 0 || !(Ps2FastRead8(rdram, fighter + kPlay) & kComputer))
        return true; // a player
    const int climb = g_cellCpu[index].climb;
    return vendetta_cell::onRoof(rdram, fighter) ? climb == kClimbDown
                                                 : (climb == kFollowUp || climb == kClimbAlone || climb == kClimbToo ||
                                                    climb == kClimbOver);
}

// a computer's taps, at the pace the game's own computer kicks out of a pin (action 25): a press every
// floor(1 / rate) + 1 pictures, rate = base skill x 0.1166667 + 0.2166667 (+ 0.05 at level 1)
bool vendetta_cage::cpuTap(uint8_t *rdram, uint32_t fighter, int32_t pictures)
{
    using namespace vendetta_cage_cpu;
    const int index = indexOf(fighter);
    if (index < 0)
        return pictures % 6 == 0;
    const uint32_t brain = kBrains + kBrainBytes * static_cast<uint32_t>(index);
    float rate = std::clamp(readFloat(rdram, brain + kBaseSkill), 0.0f, 1.0f) * 0.1166667f + 0.2166667f;
    if (Ps2FastRead32(rdram, brain + kLevel) == 1u)
        rate += 0.05f;
    const int32_t every = static_cast<int32_t>(std::floor(1.0f / rate)) + 1;
    return pictures % std::max(every, 1) == 0;
}

// a computer resting on the truss: how long it waits before its button, by its skill
float vendetta_cage::cpuRestPictures(uint8_t *rdram, uint32_t fighter)
{
    using namespace vendetta_cage_cpu;
    const int index = indexOf(fighter);
    if (index < 0)
        return 30.0f;
    const float skill = std::clamp(readFloat(rdram, kBrains + kBrainBytes * static_cast<uint32_t>(index) + kSkill), 0.0f, 1.0f);
    return 60.0f - 40.0f * skill;
}

void installVendettaCageCpu(PS2Runtime &runtime) { vendetta_cage_cpu::install(runtime); }
