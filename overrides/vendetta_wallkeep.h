// Def Jam Vendetta (USA, SLUS-20639) - bodies kept off the walls of ours (a cell, a cage, an arena's own walls) when a
// move carries them, the hips and the limbs (vendetta_wallkeep.cpp).
// Copied into ps2xRuntime/src/runner/ by tools/sync_generated.py; edit this file in the repo's overrides/ folder.
#pragma once

#include <cstdint>
#include <utility>
#include <vector>

namespace vendetta_wallkeep
{
    // A stretch of wall a body may not cross, from a to b on the floor (x, z), with the unit way (sx, sz) to the side the
    // body is kept on, the height above which a body point is free of it (a cell's top; 1e9: none), and how far the hips
    // are kept from it (4: the walls' own push holds a walker's at 4.5; 0: only hips past it, as a cage's wires just
    // outside the ropes, where a body stunned on the ropes rests near them). It holds a place only within its stretch.
    struct Wall
    {
        float ax, az, bx, bz;
        float sx, sz;
        float top = 1e9f;
        float keep = 4.0f;
    };

    // A closed shape of corners (x, z) a body is kept inside of (a cage, an arena's outside walls) or outside of (a
    // pillar, the cell from outside), judged as a whole: a place is wrong only when it is on the wrong side of the shape
    // (inside a pillar, outside the cage), or nearer its side than keep, and is put right through the nearest side. Top
    // and keep as a wall's. open: a side that holds nothing (a broken door's doorway, from corner `open` to the next): a
    // place whose nearest side it is is free, and a line through it crosses nothing; -1 none. heldLimbsFree: the limbs of
    // a body the walls' push holds this picture are let through it (a game wall of its own, which holds a walker as in
    // any match, a hand over the barricade); its hips and a carried body's limbs are kept as any shape's.
    struct Solid
    {
        std::vector<std::pair<float, float>> corners;
        bool inside = true;
        float top = 1e9f;
        float keep = 4.0f;
        int open = -1;
        bool heldLimbsFree = false;
    };

    // One fighter and what it is kept off this picture
    struct Fighter
    {
        uint32_t fighter;
        std::vector<Wall> walls;
        std::vector<Solid> solids;
    };

    // A wall from a to b kept on the side of (px, pz) (the side a point is on; a point on the line: the left of a to b)
    Wall wallTowards(float ax, float az, float bx, float bz, float px, float pz, float top = 1e9f, float keep = 4.0f);
    // Whether the line between two places crosses one of a fighter's walls or a side of its shapes
    bool across(const Fighter &f, float ax, float az, float bx, float bz);
}
