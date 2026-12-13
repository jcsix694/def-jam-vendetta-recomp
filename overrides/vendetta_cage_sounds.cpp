// Def Jam Vendetta (USA, SLUS-20639) - the cage match: the cage's own recordings ("custom sounds" in cage.json), played on
// a frame of a cage clip the way the game's own sounds are.
// Copied into ps2xRuntime/src/runner/ by tools/sync_generated.py; edit this file in the repo's overrides/ folder.
//
// cage.json's "custom sounds" names each recording ({ "<NAME>": { "file": "sounds/<NAME>.wav", "volume": 1 } }); a
// clip's "sounds" list names one by "sound" (with "frame" and "first time only" as for the game's own). When cage.json
// is read (each cage match's load) each recording is read (any WAV the voice lines read: made mono, then 48 kHz) and
// numbered; a clip's entry naming one becomes the event 0x1000D with that number (vendetta_clipsounds.h kCustomSound),
// so the game's own sound machinery decides when it fires: the frame, each time round a loop, "first time only", the
// clip cut short. The event dispatcher FUN_001c3e18(player, event, play) leaves 0x1000D unhandled, and its caller
// FUN_001c44a0 then plays an unhandled event as one of the game's sounds by its id: so 0x1000D is answered here
// (handled, $v0 = 1), never passed on; with play = 1 the recording starts, with 0 (a clip changed before the frame) not.
// The recordings are mixed into the game's output (vendetta_mixer.h), several at once, each:
// - as loud as its volume times the game's own sound-effects level: the options' effects byte (0x240F84, 0 to 32) set
//   through FUN_001bfb10 ("SetMasterSfxVolume") into the effects group 0x1E31540 (+8 its level) from the table
//   0x1E31650 (33 levels, VOLUMES.TXT's GMASTERVOL: 0 to 31,774 in a straight line); the level now over the table's top,
//   so a recording plays as recorded at full effects (the default) and quieter in step with the game's own effects;
// - placed across the screen where its wrestler is (the hips, body point 1, projected with the last picture's camera
//   as the cage is: the screen's middle 2048, its half-width 256): full left at the left edge, both sides in the middle.
// Both taken when it starts. The pause as the game's own sounds: FUN_001c0650(1) (the pause) fades the game's sound
// levels to nothing in 250 ms and FUN_001c0650(0) (the resume) back in 250 ms, the sounds playing on unheard (the song
// isn't stopped either); so ours fade out and back the same, playing on.
// The cell's roof (Hell in a Cell; cell.json's "roof sounds", vendetta_cell::roofSounds): a clip's sound event of a
// fighter on the roof is answered here too, before the game's router FUN_001c44a0 queues it (it calls this dispatcher
// first, from 0x1C44D8, the event in its $s1; the floor it queues with is the clip owner's word 0x1E30F70 + p x 0x174
// + 0x18, remade every picture by FUN_001c5f08: 1 the mat in the ring, else the arena's concrete or dirt):
// - the footstep 0x09 and the stomp 0x05: the floor word set to the mat's (1) and the game's own queued as ever, the
//   roof's "on top of a step" / "on top of a stomp" recordings started with it; a step's recordings as loud as the
//   game's mat step at that value against its most common (400), the game's own curve;
// - the running step 0x1F: the game plays about 48 of 100 by a draw inside its sound engine, unseen from here, so the
//   draw is made here: drawn, the game's walking step 0x09 (the same takes and curve, always played) queued in its
//   place through a copy of the event (the router reads the id and value from $s1 after this call) with the roof's
//   step recordings; not drawn, neither;
// - with three or four fighters the router queues no steps at all, so none here either;
// - the impact on the floor 0x06, body on the mat 0x38, heavy fall 0x07: the game's not played (answered 1), the
//   roof's "in place of a slam" recordings started together; the heavy impact (0x06 value 3) twice, to the left at a
//   drawn pitch and to the right lower (3396), as the game plays its own (pan -8000 / +8000 in its engine; the share
//   of a side here, 8000 of 32768, is a reading, not measured);
// - each start a little higher or lower at random within the game's own spread for that sound (4096 = as recorded);
// - an event the game would drop (the first-time flag 0x10000000 with the fighter's restart count 0x1E34218[p] above
//   0) is left to the game.
// The clip owner's place decides (vendetta_cell::onRoof: from standing up on the roof until climbing off it): the
// roof, the wall and the floor are apart, so both fighters of a move are on the same level.
// The roof's panels that break: an impact on the floor (0x06) counts against a panel when its fighter is on the roof and
// receiving a move (state 38 a grapple's, 42 a running grab's, 18 a running attack's: the one doing it, 37 / 41, never),
// it is the last 0x06 of its clip (a move with several slams counts its last: the rest of the clip's events read from
// the entry the sound step keeps for the player at 0x1E30F60 + 4p: the name's 8 bytes, the count,
// the events {s16 frame, s16 words, id, words}), and its hips (+0x15C) are over one of the middle panels
// (vendetta_cage::cellPanelAt): the panel a stage on (vendetta_cell::damagePanel); broken, cell.json's "when a panel
// breaks" recordings with the slam's own. VENDETTA_CELLLOG=1: a line for each slam on the roof weighed.
// The cell's wall (cell.json's "wall sounds", vendetta_cell::wallSounds): the game plays a hit into a wall as the clip's
// impact on the floor 0x06 or heavy fall 0x07 (a whipped runner crashing into it, state 66: the heavy fall as its second
// clip starts; the edge whip's receiver thrown into the wall facing it, 65: at the hit), the same as into its barricade
// (the cell's faces copy the barricade's words). When the wall it hit is one of the cell's (vendetta_cell::hitCellWall:
// the wall it last touched), the game's is not played and the recordings named start together, as recorded. The crash's
// heavy fall comes about 0.4 s after the runner meets the wall (its second clip, 0x27CA, after 0x27CC turns it round on
// the wall), so for the crash the recordings start on the hit instead (vendetta_cage::cellWallCrash, from
// vendetta_cell.cpp as the crash starts) and the heavy fall is only kept silent.
// VENDETTA_CAGESOUNDLOG=1: each recording read, each one started (its level and place), the pause's fades, each roof
// and wall sound; =2 also every clip event the game runs (player, id, frame, play); =4 also every sound command the
// game queues (FUN_001c4db0: its caller and its 16 bytes).
#include "ps2_runtime.h"
#include "ps2_runtime_macros.h"
#include "vendetta_cage.h"
#include "vendetta_cage_file.h"
#include "vendetta_cell.h"
#include "vendetta_clipsounds.h"
#include "vendetta_mixer.h"
#include "vendetta_store.h"
#include "vendetta_voicelines.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <map>
#include <memory>
#include <mutex>
#include <random>
#include <string>
#include <vector>

