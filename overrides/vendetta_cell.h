// Def Jam Vendetta (USA, SLUS-20639) - Hell in a Cell: the cell round the floor (vendetta_cell.cpp).
// Copied into ps2xRuntime/src/runner/ by tools/sync_generated.py; edit this file in the repo's overrides/ folder.
#pragma once

#include "vendetta_cage_file.h"
#include "vendetta_cage_rules.h"

#include <cstdint>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

namespace vendetta_cell
{
    // cell.json's "numbers" (the standard cell's values when a number is missing)
    struct Numbers
    {
        float walls = 62.0f;     // "the cell's walls from the middle": its sides (the six-sided cell's front and back)
        float height = 58.6667f; // "the cell's height": from the floor to its top (20 feet, as the cage's 44 over the
                                 // mat is 15)
        float sixCorner = 64.0f; // "six sides, the side corners from the middle": the six-sided cell's corners on the x
                                 // axis, pulled in from a regular hexagon's (71.6 for walls at 62) to leave room outside
        float doorTaps = 60.0f;  // "the door's taps": the taps that break the door (the cage's top's two bars, 30 + 30),
                                 // times the cage's momentum factor (more with an empty meter, fewer with a full one)
        float doorMomentum = 20.0f; // "breaking the door, momentum": the breaker's momentum for it
        // the computer and the roof (stage 5b-3, vendetta_cage_cpu.cpp)
        float cpuClimb = 0.02f;      // "computer: a climb's chance a second": standing on the strip outside, by itself
        float cpuClimbMore = 0.01f;  // "computer: more chance a minute of the fight"
        float cpuClimbMost = 0.06f;  // "computer: a climb's chance a second, most"
        float cpuClimbHurt = 0.3f;   // "computer: a climb's chance a second, every opponent down and hurt"
        float cpuFollow = 1.0f;      // "computer: seconds before following its opponent up": half to one and a half of it
        float cpuAfter = 1.5f;       // "computer: seconds on the roof before climbing down after its opponent"
        float cpuAlone = 10.0f;      // "computer: seconds alone on the roof before climbing down": half to one and a half
        float cpuDoor = 1.0f;        // "computer: seconds before going at its opponent shaking the door": half to one and
                                     // a half of it (the game's own thinker takes the shaker for one taunting and waits)
        // the roof's panels that break (vendetta_cage_sounds.cpp weighs each slam)
        float panelSlams = 2.0f;     // "the roof's panels: slams a stage": slams that count to put a panel a stage on
        float panelAir = 3.6f;       // "the roof's panels: clear air under a body slammed": the most clear air under the
                                     // body slammed (its lowest body point, the pelvis at standing height or above) during
                                     // the move, at least this for the slam to count (a lift, not a hit and a fall)
        float panelFallDamage = 25.0f; // "the roof's panels: a fall through, damage": of full health, in 100ths
        float panelFallLeaves = 5.0f;  // "the roof's panels: a fall through leaves at least": of full health, in 100ths
                                       // (the fall never finishes anyone by itself)
        float panelFallDown = 4.0f;    // "the roof's panels: a fall through, seconds down": the least time lying after it
                                       // (the game's own down time is short for a fighter with health left)
    };

    // This match is Hell in a Cell (the rule word's kRuleCell, vendetta_cage.h)
    bool cellMatch(uint8_t *rdram);
    // The cell's files (its model cell4.vcage / cell6.vcage, its cell.json): <the game's folder>\standard\cell\, copied
    // there by the setup from the repository's standard\cell\ (as the standard cage)
    std::filesystem::path cellFolder();
    const Numbers &numbers();
    // The cell's outline round a ring of `ringSides` sides (6, or anything else the game's square): its corners (x, z)
    // in order round the middle, anticlockwise with x to the right and z up
    std::vector<std::pair<float, float>> outline(int ringSides);

    // The cell's own animations' values (its folder's animations\*.bin: their sounds, moments, speeds, loops), from
    // cell.json's "rope bends", "sounds", "speeds" and "loops" as cage.json has them for the cage's: read afresh by a cell
    // match's load (vendetta_animations.cpp), none = silent, no moments, speed 100, no loop
    void readClipValues();
    const vendetta_cage::CageFile &clipValues();
    // A cage animation the cell borrows (its movement the cage's) but plays with the cell's own values: its number's key
    // ("323D") in cell.json's "borrowed with the cell's values" (its sounds, moments, speed and loop then cell.json's,
    // none there = none)
    bool borrowedWithValues(const std::string &key);
    // The roof's own sounds (cell.json's "roof sounds", read with the rest by readClipValues): the cage's recordings
    // (cage.json's "custom sounds") by name, played for a fighter on the cell's roof (vendetta_cage_sounds.cpp):
    // "on top of a step" with the game's footstep and running step (the mat's), "on top of a stomp" with the game's
    // stomp (the mat's), "in place of a slam" for the impact on the floor, body on the mat and heavy fall (the game's
    // not played). A list left out or empty: the game's own sound only (for the steps and the stomp the mat's).
    struct RoofSounds
    {
        std::vector<std::string> onStep, onStomp, slam, panelBreaks; // "when a panel breaks": with the slam's own
        bool given = false; // the file has "roof sounds"
    };
    const RoofSounds &roofSounds();

