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
}