namespace vendetta_cage_sounds
{
    constexpr uint32_t kDispatch = 0x1C3E18u; // FUN_001c3e18(player, event, play): a clip event's command or "a sound"
    constexpr uint32_t kPauseFade = 0x1C0650u; // FUN_001c0650(1 the pause, 0 the resume): the game's sound faded out / in
    // research (VENDETTA_CAGESOUNDLOG=3): the gate FUN_001c44a0 plays most sounds behind (0x29AAFC: WCommon2 loaded) and
    // the routines that load and unload the banks, logged with their callers
    constexpr uint32_t kSoundGate = 0x29AAFCu;
    constexpr uint32_t kWatched[] = {0x1C1B58u, 0x1C12B8u, 0x1C1C20u, 0x1C0968u}; // FUN_001c6178 (writes the gate) runs every tick
    constexpr uint32_t kRate = 48000u, kMostSeconds = 20u;
    constexpr uint32_t kEffectsGroup = 0x1E31540u; // + 8 the effects' level now
    constexpr uint32_t kEffectsTable = 0x1E31650u; // its 33 levels; the last the loudest
    constexpr uint32_t kFighters = 0x22FE08u, kFighterBytes = 0xCD8u, kHips = 0x15Cu;
    // the cell's roof: the router FUN_001c44a0 and what it reads
    constexpr uint32_t kRouterReturn = 0x1C44E0u; // after its call of the dispatcher
    constexpr uint32_t kAudioBlocks = 0x1E30F70u, kAudioBlockBytes = 0x174u, kFloorWord = 0x18u; // 1 the mat
    constexpr uint32_t kFighterCount = 0x29AB10u; // steps queued only below 3
    constexpr uint32_t kRestarts = 0x1E34218u;    // a fighter's restart count: a first-time event only at 0
    constexpr uint32_t kFirstTime = 0x10000000u;
    constexpr uint32_t kStep = 0x09u, kRunningStep = 0x1Fu, kStomp = 0x05u, kImpact = 0x06u, kHeavyFall = 0x07u,
                       kBodyOnMat = 0x38u;
    constexpr float kRunningStepHeard = 0.48f;       // the running step's own gate in the sound engine: 48 of 100
    constexpr float kHeavySide = 8000.0f / 32768.0f; // the heavy impact's two copies, each this far to a side
    constexpr uint32_t kSoundEntries = 0x1E30F60u;   // each player's clip sound entry (the sound step's)
    constexpr uint32_t kState = 0x40u;
    constexpr uint32_t kReceiving[] = {38u, 42u, 18u}; // a grapple's receiver, a running grab's, a running attack's
    constexpr uint32_t kWhippedState = 65u, kCrashState = 66u; // whipped (the edge whip's receiver), crashing into a wall
    uint32_t g_eventCopy = 0;                        // 16 bytes of guest memory: a running step made a step

