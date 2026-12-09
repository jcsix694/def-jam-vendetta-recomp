// Def Jam Vendetta (USA, SLUS-20639) - menu sounds themes: the menus' sounds, the pause's and Flex's main menu lines
// played from a mod's files (anything FFmpeg reads), mixed into the game's output (vendetta_mixer.h).
// Copied into ps2xRuntime/src/runner/ by tools/sync_generated.py; edit this file in the repo's overrides/ folder.
//
// Every menu sound goes through one of four routines; each is answered here for a sound a theme replaces (the game's
// routine not run, so its sound is never queued) and left to the game for the rest:
// - FUN_001c32f0(n): a menu sound, event 0x1B number n (0 to 13) from the bank FeSfx1. n: 0 START on the title and the
//   screen after a match, 1 a player joins in User Setup, 2 back, 3 up or down a list, 4 sideways or a value changed,
//   5 a bump, 6 select, 7 / 8 the help box opens / closes, 9 the title comes up after the intro (the "Def Jam" voice),
//   10 a letter of a name, 11 a story message comes in (13 is never asked for). Its handle (0x29AAA0) is read by
//   nothing, so nothing is written there.
// - FUN_001c3338() / FUN_001c3390(): the story's typewriter (event 0x48 number 12) started, held, and stopped. Ours
//   loops from start to stop; the stop is always passed on to the game too (it does nothing when its own isn't on).
// - FUN_001c4f28(n): event 0x3B (WCommon1), the pause menu in a match and Options' pages: 0 opens, 1 closes, 2 a bump,
//   3 a move, 4 a change.
// - FUN_001c31e0(n): Flex's line for a main menu item picked (10 Story, 0 Battle, 11 Survival, 12 Tutorial, 5 Galleries,
//   8 Options, 6 High Scores), played once each game start: its flag at 0x1E31590 + 4n is set here as the game sets it.
//   One of the item's files is picked at random. Quit (our own item, vendetta_menu.cpp) has no line in the game: a
//   theme's is played once each game start when its question opens (menuSoundsQuitPicked).
// Loudness: the menus' sounds at the game's effects level (the group 0x1E31540 +8, over its table's top, 0x1E31650
// [32]), Flex's lines at its speech level (0x1E33D58 +8, table 0x1E315C8): a file plays as recorded with the options at
// full, quieter in step with them, as the cage's own sounds do.
//
// Which files: the project's menu sounds theme, a mod whose mod.json has
//   "menu sounds": { "format": 1, "list": "menu sounds/menu sounds.json" }
// and whose list says { "sounds": { "<sound>": { "file": "<file>" } } }, a Flex line { "files": [ "<file>", ... ] }
// (or "file"), the files beside the list. The sounds' names: kSounds below. A later theme wins sound by sound. Every
// problem is a line in mods.log and the game's sound plays: a newer format (the theme skipped), a name that isn't a
// sound, a file missing, outside the mod's folder or that can't be read (each file is decoded at start).
// With nothing replaced nothing is hooked.
//
// Tests: VENDETTA_MENUSOUNDTRY=<sound>=<file>[|<file>...][;...] files without a mod (they win over the themes);
// VENDETTA_MENUSOUNDS=0 off; VENDETTA_MENUSOUNDSLOG=1 a line for each sound of ours started.
#include "ps2_runtime.h"
#include "ps2_runtime_macros.h"
#include "vendetta_mixer.h"
#include "vendetta_mods.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <memory>
#include <mutex>
#include <random>
#include <string>
#include <vector>

namespace vendetta_menusounds
{
    using Fn = decltype(std::declval<PS2Runtime &>().lookupFunction(0u));

