// Def Jam Vendetta (USA, SLUS-20639) - the cage match: cage.json, the cage's own values (vendetta_cage_file.h).
// Copied into ps2xRuntime/src/runner/ by tools/sync_generated.py; edit this file in the repo's overrides/ folder.
#include "vendetta_cage_file.h"
#include "vendetta_cage.h"
#include "vendetta_moves.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <sstream>

namespace vendetta_cage_file
{
    using vendetta_cage::CageFile;
    using vendetta_cage::CageWindow;
    using vendetta_mods::Json;

    constexpr uint32_t kToEnd = 2047u; // "to": "end" (the playback record's window fields hold 11 bits)

    // the standard cage's values: what its shipped cage.json holds, and what a cage without one plays by
    CageFile standard()
    {
        CageFile f;
        cage_rules_standard_numbers(&f.numbers);
        f.ropeBends["3203"] = {{30u, 58u, 18u}, {46u, 90u, 20u}, {70u, 132u, 16u}};
        f.ropeBends[vendetta_cage::kHangOnRopeKey] = {{0u, kToEnd, 16u}};
        f.ropeBends["3205"] = {{0u, 38u, 16u}, {20u, 52u, 20u}};
        f.loops = {"3204", "3239", "323E", "3246", "324A"};
        return f;
    }

    CageFile g_file = standard();

    bool number(const Json &j, double &out)
    {
        if (j.type != Json::Type::Number || !std::isfinite(j.number))
            return false;
        out = j.number;
        return true;
    }