    struct Recording
    {
        std::string name;
        std::vector<int16_t> pcm; // mono, 48 kHz
        float volume = 1.0f;
    };
    struct Playing
    {
        std::shared_ptr<const Recording> sound;
        double at = 0.0;
        double step = 1.0;               // its pitch: 1 as recorded
        float left = 1.0f, right = 1.0f; // its volume, the effects level and its place
    };

    std::mutex g_lock; // the recordings and the playing ones (the mixer only tries it)
    std::vector<std::shared_ptr<const Recording>> g_recordings;
    std::vector<Playing> g_playing;
    std::map<std::string, uint32_t> g_ids; // by name: the recordings read (the game thread's)
    PS2Runtime::RecompiledFunction g_original = nullptr, g_originalPause = nullptr;
    PS2Runtime::RecompiledFunction g_watchedOriginal[4] = {};
    uint32_t g_gateSeen = 0xFFFFFFFFu;
    void gateCheck(uint8_t *rdram, const char *where)
    {
        const uint32_t gate = Ps2FastRead32(rdram, kSoundGate);
        if (gate != g_gateSeen)
            std::cerr << "[cage] sound gate 0x29AAFC " << g_gateSeen << " -> " << gate << " (" << where << ")" << std::endl;
        g_gateSeen = gate;
    }
    template <int N>
    void watched(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        std::cerr << "[cage] sound: FUN_00" << std::hex << kWatched[N] << " called from 0x" << getRegU32(ctx, 31) << " ($a0 0x"
                  << getRegU32(ctx, 4) << ")" << std::dec << std::endl;
        gateCheck(rdram, "before it");
        g_watchedOriginal[N](rdram, ctx, runtime);
    }
    // research (VENDETTA_CAGESOUNDLOG=4): every sound command the game queues, FUN_001c4db0(command, slot): the caller and
    // the command's 16 bytes
    constexpr uint32_t kQueue = 0x1C4DB0u;
    PS2Runtime::RecompiledFunction g_queueOriginal = nullptr;
    void queued(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        const uint32_t command = getRegU32(ctx, 4);
        std::cerr << "[cage] queued: from 0x" << std::hex << getRegU32(ctx, 31) << " command";
        for (uint32_t o = 0; o < 16u; o += 4u)
            std::cerr << " " << Ps2FastRead32(rdram, command + o);
        std::cerr << std::dec << std::endl;
        g_queueOriginal(rdram, ctx, runtime);
    }
    std::atomic<float> g_pauseTarget{1.0f}; // 0 while the game is paused
    float g_pauseGain = 1.0f;               // the mixer's: toward the target, 250 ms the whole way
    constexpr float kPauseStep = 1.0f / (0.25f * kRate);

    int logLevel()
    {
        static const int level = [] { const char *v = std::getenv("VENDETTA_CAGESOUNDLOG"); return v ? std::atoi(v) : 0; }();
        return level;
    }
    bool logOn() { return logLevel() >= 1; }

    // to 48 kHz, a straight line between samples
    std::vector<int16_t> to48k(const std::vector<int16_t> &in, uint32_t rate)
    {
        if (rate == kRate || in.empty())
            return in;
        const double step = static_cast<double>(rate) / kRate;
        const size_t count = static_cast<size_t>(std::floor((in.size() - 1) / step)) + 1;
        std::vector<int16_t> out(count);
        for (size_t i = 0; i < count; ++i)
        {
            const double at = i * step;
            const size_t a = static_cast<size_t>(at), b = std::min(a + 1, in.size() - 1);
            const double t = at - static_cast<double>(a);
            out[i] = static_cast<int16_t>(std::lround(in[a] + (in[b] - in[a]) * t));
        }
        return out;
    }