    constexpr uint32_t kMenuSound = 0x1C32F0u;  // FUN_001c32f0(n)
    constexpr uint32_t kTypeStart = 0x1C3338u;  // FUN_001c3338()
    constexpr uint32_t kTypeStop = 0x1C3390u;   // FUN_001c3390()
    constexpr uint32_t kPauseSound = 0x1C4F28u; // FUN_001c4f28(n)
    constexpr uint32_t kFlexLine = 0x1C31E0u;   // FUN_001c31e0(n)
    constexpr uint32_t kFlexPlayed = 0x1E31590u; // s32 per main menu item: its line played this game start
    constexpr uint32_t kEffectsGroup = 0x1E31540u, kEffectsTable = 0x1E31650u;
    constexpr uint32_t kSpeechGroup = 0x1E33D58u, kSpeechTable = 0x1E315C8u;
    constexpr int kFormat = 1;
    constexpr size_t kMostPlaying = 16;

    enum class Kind { Menu, Typing, Pause, Flex, Quit };
    struct Sound
    {
        const char *name;
        Kind kind;
        int number; // the routine's n (Flex: the main menu item)
    };
    const Sound kSounds[] = {
        {"title voice", Kind::Menu, 9}, {"start", Kind::Menu, 0},
        {"select", Kind::Menu, 6}, {"back", Kind::Menu, 2}, {"bump", Kind::Menu, 5}, {"sideways", Kind::Menu, 4},
        {"up and down", Kind::Menu, 3}, {"help opens", Kind::Menu, 7}, {"help closes", Kind::Menu, 8},
        {"player joins", Kind::Menu, 1}, {"a letter", Kind::Menu, 10},
        {"message comes in", Kind::Menu, 11}, {"message typing", Kind::Typing, 12},
        {"pause opens", Kind::Pause, 0}, {"pause closes", Kind::Pause, 1}, {"pause bump", Kind::Pause, 2},
        {"pause move", Kind::Pause, 3}, {"pause change", Kind::Pause, 4},
        {"flex story", Kind::Flex, 10}, {"flex battle", Kind::Flex, 0}, {"flex survival", Kind::Flex, 11},
        {"flex tutorial", Kind::Flex, 12}, {"flex galleries", Kind::Flex, 5}, {"flex options", Kind::Flex, 8},
        {"flex high scores", Kind::Flex, 6}, {"flex quit", Kind::Quit, 0},
    };
    constexpr size_t kCount = sizeof(kSounds) / sizeof(kSounds[0]);

    struct Pcm
    {
        std::filesystem::path file;
        std::vector<int16_t> samples; // 48 kHz stereo
    };
    struct Replaced
    {
        std::string theme;
        std::vector<std::shared_ptr<const Pcm>> files; // one, or a Flex line's pool
    };
    std::map<size_t, Replaced> g_replaced; // by kSounds' index

    struct Playing
    {
        std::shared_ptr<const Pcm> pcm;
        size_t at = 0;
        float gain = 1.0f;
        bool loop = false;
        int tag = 0; // 1 the typewriter
    };
    std::mutex g_lock;
    std::vector<Playing> g_playing;
    std::mt19937 g_random{std::random_device{}()};
    bool g_log = false, g_quitPlayed = false;
    Fn g_menuSound, g_typeStart, g_typeStop, g_pauseSound, g_flexLine;

    const Replaced *replaced(Kind kind, int number)
    {
        for (size_t i = 0; i < kCount; ++i)
            if (kSounds[i].kind == kind && kSounds[i].number == number)
            {
                const auto it = g_replaced.find(i);
                return it == g_replaced.end() ? nullptr : &it->second;
            }
        return nullptr;
    }

    // a group's level now over its table's top (0 to 1)
    float level(uint8_t *rdram, uint32_t group, uint32_t table)
    {
        float now = 0.0f;
        const uint32_t bits = Ps2FastRead32(rdram, group + 8u);
        std::memcpy(&now, &bits, 4);
        const float top = static_cast<float>(static_cast<int32_t>(Ps2FastRead32(rdram, table + 4u * 32u)));
        return top > 0.0f ? std::clamp(now / top, 0.0f, 1.0f) : 1.0f;
    }

