// Def Jam Vendetta (USA, SLUS-20639) - Hell in a Cell: the cell round the floor (vendetta_cell.cpp).
// Copied into ps2xRuntime/src/runner/ by tools/sync_generated.py; edit this file in the repo's overrides/ folder.
#pragma once

#include "vendetta_cage_file.h"
#include "vendetta_cage_rules.h"

#include <array>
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
        float sixCorner = 71.5914f; // "six sides, the side corners from the middle": the six-sided cell's corners on the x
                                 // axis; 71.59 = an even hexagon, every side at the walls' 62 as the square's (the
                                 // ring's 41 to the cell 21 on every side); smaller pulls them in (64 until 2026-12-03)
        float doorTaps = 60.0f;  // "the door's taps": the taps that break the door (the cage's top's two bars, 30 + 30),
                                 // times the cage's momentum factor (more with an empty meter, fewer with a full one)
        float doorMomentum = 20.0f; // "breaking the door, momentum": the breaker's momentum for it
        // the computer and the roof (stage 5b-3, vendetta_cage_cpu.cpp)
        float cpuClimb = 0.02f;      // "computer: a climb's chance a second": standing on the strip outside, by itself
        float cpuClimbMore = 0.01f;  // "computer: more chance a minute of the fight"
        float cpuClimbMost = 0.06f;  // "computer: a climb's chance a second, most"
        float cpuClimbHurt = 0.3f;   // "computer: a climb's chance a second, every opponent down and hurt"
        // going out to climb by itself from inside the cell (the ring or the floor inside), every battle type: out of
        // the ring, out by the door (broken if shut), to the wall nearest the door's outside and up; times 0.5 + skill
        float cpuGoOut = 0.008f;     // "computer: going out to climb, a chance a second"
        float cpuGoOutMore = 0.004f; // "computer: going out to climb, more chance a minute of the fight"
        float cpuGoOutMost = 0.017f; // "computer: going out to climb, a chance a second, most"
        float cpuGoOutHurt = 0.1f;   // "computer: going out to climb, a chance a second, every opponent down and hurt"
        float cpuNear = 10.0f;       // "computer: a climb by itself: no opponent standing nearer than" (going out or from
                                     // the strip; once going, only a hit or a grab stops it)
        float cpuFollow = 1.0f;      // "computer: seconds before following its opponent up": half to one and a half of it
        float cpuAfter = 1.5f;       // "computer: seconds on the roof before climbing down after its opponent"
        float cpuDownWait = 30.0f;   // "computer: seconds after climbing down before climbing by itself again": down off
                                     // the roof (the edge or a hole) it fights this long before its own climbs' chances
                                     // (the user, 2026-12-09: down through the hole after its opponent, "they then went
                                     // straught back out and climbed up the cage")
        float cpuAlone = 20.0f;      // "computer: seconds alone on the roof before climbing down": half to one and a half
        float cpuOverStay = 0.25f;   // "computer: climbed over the cell, the chance it stays on the roof": a computer that
                                     // climbed the cell to get by a cut in the strip (six sides: to the other half) stays
                                     // on the roof the alone wait by this chance, else it climbs straight down the far side
        float cpuDoor = 1.0f;        // "computer: seconds before going at its opponent shaking the door": half to one and
                                     // a half of it (the game's own thinker takes the shaker for one taunting and waits)
        float cpuDoorGo = 0.5f;      // "computer: a door shaker not close: the chance it goes to the door": once a shake,
                                     // a computer not close to the shaker (in the ring, or farther off on the floor)
                                     // goes to the door (then grabs or strikes) by this chance, else it waits
        float cpuClimbToo = 0.5f;    // "computer: a climber: the chance it climbs too, in place of shaking": once a climb,
                                     // when it goes for an opponent climbing the cell's wall, by this chance it climbs
                                     // the wall nearest itself, else it shakes the climber off
        float cpuRunIn = 15.0f;      // "computer: runs on the roof: the opponent in from the edge": a computer on the roof
                                     // runs only at an opponent at least this far in from the roof's edge
        float cpuRunPast = 20.0f;    // "computer: runs on the roof: open roof past the opponent": and with at least this
                                     // much roof beyond it along the run's line
        float cpuRunStop = 10.0f;    // "computer: runs on the roof: a missed run stops from the edge": its run stopped
                                     // when the edge is this close along its line
        // the roof's panels that break (vendetta_cage_sounds.cpp weighs each slam)
        float panelSlams = 2.0f;     // "the roof's panels: slams a stage": slams that count to put a panel a stage on
        float panelAir = 3.6f;       // "the roof's panels: clear air under a body slammed": the most clear air under the
                                     // body slammed (its lowest body point, the pelvis at standing height or above) during
                                     // the move, at least this for the slam to count (a lift, not a hit and a fall)
        float panelFallDamage = 25.0f; // "the roof's panels: a fall through, damage": of full health, in 100ths
        float edgeFallDamage = 25.0f;  // "the roof's edge: a fall off it, damage": of full health, in 100ths (thrown off
                                       // by a move or knocked off balancing; leaves at least the panels' line below)
        float panelFallLeaves = 5.0f;
        // the climb down through a hole into the ring (the cell's 3279 and its dangle, the cage's drop and landing)
        float holeReach = 8.0f;   // "the climb down through a hole: the hips this near its rim": triangle starts it
        float holeHands = 4.5f;   // "the climb down through a hole: the hands ahead of the anchor": the climb down's
                                  // clip (3279) has its hands at its end (on the rim) this far ahead of its anchor
        float holeDangle = 1.0f;  // "the climb down through a hole: dangling, seconds": the dangle at least this long
        float holeClear = 8.0f;   // "the climb down through a hole: kept from a stretch's ends": the hang this far along
                                  // from a rim stretch's ends (a panel's corner, the beam between two open panels)  // "the roof's panels: a fall through leaves at least": of full health, in 100ths
                                       // (the fall never finishes anyone by itself)
        float panelMoveFall = 6.0f;    // "the roof's panels: a move through a hole, the falling pose this far below the
                                       // roof": the one a move takes through a hole goes from the move's own animation
                                       // into the falling pose (face up or face down, the way the move would leave it
                                       // lying) once its hips are this far below the roof's height
        float balanceRunNear = 8.0f;     // "the balance: a run starts it this near an edge": anyone running on the roof
                                         // (an Irish whip's runner, or running by itself and not stopping in time) at
                                         // the roof's edge or a hole's rim this near it
        float balanceStaggerNear = 6.0f; // "the balance: a stagger starts it this near an edge": staggered by a strike
        float balanceFeet = 2.5f;        // "the balance: the feet from the edge": where the balancing one stands, its
                                         // back to the edge (326F: the heels at the edge)
        float balanceFeetFacing = 5.5f;  // "the balance: facing the drop, the feet from the edge": where one balancing
                                         // facing the drop stands (326C: both feet step up to the edge, the toes at it)
        float balanceHoleCorner = 5.0f;  // "the balance: at a hole, kept from its corners": at a hole's rim the balance
                                         // starts only this far along from a corner of the hole, so the whole body is
                                         // along it (none at an end where the rim goes on: the next panel open too)
        float balanceHit = 14.0f;        // "the balance: knocked off, the hit before the fall (pictures)": hit while
                                         // balancing, held at the edge this long while the fall's clip plays the hit
        float balanceTurn = 30.0f;       // "the balance: the turn to the edge (degrees a picture)": one running at the edge
                                         // facing away (a run turns it) turned to face out this fast
        float balanceFallOut = 6.0f;     // "the balance: a fall off the roof's edge lands this far out": past the cell's
                                         // line on the floor outside
        float balanceFallUp = 0.5f;      // "the balance: knocked off, up at the start": the fall's first upward speed (a
                                         // picture), so it goes up and out before it drops; below 0 it is already
                                         // going down as it leaves the edge
        float balanceFallOutSpeed = 0.35f; // "the balance: knocked off, out a picture": how fast it goes out over the drop
        float balanceFallGravity = 0.0f; // "the balance: knocked off, times gravity": the fall off the edge or into the hole
                                         // after a hit while balancing (0 or none: the cage's "the fall into the ring,
                                         // times gravity", as the roof's other falls)
        float balanceFallEase = 0.0f;    // "the balance: knocked off, easing into the fall (pictures)": after the hit, the
                                         // drop's movement (out, up, down) built up from none to all over this many
                                         // pictures (0: all at once)
        // knocked off the roof's edge onto the floor outside: turned in the air, only as far as it needs, to land lying
        // where it fits between the cell and the outside wall (the strip is narrower than a body lying straight out)
        float lieToward = 10.0f;  // "the balance: lying, the body toward the drop": from its place to its head's end
        float lieAway = 8.6f;     // "the balance: lying, the body away from the drop": from its place to its feet's end
        float lieAcross = 5.3f;   // "the balance: lying, the body across": from its place to each side
        float lieClear = 1.0f;    // "the balance: lying, kept from the cell and the outside wall"
        float fallTurn = 4.0f;    // "the balance: knocked off, the turn in the air (degrees a picture)"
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
    // cell.json's "wall sounds": the cage's recordings by name, played when someone whipped hits the cell's wall, from
    // inside or outside (vendetta_cage_sounds.cpp): "in place of a hit into the wall" for the game's impact and heavy
    // fall of a whipped runner crashing into it (state 66) or of the edge whip's receiver thrown into it (65), the
    // game's not played. Left out or empty: the game's own (its barricade's sound).
    struct WallSounds
    {
        std::vector<std::string> hit;
    };
    const WallSounds &wallSounds();
    // the wall last touched by a fighter whipped (65), running (8) or crashing (66) is one of the cell's faces, inside
    // or outside (the door's too; not the roof's edge)
    bool hitCellWall(uint8_t *rdram, uint32_t fighter);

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
    // The move it is receiving on the roof let it go: its last slam landed (vendetta_cage_sounds.cpp). Until then a move
    // that lifted it carries it over the roof's edge or the hole without a fall
    void slamReleased(uint8_t *rdram, uint32_t fighter);
    // A panel broke under a slam (vendetta_cage_sounds.cpp): everyone on the roof over it falls through into the ring
    // (`slammed` the one the slam landed: it keeps its move's pose as it drops; anyone else the cage's falling pose)
    void panelBroke(uint8_t *rdram, int panel, uint32_t slammed);
    // The roof's hole (step 4): a broken panel stays open for the rest of the match. Its rim (the broken panels' sides
    // that don't meet another broken panel) is a wall for anyone walking on the roof (game walls in the roof's list, a
    // plain stop as the roof's edge); a move carries a body over it freely: the one receiving it whose slam lands it
    // over the hole falls through (fallIntoHole), as does anyone over it when not in a move.
    // The broken panels' boxes (x from, to, z from, to), and whether the line between two places on the roof passes
    // over the hole with `margin` round it
    const std::vector<std::array<float, 4>> &holeBoxes();
    bool overHole(float x, float z, float margin = 0.0f);
    bool holeBetween(float ax, float az, float bx, float bz, float margin);
    // the way round the hole for a walker at (x, z) going to (gx, gz): false when the line is clear (go straight);
    // else (wx, wz) a corner of the hole, `margin` out from it, to walk to first
    bool holeDetour(float x, float z, float gx, float gz, float margin, float &wx, float &wz);
    // a fighter's slam landing it over the hole (from the clip's impact): it falls through
    void fallIntoHole(uint8_t *rdram, uint32_t fighter, const char *why);
    // The balance at an edge (the roof's edge or a hole's rim, both shapes; the cell's own clip 326C, teetering,
    // balancing and back from the edge in one, 326F with its back to the edge, in state 102): a fighter balancing there now
    bool balancing(uint8_t *rdram, uint32_t fighter);
    void setOnRoof(uint8_t *rdram, uint32_t fighter, bool onIt);
    float roofHeight();
    // A fighter on the roof with its hips within `reach` in from the roof's edge and the stick out through it: that
    // edge's outward normal and the hips' place (the climb down starts there)
    bool roofEdge(uint8_t *rdram, uint32_t fighter, float reach, float &nx, float &nz, float &x, float &z, CageSide &side);
    // Triangle on the roof at a hole's rim with the stick toward the hole: the climb down through it (crouch, over the
    // rim into a hang, a dangle, the drop into the ring, the landing; state 102). True: started
    bool holeClimbDown(uint8_t *rdram, uint32_t fighter);
    // For the computer: the place on the roof by an open hole's rim nearest (x, z) to climb down through it from ((nx, nz)
    // the way down into the hole); false: no hole open
    bool holeClimbPlace(float x, float z, float &gx, float &gz, float &nx, float &nz);
    // For the computer (stage 5b-3): the place on the strip outside to climb from that is nearest (x, z) (in front of a
    // wall piece, not by the door; (nx, nz) the piece's outward normal); the place on the roof by its edge nearest
    // (x, z), clear of its corners, within the climb down's reach ((nx, nz) the edge's outward normal)
    bool climbPlace(float x, float z, float &gx, float &gz, float &nx, float &nz);
    bool roofEdgePlace(float x, float z, float &gx, float &gz, float &nx, float &nz);
    // The door's middle on the strip outside, in front of it (false: no door)
    bool doorOutside(float &x, float &z);
    // Two places round the cell (on the strip outside, or on the roof above it) joined by a walk on the strip: false when
    // the strip is cut between them both ways round (six sides: its two side corners too near the outside walls for a
    // body, so the door's half and the back half)
    bool stripJoined(float ax, float az, float bx, float bz);
    // The cell in the way of a walk from one fighter to the other: on two sides, its wall between them (not the broken
    // doorway); both outside, a straight walk would catch it (its corner, with the body's width)
    bool wayBlocked(uint8_t *rdram, uint32_t a, uint32_t b);
    // What a computer on the floor does next to reach a place (goalX, goalZ) on a side of the cell (goalSide): walk to
    // (toX, toZ) (straight when nothing is in the way, else round the cell's corners on the inside floor or the strip
    // outside, by the door to the other side); break the door (the stick and cross toward (toX, toZ)); or wait (no way:
    // the door shut from outside, no door). `turn` and `leg` are the caller's, kept between pictures (0 at the start):
    // which way round it is going, and which part of the way
    // Over: no walk reaches it (the strip outside cut, on six sides at its two side corners: the goal, or the door, on
    // the other half): over the cell's roof is the way
    enum class CpuWay { Walk, BreakDoor, Wait, Over };
    CpuWay cpuWay(uint8_t *rdram, uint32_t fighter, float goalX, float goalZ, int goalSide, int &turn, int &leg, float &toX,
                  float &toZ);
    // The match's start, after the cage's (vendetta_cage_climb.cpp sets state 102's routine for a cage match): in a cell
    // match state 102 is the door's shake
    void stateTableForMatch(uint8_t *rdram);
}