    void mix(int16_t *frames, size_t frameCount, size_t)
    {
        std::unique_lock<std::mutex> lock(g_lock, std::try_to_lock);
        if (!lock.owns_lock())
            return;
        const float target = g_pauseTarget.load(std::memory_order_relaxed);
        if (g_playing.empty())
        {
            g_pauseGain = target;
            return;
        }
        const float gainFrom = g_pauseGain;
        for (Playing &p : g_playing)
        {
            const std::vector<int16_t> &pcm = p.sound->pcm;
            const double end = static_cast<double>(pcm.size());
            float gain = gainFrom;
            for (size_t i = 0; i < frameCount && p.at < end; ++i, p.at += p.step)
            {
                gain = gain < target ? std::min(target, gain + kPauseStep) : std::max(target, gain - kPauseStep);
                // between two samples, a straight line (exactly the samples when the step is 1)
                const size_t a = static_cast<size_t>(p.at), b = std::min(a + 1, pcm.size() - 1);
                const float t = static_cast<float>(p.at - static_cast<double>(a));
                const float v = (pcm[a] + (pcm[b] - pcm[a]) * t) * gain;
                frames[i * 2] = static_cast<int16_t>(std::clamp(frames[i * 2] + v * p.left, -32768.0f, 32767.0f));
                frames[i * 2 + 1] = static_cast<int16_t>(std::clamp(frames[i * 2 + 1] + v * p.right, -32768.0f, 32767.0f));
            }
        }
        for (size_t i = 0; i < frameCount; ++i)
            g_pauseGain = g_pauseGain < target ? std::min(target, g_pauseGain + kPauseStep)
                                               : std::max(target, g_pauseGain - kPauseStep);
        g_playing.erase(std::remove_if(g_playing.begin(), g_playing.end(),
                                       [](const Playing &p) { return p.at >= static_cast<double>(p.sound->pcm.size()); }),
                        g_playing.end());
    }

    // the game's own sound-effects level now, over its loudest (0 to 1)
    float effectsLevel(uint8_t *rdram)
    {
        float level = 0.0f;
        const uint32_t levelBits = Ps2FastRead32(rdram, kEffectsGroup + 8u);
        std::memcpy(&level, &levelBits, 4);
        const float top = static_cast<float>(static_cast<int32_t>(Ps2FastRead32(rdram, kEffectsTable + 4u * 32u)));
        return top > 0.0f ? std::clamp(level / top, 0.0f, 1.0f) : 1.0f;
    }
    // where a player's wrestler is across the screen: -1 the left edge, 1 the right
    float wrestlerPan(uint8_t *rdram, uint32_t player)
    {
        float pan = 0.0f;
        if (player < 4u)
        {
            const uint32_t f = kFighters + kFighterBytes * player;
            auto at = [&](uint32_t o) { float v; const uint32_t b = Ps2FastRead32(rdram, f + kHips + o); std::memcpy(&v, &b, 4); return v; };
            if (!vendetta_cage::screenPan(at(0u), at(4u), at(8u), pan))
                pan = 0.0f;
        }
        return pan;
    }
    // a recording started (under the lock): `gain` its whole volume, `pan` its place, `step` its pitch
    Playing start(const std::shared_ptr<const Recording> &sound, float gain, float pan, double step)
    {
        Playing p{sound, 0.0, step, gain * std::min(1.0f, 1.0f - pan), gain * std::min(1.0f, 1.0f + pan)};
        g_playing.push_back(p);
        return p;
    }

    // the game's mat step's loudness by its value (the middle of each value's spread, read from its sound engine), the
    // step's recordings played as loud as it is against the most common step (400)
    float stepLoudness(uint32_t value)
    {
        static constexpr float kValues[] = {100, 200, 250, 300, 335, 400, 500, 670, 1000};
        static constexpr float kLoud[] = {7858, 8428, 8737, 9111, 9312, 9807, 10492, 11554, 13525};
        constexpr float kAt400 = 9807.0f;
        const float v = std::clamp(static_cast<float>(value), kValues[0], kValues[8]);
        for (int i = 0; i < 8; ++i)
            if (v <= kValues[i + 1])
                return (kLoud[i] + (kLoud[i + 1] - kLoud[i]) * (v - kValues[i]) / (kValues[i + 1] - kValues[i])) / kAt400;
        return kLoud[8] / kAt400;
    }
    std::mt19937 &draws()
    {
        static std::mt19937 g(std::random_device{}());
        return g;
    }
    // a pitch drawn within the game's own spread for that sound (4096 = as recorded)
    double pitch(float lo, float hi) { return std::uniform_real_distribution<double>(lo, hi)(draws()) / 4096.0; }