    void start(const Replaced &r, float gain, const char *name, bool loop = false, int tag = 0)
    {
        if (r.files.empty())
            return;
        std::lock_guard<std::mutex> lk(g_lock);
        const std::shared_ptr<const Pcm> pcm = r.files.size() == 1u ? r.files[0]
                                                                    : r.files[std::uniform_int_distribution<size_t>(0u, r.files.size() - 1u)(g_random)];
        if (g_playing.size() >= kMostPlaying)
            g_playing.erase(g_playing.begin());
        g_playing.push_back({pcm, 0u, gain, loop, tag});
        if (g_log)
            std::cerr << "[menusounds] " << name << ": " << pcm->file.filename().string() << " (" << r.theme << ")" << std::endl;
    }

    void mix(int16_t *out, size_t count, size_t)
    {
        std::unique_lock<std::mutex> lk(g_lock, std::try_to_lock);
        if (!lk.owns_lock() || g_playing.empty())
            return;
        for (Playing &p : g_playing)
        {
            const std::vector<int16_t> &in = p.pcm->samples;
            const size_t total = in.size() / 2u;
            for (size_t i = 0; i < count; ++i)
            {
                if (p.at >= total)
                {
                    if (!p.loop || total == 0u)
                        break;
                    p.at = 0;
                }
                out[i * 2u] = int16_t(std::clamp(int(out[i * 2u]) + int(in[p.at * 2u] * p.gain), -32768, 32767));
                out[i * 2u + 1u] = int16_t(std::clamp(int(out[i * 2u + 1u]) + int(in[p.at * 2u + 1u] * p.gain), -32768, 32767));
                ++p.at;
            }
        }
        g_playing.erase(std::remove_if(g_playing.begin(), g_playing.end(),
                                       [](const Playing &p) { return !p.loop && p.at >= p.pcm->samples.size() / 2u; }),
                        g_playing.end());
    }

    // ---- the game's routines answered (an answered call goes back to its caller: pc = ra)
    void answered(R5900Context *ctx) { ctx->pc = getRegU32(ctx, 31); }

    void menuSound(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        const int n = static_cast<int32_t>(getRegU32(ctx, 4));
        if (const Replaced *r = replaced(Kind::Menu, n))
        {
            start(*r, level(rdram, kEffectsGroup, kEffectsTable), "menu sound");
            return answered(ctx);
        }
        g_menuSound(rdram, ctx, runtime);
    }

    void typeStart(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        const Replaced *r = replaced(Kind::Typing, 12);
        if (!r)
            return g_typeStart(rdram, ctx, runtime);
        {
            std::lock_guard<std::mutex> lk(g_lock);
            for (const Playing &p : g_playing)
                if (p.tag == 1)
                    return answered(ctx); // already typing, as the game's own is started once
        }
        start(*r, level(rdram, kEffectsGroup, kEffectsTable), "message typing", true, 1);
        answered(ctx);
    }

    void typeStop(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        {
            std::lock_guard<std::mutex> lk(g_lock);
            g_playing.erase(std::remove_if(g_playing.begin(), g_playing.end(), [](const Playing &p) { return p.tag == 1; }), g_playing.end());
        }
        g_typeStop(rdram, ctx, runtime);
    }

    void pauseSound(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        const int n = static_cast<int32_t>(getRegU32(ctx, 4));
        if (const Replaced *r = replaced(Kind::Pause, n))
        {
            start(*r, level(rdram, kEffectsGroup, kEffectsTable), "pause sound");
            return answered(ctx);
        }
        g_pauseSound(rdram, ctx, runtime);
    }

    void flexLine(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        const int n = static_cast<int32_t>(getRegU32(ctx, 4));
        const Replaced *r = replaced(Kind::Flex, n);
        if (!r || n < 0 || n > 31)
            return g_flexLine(rdram, ctx, runtime);
        const uint32_t flag = kFlexPlayed + 4u * uint32_t(n);
        if (Ps2FastRead32(rdram, flag) == 0u) // else already said this game start
        {
            Ps2FastWrite32(rdram, flag, 1u);
            start(*r, level(rdram, kSpeechGroup, kSpeechTable), "flex line");
        }
        answered(ctx);
    }

    // ---- the themes
    bool readText(const std::filesystem::path &file, std::string &text)
    {
        std::ifstream in(file, std::ios::binary);
        if (!in)
            return false;
        text.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
        return true;
    }