    // Each match's start (FUN_00119d70, before it runs): cell.json read, the walls made again at the first search
    void matchStarting(uint8_t *rdram);
    // Every list of walls the fight's two wall searches take (vendetta_ring.cpp's mapList, after the arena's and the
    // cage's): `gameList` the one the game's code asked for, `list` the one so far. In a cell match the floor's lists
    // get, in front, the cell's faces on this fighter's side of it: the inner faces for one inside, the outer for one
    // outside (a game wall holds a body only from its front, so each fighter is held on its own side)
    uint32_t walls(uint8_t *rdram, uint32_t fighter, uint32_t gameList, uint32_t list);
    // A wall of the cell's not along an axis (the six-sided cell's slanted sides): the push goes along both axes
    bool slanted(uint8_t *rdram, uint32_t wall);
    // While the fight runs: a wall of the cell between two fighters (the line between their hips crosses it; the broken
    // door's doorway is no wall): nothing reaches across it
    bool apart(uint8_t *rdram, uint32_t a, uint32_t b);
    // The climb's numbers in a cell match (stage 4): the cage's (its cage.json's) with the cell's walls and height, no
    // momentum for a step (so no slip into the dangle by one's own climb: only a shake), seven steps to the top hold,
    // the top onto the cell's top, a fall's way back a fifth of the cage's (the floor outside is narrow), then
    // cell.json's "climb" (the same names as cage.json's "numbers") over them
    CageNumbers climbNumbers();
    // A climb from the floor outside the cell: the fighter on the floor outside, its hips within reach of one of the
    // wall's pieces (not the door's), the stick into it: that piece's side as a wall to climb (the door's side whole,
    // over the door too: overDoor)
    bool climbSide(uint8_t *rdram, uint32_t fighter, CageSide &side);
    // A place (x, z) on the cell's wall between the door's posts, or within half a body of them: true, with the door
    // frame's top (a climber there keeps its feet above it: no step down into the doorway, no letting go; no climb
    // starts there)
    bool overDoor(float x, float z, float &top);
    // The computer round the cell (stage 5, vendetta_cage_cpu.cpp). A fighter's side while the fight runs: 0 inside, 1
    // outside, -1 not known (not a cell match, the fight not running)
    int fighterSide(uint8_t *rdram, uint32_t fighter);
    // The roof (stage 5b): a fighter standing on the cell's top (it stood up there, vendetta_cage_climb.cpp); the game
    // sees it on the floor, its height held at roofHeight(), its walls the roof's edge only
    bool onRoof(uint8_t *rdram, uint32_t fighter);
    // shaking the cell's door (state 102, the door's shake)
    bool shakingDoor(uint8_t *rdram, uint32_t fighter);
    // The silhouettes of those on the roof this picture (kept from the game's shadow pass instead of the floor's shadow
    // picture): x, y of three corners a triangle, in the shadow picture's pixels (0 to 256)
    const std::vector<float> &roofSilhouettes();
    // The roof's panels that break (the cell's model, version 5: four middle panels, each in four stages): the stage a
    // panel is at this match, 0 whole, 1 and 2 damaged, 3 broken (the cell's draw shows that stage's polygons)
    int panelStage(int panel);
    // A slam that counts landed on a panel (vendetta_cage_sounds.cpp decides): one more against it; every "slams a
    // stage" of them its stage one on, at most broken (3). Returns the stage it is at now (`hits` the slams toward the
    // next), or -1 if it was broken already (nothing changes)
    int damagePanel(int panel, int &hits);
    // The most clear air under a fighter's body during the move it is receiving now (its lowest body point over the
    // floor, while its pelvis is at standing height or above): 0 when it isn't receiving a move on the roof
    float slamAir(uint8_t *rdram, uint32_t fighter);
    // A panel broke under a slam (vendetta_cage_sounds.cpp): everyone on the roof over it falls through into the ring
    // (`slammed` the one the slam landed: it keeps its move's pose as it drops; anyone else the cage's falling pose)
    void panelBroke(uint8_t *rdram, int panel, uint32_t slammed);
    void setOnRoof(uint8_t *rdram, uint32_t fighter, bool onIt);
    float roofHeight();
    // A fighter on the roof with its hips within `reach` in from the roof's edge and the stick out through it: that
    // edge's outward normal and the hips' place (the climb down starts there)
    bool roofEdge(uint8_t *rdram, uint32_t fighter, float reach, float &nx, float &nz, float &x, float &z, CageSide &side);
    // For the computer (stage 5b-3): the place on the strip outside to climb from that is nearest (x, z) (in front of a
    // wall piece, not by the door; (nx, nz) the piece's outward normal); the place on the roof by its edge nearest
    // (x, z), clear of its corners, within the climb down's reach ((nx, nz) the edge's outward normal)
    bool climbPlace(float x, float z, float &gx, float &gz, float &nx, float &nz);
    bool roofEdgePlace(float x, float z, float &gx, float &gz, float &nx, float &nz);
    // The door's middle on the strip outside, in front of it (false: no door)
    bool doorOutside(float &x, float &z);
    // The cell in the way of a walk from one fighter to the other: on two sides, its wall between them (not the broken
    // doorway); both outside, a straight walk would catch it (its corner, with the body's width)
    bool wayBlocked(uint8_t *rdram, uint32_t a, uint32_t b);
    // What a computer on the floor does next to reach a place (goalX, goalZ) on a side of the cell (goalSide): walk to
    // (toX, toZ) (straight when nothing is in the way, else round the cell's corners on the inside floor or the strip
    // outside, by the door to the other side); break the door (the stick and cross toward (toX, toZ)); or wait (no way:
    // the door shut from outside, no door). `turn` and `leg` are the caller's, kept between pictures (0 at the start):
    // which way round it is going, and which part of the way
    enum class CpuWay { Walk, BreakDoor, Wait };
    CpuWay cpuWay(uint8_t *rdram, uint32_t fighter, float goalX, float goalZ, int goalSide, int &turn, int &leg, float &toX,
                  float &toZ);
    // The match's start, after the cage's (vendetta_cage_climb.cpp sets state 102's routine for a cage match): in a cell
    // match state 102 is the door's shake
    void stateTableForMatch(uint8_t *rdram);
}