    // the recordings named, started together for a player at one pitch (a heavy impact twice, to the sides)
    void startRoof(uint8_t *rdram, uint32_t player, const std::vector<std::string> &names, float loudness, double step,
                   bool twice, const char *what, const char *where = "roof")
    {
        const float gain = loudness * effectsLevel(rdram);
        const float pan = wrestlerPan(rdram, player);
        std::lock_guard<std::mutex> lock(g_lock);
        for (const std::string &name : names)
        {
            const auto id = g_ids.find(name);
            if (id == g_ids.end() || id->second >= g_recordings.size())
                continue;
            const std::shared_ptr<const Recording> &sound = g_recordings[id->second];
            if (twice)
            {
                // the game's heavy impact: one copy at its drawn pitch to the left, one lower (3396) to the right
                start(sound, gain * sound->volume, std::clamp(pan - kHeavySide, -1.0f, 1.0f), step);
                start(sound, gain * sound->volume, std::clamp(pan + kHeavySide, -1.0f, 1.0f), 3396.0 / 4096.0);
            }
            else
                start(sound, gain * sound->volume, pan, step);
            if (logOn())
                std::cerr << "[cell] " << where << " sound: " << name << " (player " << player << ", " << what << ", loudness "
                          << loudness << ", pitch " << step << (twice ? ", twice to the sides" : "") << ", across " << pan
                          << ")" << std::endl;
        }
    }

    std::string hex(uint32_t v)
    {
        char s[16];
        std::snprintf(s, sizeof(s), "%x", v);
        return s;
    }
    bool cellLogOn()
    {
        static const bool on = std::getenv("VENDETTA_CELLLOG") != nullptr;
        return on;
    }

    // The rest of the clip after this event has another impact on the floor: the clip's entry (kSoundEntries: the
    // name's 8 bytes, the count at + 8, the events from + 0xC, as FUN_001c4720 reads it) walked from its first event,
    // the event found by its address (the segment bits aside) or else by its frame, id and first word (an event handed
    // on from a copy); `found` false when it isn't in the entry (then it counts, as the last)
    bool laterImpact(uint8_t *rdram, uint32_t player, uint32_t event, bool &found)
    {
        found = false;
        const uint32_t entry = Ps2FastRead32(rdram, kSoundEntries + 4u * player) & 0x1FFFFFFFu;
        if (entry == 0u)
            return false;
        const uint32_t count = Ps2FastRead32(rdram, entry + 8u);
        if (count > 4096u)
            return false;
        const uint32_t at = event & 0x1FFFFFFFu;
        const uint32_t frame = Ps2FastRead16(rdram, at), word = Ps2FastRead32(rdram, at + 4u), first = Ps2FastRead32(rdram, at + 8u);
        for (int pass = 0; pass < 2 && !found; ++pass)
        {
            uint32_t e = entry + 12u;
            bool later = false;
            for (uint32_t i = 0; i < count; ++i)
            {
                const int32_t words = static_cast<int16_t>(Ps2FastRead16(rdram, e + 2u));
                const uint32_t id = Ps2FastRead32(rdram, e + 4u) & 0x0FFFFFFFu;
                const bool same = pass == 0 ? e == at
                                            : Ps2FastRead16(rdram, e) == frame && Ps2FastRead32(rdram, e + 4u) == word &&
                                                  (words < 1 || Ps2FastRead32(rdram, e + 8u) == first);
                if (!found && same)
                    found = true;
                else if (found && id == kImpact)
                    later = true;
                e += 8u + 4u * static_cast<uint32_t>(std::max(words, 0));
            }
            if (found)
                return later;
        }
        return false;
    }