    std::shared_ptr<const Pcm> load(const std::filesystem::path &file)
    {
        auto pcm = std::make_shared<Pcm>();
        pcm->file = file;
        if (!vendetta_mixer::decodeFile(file, pcm->samples) || pcm->samples.size() < 2u)
            return nullptr;
        return pcm;
    }

    long soundIndex(const std::string &name)
    {
        for (size_t i = 0; i < kCount; ++i)
            if (name == kSounds[i].name)
                return long(i);
        return -1;
    }

    void readThemes()
    {
        using vendetta_mods::Json;
        for (const vendetta_mods::Mod &mod : vendetta_mods::loadedMods())
        {
            const Json *sounds = mod.manifest.find("menu sounds");
            if (!sounds || !sounds->isObject())
                continue;
            if (!vendetta_mods::themeOn(mod, "menu sounds"))
                continue; // the project chose another menu sounds theme, or the game's
            const Json *format = sounds->find("format");
            if (format && format->number > kFormat)
            {
                vendetta_mods::problem() << "[menu sounds] " << mod.name << "'s menu sounds need a newer game (format " << int(format->number) << "): skipped" << std::endl;
                continue;
            }
            const Json *list = sounds->find("list");
            if (!list || !list->isString() || list->text.empty())
            {
                vendetta_mods::problem() << "[menu sounds] " << mod.name << "'s \"menu sounds\" names no list: skipped" << std::endl;
                continue;
            }
            const std::filesystem::path listFile = vendetta_mods::modFile(mod, list->text, "menu sounds list");
            if (listFile.empty())
                continue;
            std::string text, error;
            Json json;
            if (!readText(listFile, text) || !vendetta_mods::parseJson(text, json, error))
            {
                vendetta_mods::problem() << "[menu sounds] " << mod.name << ": " << list->text << " can't be read: " << error << std::endl;
                continue;
            }
            const Json *entries = json.find("sounds");
            if (!entries || !entries->isObject())
            {
                vendetta_mods::problem() << "[menu sounds] " << mod.name << ": " << list->text << " has no \"sounds\"" << std::endl;
                continue;
            }
            const std::string folder = std::filesystem::path(list->text).parent_path().generic_string();
            int used = 0;
            for (const auto &[name, entry] : entries->members)
            {
                const long i = soundIndex(name);
                if (i < 0)
                {
                    vendetta_mods::problem() << "[menu sounds] " << mod.name << ": \"" << name << "\" isn't one of the menu sounds: ignored" << std::endl;
                    continue;
                }
                const bool pool = kSounds[i].kind == Kind::Flex || kSounds[i].kind == Kind::Quit;
                std::vector<std::string> names;
                if (entry.isObject())
                {
                    if (const Json *one = entry.find("file"); one && one->isString() && !one->text.empty())
                        names.push_back(one->text);
                    if (const Json *many = entry.find("files"); pool && many && many->type == Json::Type::Array)
                        for (const Json &f : many->items)
                            if (f.isString() && !f.text.empty())
                                names.push_back(f.text);
                }
                if (names.empty())
                {
                    vendetta_mods::problem() << "[menu sounds] " << mod.name << ": " << name << " names no file: the game's plays" << std::endl;
                    continue;
                }
                Replaced r;
                r.theme = mod.name;
                for (const std::string &f : names)
                {
                    const std::filesystem::path file = vendetta_mods::modFile(mod, folder.empty() ? f : folder + "/" + f, ("the menu sound " + name).c_str());
                    if (file.empty())
                        continue; // (its line written)
                    if (std::shared_ptr<const Pcm> pcm = load(file))
                        r.files.push_back(std::move(pcm));
                    else
                        vendetta_mods::problem() << "[menu sounds] " << mod.name << ": " << f << " can't be read as a sound: left out" << std::endl;
                }
                if (r.files.empty())
                    continue;
                if (const auto had = g_replaced.find(size_t(i)); had != g_replaced.end())
                    vendetta_mods::problem() << "[menu sounds] " << name << ": " << mod.name << "'s used, not " << had->second.theme << "'s" << std::endl;
                g_replaced[size_t(i)] = std::move(r);
                ++used;
            }
            std::cerr << "[menusounds] " << mod.name << ": " << used << (used == 1 ? " sound" : " sounds") << " replaced" << std::endl;
        }
    }

