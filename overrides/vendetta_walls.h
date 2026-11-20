// Def Jam Vendetta (USA, SLUS-20639) - an arena's walls: arena.json's "walls" (the outside walls moved, extra walls
// on the floor), read by vendetta_arenas.cpp and run by vendetta_walls.cpp.
// Copied into ps2xRuntime/src/runner/ by tools/sync_generated.py; edit this file in the repo's overrides/ folder.
#pragma once

#include "vendetta_mods.h"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace vendetta_walls
{
    // The game's own outside wall: 77 from the middle on every side
    constexpr float kGameWall = 77.0f;

    // An extra wall on the floor: a line (a start and an end; built as a thin box) or a closed shape of 3 or more corners
    struct Extra
    {
        std::string name;
        bool line = false;
        std::vector<std::pair<float, float>> points; // x, z
    };

    struct Walls
    {
        // the outside walls' distances from the middle: front +z (the fight camera's side), back -z, right +x, left -x
        // (with corners: the box round them, for what knows only a rectangle)
        float front = kGameWall, back = kGameWall, left = kGameWall, right = kGameWall;
        // the outside walls as a shape of corners round the ring (3 or more, x and z), or empty: the rectangle above
        std::vector<std::pair<float, float>> corners;
        std::vector<Extra> extras;
    };

    // arena.json's "walls". False, with a line in mods.log, when it can't be used: the arena then has the game's walls.
    bool parse(const vendetta_mods::Json &json, const std::string &what, Walls &out);

    // The arena being loaded: its walls, or null for the game's own. Takes effect at the match's start.
    void setArena(const Walls *walls);

    // Each match or round's start (vendetta_ring.cpp's hook there): the walls built for the match
    void matchStart(uint8_t *rdram);

    // A list of walls the fight's wall searches take: a list holding the game's outside wall gets this arena's walls in
    // its place (the same list when the arena has the game's own)
    uint32_t floorList(uint8_t *rdram, uint32_t list);

    // Whether a wall is one of this arena's and stands at a slant (pushed along both axes, as the ring's slanted sides)
    bool slanted(uint8_t *rdram, uint32_t wall);

    // Whether this match's outside walls are not the game's 77
    bool moved();

    // Whether a point on the floor is past the outside walls
    bool pastOutside(float x, float z);

    // The fight camera's limits for this arena's outside walls (false: the game's own, the walls not moved): the view's
    // sides between left and right, the view's floor at most at front
    bool cameraLimits(float &left, float &right, float &front);
}