    // an impact on the floor by a fighter on the roof: weighed against the roof's panels
    void panelSlam(uint8_t *rdram, uint32_t player, uint32_t event)
    {
        const uint32_t fighter = kFighters + kFighterBytes * player;
        if (!vendetta_cell::onRoof(rdram, fighter))
            return;
        const uint32_t state = Ps2FastRead32(rdram, fighter + kState);
        const bool receiving = std::find(std::begin(kReceiving), std::end(kReceiving), state) != std::end(kReceiving);
        bool found = false;
        const bool later = receiving && laterImpact(rdram, player, event, found);
        float hips[3];
        for (int i = 0; i < 3; ++i)
        {
            const uint32_t b = Ps2FastRead32(rdram, fighter + kHips + 4u * i);
            std::memcpy(&hips[i], &b, 4);
        }
        const int panel = vendetta_cage::cellPanelAt(hips[0], hips[2]);
        const float air = vendetta_cell::slamAir(rdram, fighter), line = vendetta_cell::numbers().panelAir;
        const bool lifted = air >= line;
        int stage = -2, hits = 0;
        // its move's last slam: the move lets it go (from now its pose can take it over the roof's edge or into the
        // hole; a slam with another to come still holds it, the move carrying it on)
        if (receiving && !later)
            vendetta_cell::slamReleased(rdram, fighter);
        if (receiving && !later && panel >= 0 && vendetta_cell::panelStage(panel) >= 3 &&
            vendetta_cell::overHole(hips[0], hips[2], -0.5f))
        {
            // its last slam landing it over the hole: it falls through
            vendetta_cell::fallIntoHole(rdram, fighter, "its slam landed it over the hole");
            return;
        }
        if (receiving && !later && lifted && panel >= 0)
            stage = vendetta_cell::damagePanel(panel, hits);
        if (cellLogOn())
            std::cerr << "[cell] panels: player " << player << " slam at frame "
                      << static_cast<int16_t>(Ps2FastRead16(rdram, event)) << " (state " << state << ", hips "
                      << hips[0] << " " << hips[2] << ", "
                      << "air " << air << ", "
                      << (!receiving ? std::string("not receiving a move") : later ? std::string("a later slam to come")
                          : !lifted ? std::string("not lifted (under ") + std::to_string(line) + ")"
                          : found ? std::string("its move's last slam")
                                  : "its move's last slam (not found in the clip's entry 0x" + hex(Ps2FastRead32(rdram, kSoundEntries + 4u * player)) +
                                        ", the event at 0x" + hex(event) + ")")
                      << "): " << (panel < 0 ? "no middle panel under it" : stage == -2 ? "panel " + std::to_string(panel) + " untouched"
                                                                          : stage < 0 ? "panel " + std::to_string(panel) + " broken already"
                                                                                      : "panel " + std::to_string(panel) + " at stage " + std::to_string(stage) +
                                                                                            (hits ? ", " + std::to_string(hits) + " slam toward the next" : std::string()))
                      << std::endl;
        if (stage == 3 && hits == 0)
        {
            startRoof(rdram, player, vendetta_cell::roofSounds().panelBreaks, 1.0f, 1.0, false, "a panel breaking");
            vendetta_cell::panelBroke(rdram, panel, fighter); // everyone on it falls through
        }
    }

    // a clip's sound event of a fighter on the cell's roof, from the router: true when answered here
    bool roofSound(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        const uint32_t player = getRegU32(ctx, 4);
        if (player >= 4u || getRegU32(ctx, 6) == 0u || !vendetta_cell::cellMatch(rdram))
            return false;
        const uint32_t event = getRegU32(ctx, 5);
        const uint32_t word = Ps2FastRead32(rdram, event + 4u), id = word & ~kFirstTime;
        if (id != kStep && id != kRunningStep && id != kStomp && id != kImpact && id != kHeavyFall && id != kBodyOnMat)
            return false;
        if (!vendetta_cell::onRoof(rdram, kFighters + kFighterBytes * player))
            return false;
        if ((word & kFirstTime) != 0u && static_cast<int32_t>(Ps2FastRead32(rdram, kRestarts + 4u * player)) > 0)
            return false; // the game drops it
        const vendetta_cell::RoofSounds &roof = vendetta_cell::roofSounds();
        if (!roof.given)
            return false;
        const uint32_t value = Ps2FastRead32(rdram, event + 8u);
        if (id == kStep || id == kRunningStep || id == kStomp)
        {
            if (id != kStomp && static_cast<int32_t>(Ps2FastRead32(rdram, kFighterCount)) >= 3)
                return false; // the game queues no steps with three or four fighters
            if (id == kRunningStep)
            {
                if (std::uniform_real_distribution<float>(0.0f, 1.0f)(draws()) >= kRunningStepHeard)
                {
                    if (logOn())
                        std::cerr << "[cell] roof sound: player " << player << "'s running step not drawn: none" << std::endl;
                    SET_GPR_U64(ctx, 2, 1u);
                    ctx->pc = getRegU32(ctx, 31);
                    return true;
                }
                if (!g_eventCopy)
                    g_eventCopy = vendetta_store::allocate(vendetta_store::Area::Boot, 16u, "the roof's running step");
                if (!g_eventCopy)
                    return false;
                for (uint32_t o = 0; o < 16u; o += 4u)
                    Ps2FastWrite32(rdram, g_eventCopy + o, Ps2FastRead32(rdram, event + o));
                Ps2FastWrite32(rdram, g_eventCopy + 4u, kStep);
                SET_GPR_U64(ctx, 17, g_eventCopy); // the router's $s1: it reads the walking step from the copy
            }
            Ps2FastWrite32(rdram, kAudioBlocks + kAudioBlockBytes * player + kFloorWord, 1u); // the mat's
            if (id == kStomp)
                startRoof(rdram, player, roof.onStomp, 1.0f, pitch(3700.0f, 4350.0f), false, "on a stomp");
            else
                startRoof(rdram, player, roof.onStep, stepLoudness(value), pitch(3600.0f, 4500.0f), false,
                          id == kStep ? "on a step" : "on a running step");
            g_original(rdram, ctx, runtime); // the game's own, queued by the router with the mat's floor
            return true;
        }
        if (roof.slam.empty())
            return false;
        const bool heavy = id == kImpact && value >= 3u;
        const double step = id == kImpact ? (heavy ? pitch(3600.0f, 4400.0f) : pitch(3714.0f, 4340.0f))
                                          : pitch(3600.0f, 4500.0f);
        const char *what = id == kImpact ? (heavy ? "in place of a heavy impact"
                                                  : value == 2u ? "in place of a medium impact" : "in place of a light impact")
                           : id == kBodyOnMat ? "in place of body on the mat"
                                              : "in place of a heavy fall";
        startRoof(rdram, player, roof.slam, 1.0f, step, heavy, what);
        SET_GPR_U64(ctx, 2, 1u); // the game's own not played
        ctx->pc = getRegU32(ctx, 31);
        return true;
    }