    void parseTry(const std::string &all)
    {
        size_t from = 0;
        while (from <= all.size())
        {
            const size_t end = std::min(all.find(';', from), all.size());
            const std::string item = all.substr(from, end - from);
            from = end + 1;
            const size_t eq = item.find('=');
            if (eq == std::string::npos)
                continue;
            const long i = soundIndex(item.substr(0, eq));
            if (i < 0)
            {
                std::cerr << "[menusounds] try: \"" << item.substr(0, eq) << "\" isn't a menu sound" << std::endl;
                continue;
            }
            Replaced r;
            r.theme = "VENDETTA_MENUSOUNDTRY";
            std::string files = item.substr(eq + 1);
            size_t at = 0;
            while (at <= files.size())
            {
                const size_t bar = std::min(files.find('|', at), files.size());
                const std::string f = files.substr(at, bar - at);
                at = bar + 1;
                if (f.empty())
                    continue;
                if (std::shared_ptr<const Pcm> pcm = load(std::filesystem::u8path(f)))
                    r.files.push_back(std::move(pcm));
                else
                    std::cerr << "[menusounds] try: " << f << " can't be read" << std::endl;
            }
            if (!r.files.empty())
                g_replaced[size_t(i)] = std::move(r);
        }
    }

    bool hook(PS2Runtime &runtime, uint32_t address, Fn &original, void (*replacement)(uint8_t *, R5900Context *, PS2Runtime *))
    {
        original = runtime.lookupFunction(address);
        return original && runtime.replaceFunction(address, replacement);
    }

    void install(PS2Runtime &runtime)
    {
        if (const char *off = std::getenv("VENDETTA_MENUSOUNDS"); off && off[0] == '0')
            return;
        const char *log = std::getenv("VENDETTA_MENUSOUNDSLOG");
        g_log = log && *log && *log != '0';
        readThemes();
        if (const char *list = std::getenv("VENDETTA_MENUSOUNDTRY"); list && *list)
            parseTry(list);
        if (g_replaced.empty())
            return;
        bool menu = false, typing = false, pause = false, flex = false;
        for (const auto &[i, r] : g_replaced)
        {
            menu = menu || kSounds[i].kind == Kind::Menu;
            typing = typing || kSounds[i].kind == Kind::Typing;
            pause = pause || kSounds[i].kind == Kind::Pause;
            flex = flex || kSounds[i].kind == Kind::Flex;
        }
        bool ok = true;
        if (menu)
            ok = hook(runtime, kMenuSound, g_menuSound, menuSound) && ok;
        if (typing)
            ok = hook(runtime, kTypeStart, g_typeStart, typeStart) && hook(runtime, kTypeStop, g_typeStop, typeStop) && ok;
        if (pause)
            ok = hook(runtime, kPauseSound, g_pauseSound, pauseSound) && ok;
        if (flex)
            ok = hook(runtime, kFlexLine, g_flexLine, flexLine) && ok;
        if (!ok)
            std::cerr << "[menusounds] a routine wasn't found: some sounds stay the game's" << std::endl;
        vendetta_mixer::add(mix);
        std::cerr << "[menusounds] " << g_replaced.size() << " of " << kCount << " menu sounds replaced" << std::endl;
    }
}

// Quit picked on the main menu (vendetta_menu.cpp, when its question opens): a theme's Flex line for it, once each game start.
void menuSoundsQuitPicked(uint8_t *rdram)
{
    using namespace vendetta_menusounds;
    if (g_quitPlayed)
        return;
    if (const Replaced *r = replaced(Kind::Quit, 0))
    {
        g_quitPlayed = true;
        start(*r, level(rdram, kSpeechGroup, kSpeechTable), "flex line (quit)");
    }
}

void installVendettaMenuSounds(PS2Runtime &runtime) { vendetta_menusounds::install(runtime); }
