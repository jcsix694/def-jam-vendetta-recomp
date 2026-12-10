// Def Jam Vendetta (USA, SLUS-20639) - a wrestler's own movement: stance, walking, run, block, dodge, pin and the ring
// climbs, each the game's style or set, or a mod's movement set (vendetta_movement.cpp).
// Copied into ps2xRuntime/src/runner/ by tools/sync_generated.py; edit this file in the repo's overrides/ folder.
#pragma once

#include <cstdint>
#include <set>
#include <string>

class PS2Runtime;

namespace vendetta_movement
{
    // The movement sets the match's records (attires) name, for vendetta_moves::loadSets.
    std::set<std::string> setNames(const std::set<uint32_t> &records);

    // After the match's clips are in (vendetta_moves::apply): each record's rows turned into the clips they play.
    void matchLoaded(const std::set<uint32_t> &records);

    // The fighter's own stance clip, or -1: the game's (by its style, +0x810).
    int stanceClip(uint8_t *rdram, uint32_t fighter);

    // The fighter's own way out through the ropes onto the apron, for a way out the game doesn't pick itself (the cage's
    // door): its "ring out: through the ropes" and "ring out: down to the floor"'s step onto the apron (the game's
    // athletic sets as the normal one). False: the fighter has neither row of its own.
    bool ringOutToApron(uint8_t *rdram, uint32_t fighter, uint32_t &through, uint32_t &apron);
}

void installVendettaMovement(PS2Runtime &runtime);