    // a clip's hit of a whipped fighter into the cell's wall, from the router: true when answered here
    bool wallSound(uint8_t *rdram, R5900Context *ctx)
    {
        const uint32_t player = getRegU32(ctx, 4);
        if (player >= 4u || getRegU32(ctx, 6) == 0u || !vendetta_cell::cellMatch(rdram))
            return false;
        const uint32_t event = getRegU32(ctx, 5);
        const uint32_t word = Ps2FastRead32(rdram, event + 4u), id = word & ~kFirstTime;
        if (id != kImpact && id != kHeavyFall)
            return false;
        const uint32_t fighter = kFighters + kFighterBytes * player;
        const uint32_t state = Ps2FastRead32(rdram, fighter + kState);
        if ((state != kWhippedState && state != kCrashState) || vendetta_cell::onRoof(rdram, fighter) ||
            !vendetta_cell::hitCellWall(rdram, fighter))
            return false;
        if ((word & kFirstTime) != 0u && static_cast<int32_t>(Ps2FastRead32(rdram, kRestarts + 4u * player)) > 0)
            return false; // the game drops it
        const std::vector<std::string> &names = vendetta_cell::wallSounds().hit;
        if (names.empty())
            return false;
        if (state == kCrashState) // the crash's: started on the hit (vendetta_cage::cellWallCrash), the game's late one silent
        {
            if (logOn())
                std::cerr << "[cell] wall sound: the crash's heavy fall not played (player " << player
                          << ", the wall's sounds started on the hit)" << std::endl;
        }
        else
            startRoof(rdram, player, names, 1.0f, 1.0, false, "in place of a throw into the wall", "wall");
        SET_GPR_U64(ctx, 2, 1u); // the game's own not played
        ctx->pc = getRegU32(ctx, 31);
        return true;
    }

    // FUN_001c3e18: the cage's event ours; any other the game's
    void dispatch(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        const uint32_t event = getRegU32(ctx, 5);
        if (logLevel() >= 3)
            gateCheck(rdram, "an event");
        if (logLevel() >= 2) // every clip event the game runs (the game's own sounds and commands too)
            std::cerr << "[cage] event: player " << getRegU32(ctx, 4) << " id 0x" << std::hex << Ps2FastRead32(rdram, event + 4u)
                      << std::dec << " frame " << static_cast<int16_t>(Ps2FastRead16(rdram, event)) << " play "
                      << getRegU32(ctx, 6) << std::endl;
        if (getRegU32(ctx, 31) == kRouterReturn && getRegU32(ctx, 6) != 0u && getRegU32(ctx, 4) < 4u &&
            vendetta_cell::cellMatch(rdram))
        {
            const uint32_t word = Ps2FastRead32(rdram, event + 4u), player = getRegU32(ctx, 4);
            const bool dropped = (word & kFirstTime) != 0u &&
                                 static_cast<int32_t>(Ps2FastRead32(rdram, kRestarts + 4u * player)) > 0;
            if ((word & ~kFirstTime) == kImpact && !dropped)
                panelSlam(rdram, player, event);
        }
        if (getRegU32(ctx, 31) == kRouterReturn && (wallSound(rdram, ctx) || roofSound(rdram, ctx, runtime)))
            return;
        if ((Ps2FastRead32(rdram, event + 4u) & ~0x10000000u) != vendetta_clipsounds::kCustomSound)
        {
            g_original(rdram, ctx, runtime);
            return;
        }
        if (getRegU32(ctx, 6) != 0u)
        {
            const uint32_t number = Ps2FastRead32(rdram, event + 8u), player = getRegU32(ctx, 4);
            const float effects = effectsLevel(rdram);    // the game's own effects level, over its loudest
            const float pan = wrestlerPan(rdram, player); // where its wrestler is across the screen
            std::lock_guard<std::mutex> lock(g_lock);
            if (number < g_recordings.size())
            {
                const Playing p = start(g_recordings[number], g_recordings[number]->volume * effects, pan, 1.0);
                if (logOn())
                    std::cerr << "[cage] sound: " << g_recordings[number]->name << " (player " << player << ", frame "
                              << static_cast<int16_t>(Ps2FastRead16(rdram, event)) << ", effects " << effects << ", across "
                              << pan << ": left " << p.left << " right " << p.right << ")" << std::endl;
            }
        }
        SET_GPR_U64(ctx, 2, 1u);
        ctx->pc = getRegU32(ctx, 31);
    }
}