    void readNumbers(const Json &numbers, vendetta_cage::ClimbNumbers &n, vendetta_cage::LeaveNumbers &leave,
                     vendetta_cage::CpuNumbers &cpu, std::vector<std::string> &skipped)
    {
        struct CpuNamed
        {
            const char *name;
            float *value;
        };
        const CpuNamed cpuNumbers[] = {{"computer: a climb's chance a second", &cpu.climb},
                                       {"computer: more chance a minute of the fight", &cpu.climbMore},
                                       {"computer: a climb's chance a second, most", &cpu.climbMost},
                                       {"computer: a climb's chance a second, every opponent down and hurt", &cpu.climbDown},
                                       {"computer: an opponent hurt, health below", &cpu.downHurt},
                                       {"computer: pictures before trying a climb again", &cpu.climbAgain},
                                       {"computer: pictures to reach the ropes to climb", &cpu.climbGiveUp},
                                       {"computer: a shake's chance", &cpu.shake},
                                       {"computer: pictures to reach a climber's side", &cpu.shakeGiveUp},
                                       {"computer: seconds at most watching a climber", &cpu.watchMost},
                                       {"computer: a dive's chance a second", &cpu.dive},
                                       {"computer: momentum to climb to dive", &cpu.diveMomentum},
                                       {"computer: a throw into the cage's chance in place of a whip", &cpu.whipThrow}};
        struct Named
        {
            const char *name;
            float *value;
        };
        const Named floats[] = {{"the cage's height above the mat", &n.height},
                                {"the cage's walls from the middle", &n.walls},
                                {"a step up", &n.stepUp},
                                {"a step sideways", &n.stepSide},
                                {"kept from each corner", &n.cornerRoom},
                                {"a step's momentum", &n.stepCost},
                                {"the wires", &n.wires},
                                {"toward the cage, a picture", &n.toCage},
                                {"back from the cage, a picture", &n.offCage},
                                {"ankles above the mat, least", &n.ankleLeast},
                                {"ankles above the mat, standing", &n.ankleUp},
                                {"a foot on a rope presses it down", &n.ropePress},
                                {"room, chest", &n.room[0]},
                                {"room, head", &n.room[1]},
                                {"room, left elbow", &n.room[2]},
                                {"room, left fist", &n.room[3]},
                                {"room, right elbow", &n.room[4]},
                                {"room, right fist", &n.room[5]},
                                {"room, left knee", &n.room[6]},
                                {"room, left ankle", &n.room[7]},
                                {"room, right knee", &n.room[8]},
                                {"room, right ankle", &n.room[9]},
                                {"the top's depth", &n.topDepth},
                                {"the top's height", &n.topHeight},
                                {"the dive's take-off, out past the walls", &n.diveOut},
                                {"the dive's take-off, feet over the top", &n.diveFeet},
                                {"a fall off the cage, damage", &n.fallDamage},
                                {"a shake into the dangle, momentum", &n.shakeDangleMomentum},
                                {"a shake off the cage, momentum", &n.shakeOffMomentum},
                                {"on the truss, out past the walls", &n.trussOut},
                                {"the drop outside lands, out past the walls", &n.dropOut},
                                {"the drop outside, times gravity", &n.dropGravity},
                                {"the fall into the ring, times gravity", &n.fallGravity},
                                {"a fall's way back, times", &n.fallBack}};
        for (const auto &[key, value] : numbers.members)
        {
            double v = 0.0;
            bool used = false;
            for (const Named &f : floats)
                if (key == f.name && number(value, v))
                {
                    *f.value = static_cast<float>(v);
                    used = true;
                }
            if (key == "steps to the top hold" && number(value, v) && v >= 1.0 && v <= 20.0)
            {
                n.steps = static_cast<int>(v);
                used = true;
            }
            if (key == "onto the top of the cell" && number(value, v) && (v == 0.0 || v == 1.0))
            {
                n.ontoCell = static_cast<int>(v);
                used = true;
            }
            if (key == "dangling, pictures" && number(value, v) && v >= 1.0)
            {
                n.danglePictures = static_cast<int>(v);
                used = true;
            }
            if (key == "taps, part 1 (pulling up)" && number(value, v) && v >= 1.0 && v <= 1000.0)
            {
                n.tapsPart1 = static_cast<int>(v);
                used = true;
            }
            if (key == "taps, part 2 (crouched on top)" && number(value, v) && v >= 1.0 && v <= 1000.0)
            {
                n.tapsPart2 = static_cast<int>(v);
                used = true;
            }
            if (key == "resting on top, down held to climb back down, pictures" && number(value, v) && v >= 1.0)
            {
                n.downPictures = static_cast<int>(v);
                used = true;
            }
            if (key == "resting on top, pictures before cross or triangle count" && number(value, v) && v >= 0.0)
            {
                n.restPictures = static_cast<int>(v);
                used = true;
            }
            if (key == "dangling after a shake, pictures" && number(value, v) && v >= 1.0)
            {
                n.shakeDanglePictures = static_cast<int>(v);
                used = true;
            }
            if (key == "dangles in a row before a fall" && number(value, v) && v >= 1.0 && v <= 100.0)
            {
                n.danglesToFall = static_cast<int>(v);
                used = true;
            }
            if (key == "out by a knockout, pictures down before leaving" && number(value, v) && v >= 0.0)
            {
                leave.knockoutWait = static_cast<float>(v);
                used = true;
            }
            if (key == "the door, pictures to swing open" && number(value, v) && v >= 1.0)
            {
                leave.doorPictures = static_cast<float>(v);
                used = true;
            }
            if (key == "taps with the momentum meter empty, times" && number(value, v) && v > 0.0)
            {
                leave.tapsEmpty = static_cast<float>(v);
                used = true;
            }
            if (key == "taps with the momentum meter full, times" && number(value, v) && v > 0.0)
            {
                leave.tapsFull = static_cast<float>(v);
                used = true;
            }
            if (key == "a shaker's taps at full health, times" && number(value, v) && v > 0.0)
            {
                leave.shakeFullHealth = static_cast<float>(v);
                used = true;
            }
            if (key == "a shaker's taps with no health, times" && number(value, v) && v > 0.0)
            {
                leave.shakeNoHealth = static_cast<float>(v);
                used = true;
            }
            if (key == "the way out by the door, from the middle" && number(value, v) && v > 0.0)
            {
                leave.doorFrom = static_cast<float>(v);
                used = true;
            }
            if (key == "walking beside the cage, a picture" && number(value, v) && v > 0.0)
            {
                leave.walkOutside = static_cast<float>(v);
                used = true;
            }
            for (const CpuNamed &f : cpuNumbers)
                if (key == f.name && number(value, v) && v >= 0.0)
                {
                    *f.value = static_cast<float>(v);
                    used = true;
                }
            if (key == "getting on from") // a tool's own: where its wrestler stands; in a match, wherever they stood
                used = true;
            if (!used)
                skipped.push_back("numbers \"" + key + "\"");
        }
    }

    void readRopeBends(const Json &bends, CageFile &f, std::vector<std::string> &skipped)
    {
        f.ropeBends.clear();
        for (const auto &[key, list] : bends.members)
        {
            std::vector<CageWindow> windows;
            if (list.isArray())
                for (const Json &w : list.items)
                {
                    const Json *from = w.find("from"), *to = w.find("to"), *what = w.find("what");
                    double a = 0.0, b = 0.0;
                    const uint32_t code = what && what->isString() ? vendetta_moves::windowCode(what->text) : 0u;
                    const bool toEnd = to && to->isString() && to->text == "end";
                    if (!from || !number(*from, a) || !to || (!toEnd && !number(*to, b)) || code == 0u || a < 0.0 ||
                        (!toEnd && b < a) || windows.size() >= 4u)
                    {
                        skipped.push_back("rope bends \"" + key + "\" (a bend not understood, or more than four)");
                        continue;
                    }
                    windows.push_back({static_cast<uint32_t>(a), toEnd ? kToEnd : std::min(kToEnd, static_cast<uint32_t>(b)), code});
                }
            f.ropeBends[key] = windows;
        }
    }
}

