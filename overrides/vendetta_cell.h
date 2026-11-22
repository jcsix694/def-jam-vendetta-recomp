// Def Jam Vendetta (USA, SLUS-20639) - Hell in a Cell: the cell round the floor (vendetta_cell.cpp).
// Copied into ps2xRuntime/src/runner/ by tools/sync_generated.py; edit this file in the repo's overrides/ folder.
#pragma once

#include <cstdint>
#include <filesystem>
#include <utility>
#include <vector>

namespace vendetta_cell
{
    // cell.json's "numbers" (the standard cell's values when a number is missing)
    struct Numbers
    {
        float walls = 62.0f;     // "the cell's walls from the middle": its sides (the six-sided cell's front and back)
        float height = 72.0f;    // "the cell's height": from the floor to its top
        float sixCorner = 64.0f; // "six sides, the side corners from the middle": the six-sided cell's corners on the x
                                 // axis, pulled in from a regular hexagon's (71.6 for walls at 62) to leave room outside
        float doorTaps = 60.0f;  // "the door's taps": the taps that break the door (the cage's top's two bars, 30 + 30),
                                 // times the cage's momentum factor (more with an empty meter, fewer with a full one)
        float doorMomentum = 20.0f; // "breaking the door, momentum": the breaker's momentum for it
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
    // The match's start, after the cage's (vendetta_cage_climb.cpp sets state 102's routine for a cage match): in a cell
    // match state 102 is the door's shake
    void stateTableForMatch(uint8_t *rdram);
}