namespace vendetta_cage_sounds
{
    // FUN_001c0650: the pause's fade (1) or the resume's (0), then the game's own
    void pauseFade(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        const bool paused = getRegU32(ctx, 4) != 0u;
        g_pauseTarget.store(paused ? 0.0f : 1.0f, std::memory_order_relaxed);
        if (logOn())
            std::cerr << "[cage] sounds: " << (paused ? "the pause fades them out" : "the resume fades them in") << std::endl;
        g_originalPause(rdram, ctx, runtime);
    }
}

void vendetta_cage::loadCustomSounds(const CageFile &file)
{
    using namespace vendetta_cage_sounds;
    std::vector<std::shared_ptr<const Recording>> recordings;
    std::map<std::string, uint32_t> ids;
    for (const auto &[name, custom] : file.customSounds)
    {
        auto r = std::make_shared<Recording>();
        r->name = name;
        r->volume = custom.volume;
        std::vector<int16_t> pcm;
        uint32_t rate = kRate;
        std::string error;
        std::error_code ec;
        if (!std::filesystem::is_regular_file(custom.file, ec))
            error = "isn't there";
        else if (vendetta_voicelines::readWavFile(custom.file, pcm, rate, error))
        {
            r->pcm = to48k(pcm, rate);
            if (r->pcm.size() > kRate * kMostSeconds)
                r->pcm.resize(kRate * kMostSeconds);
        }
        if (!error.empty())
        {
            std::cerr << "[cage] cage.json: custom sound \"" << name << "\": " << custom.file.filename().string() << " "
                      << error << ": not used" << std::endl;
            continue;
        }
        ids[name] = static_cast<uint32_t>(recordings.size());
        if (logOn())
            std::cerr << "[cage] custom sound " << name << ": " << r->pcm.size() / static_cast<double>(kRate) << " s, volume "
                      << r->volume << std::endl;
        recordings.push_back(std::move(r));
    }
    std::lock_guard<std::mutex> lock(g_lock);
    g_recordings = std::move(recordings);
    g_playing.clear();
    g_ids = std::move(ids);
}

const std::map<std::string, uint32_t> &vendetta_cage::customSoundIds() { return vendetta_cage_sounds::g_ids; }

void vendetta_cage::cellWallCrash(uint8_t *rdram, uint32_t player)
{
    const std::vector<std::string> &names = vendetta_cell::wallSounds().hit;
    if (player < 4u && !names.empty())
        vendetta_cage_sounds::startRoof(rdram, player, names, 1.0f, 1.0, false, "a crash into the wall, on the hit", "wall");
}

void installVendettaCageSounds(PS2Runtime &runtime)
{
    using namespace vendetta_cage_sounds;
    g_original = runtime.lookupFunction(kDispatch);
    if (!g_original)
    {
        std::cerr << "[cage] the sound events' dispatcher isn't where the original program has it: no custom sounds"
                  << std::endl;
        return;
    }
    runtime.replaceFunction(kDispatch, dispatch);
    vendetta_mixer::add(mix);
    if (logLevel() >= 4 && (g_queueOriginal = runtime.lookupFunction(kQueue)))
        runtime.replaceFunction(kQueue, queued);
    if (logLevel() >= 3)
    {
        const PS2Runtime::RecompiledFunction hooks[] = {watched<0>, watched<1>, watched<2>, watched<3>};
        for (int i = 0; i < 4; ++i)
            if ((g_watchedOriginal[i] = runtime.lookupFunction(kWatched[i])))
                runtime.replaceFunction(kWatched[i], hooks[i]);
    }
    g_originalPause = runtime.lookupFunction(kPauseFade);
    if (g_originalPause)
        runtime.replaceFunction(kPauseFade, pauseFade);
}