void vendetta_cage::readClipValues(const vendetta_mods::Json &root, CageFile &into, std::vector<std::string> &skipped)
{
    using namespace vendetta_cage_file;
    if (const Json *bends = root.find("rope bends"); bends && bends->isObject())
        readRopeBends(*bends, into, skipped);
    if (const Json *sounds = root.find("sounds"); sounds && sounds->isObject())
        for (const auto &[key, list] : sounds->members)
            into.sounds[key] = list;
    if (const Json *speeds = root.find("speeds"); speeds && speeds->isObject())
        for (const auto &[key, value] : speeds->members)
        {
            double v = 0.0;
            if (number(value, v) && v >= 1.0 && v <= 255.0)
                into.speeds[key] = static_cast<uint32_t>(v);
            else
                skipped.push_back("speeds \"" + key + "\" (1 to 255)");
        }
    if (const Json *loops = root.find("loops"); loops && loops->isArray())
    {
        into.loops.clear();
        for (const Json &key : loops->items)
            if (key.isString())
                into.loops.insert(key.text);
    }
}

void vendetta_cage::applyClimbNumbers(const vendetta_mods::Json &numbers, ClimbNumbers &n, std::vector<std::string> &skipped)
{
    LeaveNumbers leave;
    CpuNumbers cpu;
    vendetta_cage_file::readNumbers(numbers, n, leave, cpu, skipped);
}

std::string vendetta_cage::clipKey(uint32_t number)
{
    char text[16];
    std::snprintf(text, sizeof(text), "%X", number);
    return text;
}

const vendetta_cage::CageFile &vendetta_cage::cageFile() { return vendetta_cage_file::g_file; }

void vendetta_cage::readCageFile()
{
    using namespace vendetta_cage_file;
    g_file = standard();
    loadCustomSounds(g_file); // none until the file names some
    const std::filesystem::path path = cageFolder() / "cage.json";
    std::error_code ec;
    if (!std::filesystem::is_regular_file(path, ec))
    {
        std::cerr << "[cage] no cage.json in " << cageFolder().string() << ": the standard cage's values" << std::endl;
        return;
    }
    std::ifstream in(path, std::ios::binary);
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    Json root;
    std::string why;
    if (!vendetta_mods::parseJson(text, root, why) || !root.isObject())
    {
        std::cerr << "[cage] " << path.string() << " can't be read" << (why.empty() ? "" : ": " + why)
                  << ": the standard cage's values" << std::endl;
        return;
    }
    std::vector<std::string> skipped;
    readClipValues(root, g_file, skipped);
    if (const Json *numbers = root.find("numbers"); numbers && numbers->isObject())
        readNumbers(*numbers, g_file.numbers, g_file.leave, g_file.cpu, skipped);
    if (const Json *custom = root.find("custom sounds"); custom && custom->isObject())
        for (const auto &[key, value] : custom->members)
        {
            const Json *file = value.isObject() ? value.find("file") : nullptr;
            if (!file || !file->isString() || file->text.empty() || file->text.find("..") != std::string::npos)
            {
                skipped.push_back("custom sounds \"" + key + "\" (\"file\": a file beside cage.json)");
                continue;
            }
            CustomSound sound;
            sound.file = path.parent_path() / std::filesystem::path(file->text);
            double volume = 1.0;
            if (const Json *v = value.find("volume"); v && !(number(*v, volume) && volume >= 0.0 && volume <= 4.0))
            {
                skipped.push_back("custom sounds \"" + key + "\" \"volume\" (0 to 4): 1 used");
                volume = 1.0;
            }
            sound.volume = static_cast<float>(volume);
            std::string name = key;
            for (char &c : name)
                c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
            g_file.customSounds[name] = sound;
        }
    g_file.from = path.string();
    std::cerr << "[cage] " << path.string() << ": rope bends for " << g_file.ropeBends.size() << " clips, sounds for "
              << g_file.sounds.size() << ", " << g_file.speeds.size() << " speeds, " << g_file.loops.size() << " loops, "
              << g_file.customSounds.size() << " custom sounds" << std::endl;
    for (const std::string &s : skipped)
        std::cerr << "[cage] cage.json: " << s << " not used" << std::endl;
    loadCustomSounds(g_file);
}
