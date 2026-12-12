// Def Jam Vendetta (USA, SLUS-20639) - the arena's own pieces hidden while they stand in the camera's way
// (vendetta_cutaway.cpp has how; vendetta_arenas.cpp draws by it).
// Copied into ps2xRuntime/src/runner/ by tools/sync_generated.py; edit this file in the repo's overrides/ folder.
#pragma once

#include <cstdint>
#include <vector>

namespace vendetta_cutaway
{
    // a triangle of the arena's scenery, in the world
    struct Triangle
    {
        float p[3][3];
        bool solid; // not see-through, not a glow
    };

    // not switched off (VENDETTA_CUTAWAY=0)
    bool on();

    // The arena just loaded: its triangles joined into surfaces (a wall, a ceiling, a beam). surfaceOf: each triangle's
    // surface (-1 none), which amount() is asked with.
    void build(const std::vector<Triangle> &triangles, std::vector<int32_t> &surfaceOf);

    // A match picture's arena is about to be drawn: what is in the camera's way now, and each piece's fade moved on
    void update(uint8_t *rdram);

    // how far a surface is faded away: 0 drawn as ever, 1 not drawn
    float amount(int32_t surface);

    // any surface faded at all this picture
    bool any();

    // Something standing at a place (a crowd person, a picture card) goes with the hidden piece it stands on or hangs at
    bool placeHidden(float x, float y, float z);

    // A place at a light that a cell match takes out (a beam whose top is there goes with it)
    bool atLowLight(float x, float y, float z);
}

namespace vendetta_arenas
{
    // The pieces fading this picture, blended over what is drawn (vendetta_arenas.cpp); the ring's hook calls it once the
    // ring is drawn (vendetta_ring.cpp)
    void drawFading(uint8_t *rdram);
}
