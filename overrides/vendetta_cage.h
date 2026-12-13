// Def Jam Vendetta (USA, SLUS-20639) - the cage match: the rules a Battle match is played by, as Choose Match's second
// step sets them (vendetta_cage_menu.cpp) or a test match's file does (vendetta_testmatch.cpp).
// Copied into ps2xRuntime/src/runner/ by tools/sync_generated.py; edit this file in the repo's overrides/ folder.
#pragma once

#include <cstdint>
#include <filesystem>

class PS2Runtime;
struct R5900Context;

namespace vendetta_cage
{
    // The ways a Battle match is won: a cage match's, or a normal match's (its pins, submissions, knockouts and rope
    // breaks as chosen; all on = the game's own rule word 0x5F, nothing changed). Defaults: a cage match's (a normal
    // match's are normalRules()).
    struct Rules
    {
        bool cage = false;
        bool cell = false;          // Hell in a Cell (vendetta_cell.cpp): a normal match's ways to win, the cell round
                                    // the floor, tag partners both in the ring; never cage, never escape
        bool tornado = false;       // a tornado tag match (tag only): both partners in the ring, no tags (rule bit 0x20)
        bool escape = true;         // climbing out of the cage wins
        bool pin = false;           // pins win (rule bit 0x4)
        bool submission = false;    // submissions win (rule bit 0x2)
        bool tko = false;           // knockouts win (rule bit 0x1)
        bool ropeBreaks = true;     // a pin or a hold is broken at the ropes (rule bit 0x10)

        // Rope breaks in the match: the choice counts only while pins or submissions do (a rope break ends a pin and a
        // hold alike). With both off a rope break would only cut short a hold that can't win, so the match has none
        // whatever the choice was left on.
        bool ropeBreaksOn() const { return (pin || submission) && ropeBreaks; }
    };
    // a normal match as the game plays it: every way to win on, rope breaks on (a tornado tag match: the same, tornado)
    inline Rules normalRules()
    {
        Rules r;
        r.cage = false;
        r.cell = false;
        r.tornado = false;
        r.escape = false;
        r.pin = r.submission = r.tko = true;
        r.ropeBreaks = true;
        return r;
    }

    // The match's rule halfword 0x2361CC (the match block 0x2361C8 + 4). Every match set-up writes all of it (Battle
    // FUN_00140298, Survival FUN_00145630, Story FUN_00187e28), and a rematch keeps it. Its bits 0x0200-0x8000 are read
    // and written by nothing in the game: the cage's own two live there, so they never reach Story or Survival.
    constexpr uint32_t kRuleWord = 0x2361CCu;
    constexpr uint16_t kRuleKO = 0x0001u, kRuleSubmission = 0x0002u, kRulePin = 0x0004u, kRuleRopeBreaks = 0x0010u,
                       kRuleTagBothIn = 0x0020u; // with match kind 2: both partners start in the ring, no tags
    constexpr uint16_t kRuleCage = 0x8000u, kRuleEscape = 0x4000u;
    // Hell in a Cell (vendetta_cell.cpp): a bit of its own, so nothing that keeps a cage match's fighters in the ring
    // (all of it tests kRuleCage) runs in a cell
    constexpr uint16_t kRuleCell = 0x1000u;
    // Battle's tornado tag (with kRuleTagBothIn): Story's tag fights have both partners in too but not this, so only
    // Battle's tornado tag gets the tag cage match's intros (vendetta_cage_intros.cpp)
    constexpr uint16_t kRuleTornado = 0x2000u;

    // The cage's clips go by the numbers they had in the game they were converted from (3203 getting on, ...). One more is
    // made by the loader from 3204 (hanging): the hang at the rope hold, the lowest foot on the top rope, which its
    // playback record bends to that foot (vendetta_animations.cpp, vendetta_cage_climb.cpp).
    constexpr uint32_t kHangOnRopeClip = 0x13204u;

    // The test match (--test-match): these rules for its own match set-up instead of the menu's (once: a rematch keeps
    // the rule word).
    void setTestRules(const Rules &rules);

    // The walls (vendetta_cage.cpp). Each match's start (FUN_00119d70, before it runs): the walls are made again at its
    // first search.
    void matchStarting();
    // Every list of walls the fight's two wall searches take (vendetta_ring.cpp's hooks): `gameList` the one the game's
    // code asked for, `list` the one the ring gives for it. Returns the list to search: in a cage match the floor's have
    // the cage in front, and every list's walls have the cage's permissions.
    uint32_t walls(uint8_t *rdram, uint32_t fighter, uint32_t gameList, uint32_t list);

    // The cage drawn (vendetta_cage_draw.cpp). Each match's start: its pictures made (in the loading screen); each
    // picture: the ring's draw starting (FUN_001a2de8, its $a0 the camera matrix) and the ring drawn (FUN_001a2cf8's start,
    // the cage drawn then), both from vendetta_ring.cpp's hooks.
    void prepareDraw(uint8_t *rdram, PS2Runtime &runtime);
    void ringDrawing(uint8_t *rdram, uint32_t cameraMatrix);
    void drawCage(uint8_t *rdram, PS2Runtime &runtime);
    // The arena's own colour for the cage and for Hell in a Cell's cell (arena.json's "cage" and "cell"; each r, g, b from
    // 0 to 255, 128 the steel's picture as it is), or null: as it is. Given at every arena's set-up (vendetta_arenas.cpp).
    void setArenaColours(const float *cage, const float *cell);
    // The cage's files (its model cage4.vcage / cage6.vcage, its clips in animations\, its cage.json): <the game's
    // folder>\standard\cage\, the standard cage, copied there by the setup from the repository's standard\cage\ (as the
    // standard arenas are; a cage of a mod's own will come through a project, as arenas do).
    std::filesystem::path cageFolder();
    // Which way a step from the world place (x, y, z) along (dx, dz) goes across the screen, by the last picture's camera
    // (both ends projected as the cage's own points are): sign +1 right, -1 left; false before a picture, or with the
    // place behind the camera.
    bool screenSide(float x, float y, float z, float dx, float dz, float &sign);
    // How much the way (dx, dz) runs into the screen, by the last picture's camera: |cos| of its angle with the camera's
    // look on the floor (1 = straight into the screen, a wall along it seen edge on; 0 = straight across); false before
    // a picture.
    bool intoScreen(float dx, float dz, float &into);
    // Where the world place (x, y, z) is across the screen, by the last picture's camera: pan -1 the left edge, 0 the
    // middle, +1 the right edge (held there beyond); false before a picture, or with the place behind the camera.
    bool screenPan(float x, float y, float z, float &pan);
    // Hell in a Cell: a whipped runner has just crashed into the cell's wall (vendetta_cell.cpp sees the crash start):
    // cell.json's "wall sounds" started now, on the hit (vendetta_cage_sounds.cpp); the crash's heavy fall after it is
    // then not played
    void cellWallCrash(uint8_t *rdram, uint32_t player);

    // This match is a cage match (the rule word's 0x8000).
    bool cageMatch(uint8_t *rdram);
    // The climb (vendetta_cage_climb.cpp). Each match's start (before the game's init): the climb's state set up for a
    // cage match. climbing: the fighter is on the cage.
    void climbMatchStarting(uint8_t *rdram, PS2Runtime &runtime);
    bool climbing(uint8_t *rdram, uint32_t fighter);
    // Hell in a Cell: state 102 is the cell's (the door's shake); its routine asks this first, each picture: a climber on
    // the cell's wall, or one shaking a climber off it, is played here (true: handled, the routine's end made)
    bool cellClimbState(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime);
    // A team member over the top waiting outside (tag and handicap): out of play, so the fight camera leaves it out
    // (vendetta_camera.cpp); anyoneWaiting: one of them this match
    bool waitingOutside(uint8_t *rdram, uint32_t fighter);
    bool anyoneWaiting(uint8_t *rdram);
    // A move's rope window (FUN_00131848's type) for this fighter skipped: any while it is on the cell's roof; a dive
    // from the cage's top while it is above the mat (its take-off's windows would pull the top rope up to the feet), but
    // never the ring shaking (6)
    bool skipRopeWindow(uint8_t *rdram, uint32_t fighter, uint32_t type);
    // The escape's result lists ({a fighter's +0x30 ...} each, the last -1) written into the cage's own store area, for
    // the game's result routine (FUN_00135BB8): their guest addresses; false without the area.
    bool resultLists(const int32_t *winners, int winnerCount, const int32_t *losers, int loserCount, uint32_t &winnersAt,
                     uint32_t &losersAt);
    // VENDETTA_CAGECLIMBLOG=2: the pictures after a landing, logged (from walls, every fighter every picture)
    void climbWatch(uint8_t *rdram, uint32_t fighter);

    // Leaving by the door (vendetta_cage_leave.cpp). In a cage, tag and handicap are last man wins: someone pinned,
    // submitted or knocked out who is not the team's last still in the ring is out of the match while it goes on. The
    // game takes that wrestler over: up from the mat (a knockout after a wait), the walk to the ropes in front of the
    // cage's door, the door swinging open, out through the ropes and down through the doorway to the floor, the door
    // shut again, and standing beside it facing the ring, waiting as one over the top for the team does. All against
    // all is first man wins: the first fall ends the match.
    void leaveMatchStarting();
    // out by a fall this match (on the way out or outside): not a team-mate still in the ring, not to be targeted
    bool outByFall(uint8_t *rdram, uint32_t fighter);
    // The climb's state for one waiting outside asks, each picture: the walk from the doorway to its place beside the
    // door. Moves the fighter; the clip to play as the routine's last call (0: none), its flags.
    uint32_t leaveAside(uint8_t *rdram, uint32_t fighter, uint32_t &flags);
    // (vendetta_cage_climb.cpp) a fighter on the floor outside made to wait there as one over the top for the team does
    // (out of play, the climb's state, out of reach, not targeted, left out by the fight camera); notTargeted: everyone
    // targeting this fighter given someone still in the ring
    void waitOutside(uint8_t *rdram, uint32_t fighter);
    void notTargeted(uint8_t *rdram, uint32_t fighter);
    // The cage's door (vendetta_cage_draw.cpp): where the model's file says it is, for the cage being drawn (the hinge's
    // and the latch's place on the floor plan); false when the model has none. doorTo: the door told to swing open or
    // shut, over so many pictures (it moves as the cage is drawn, so through a match's ending too); doorOpen: how far
    // open it is now, 0 shut to 1 open (the leaf turned 90 degrees outward about its hinges).
    bool door(float &hingeX, float &hingeZ, float &latchX, float &latchZ);
    // (vendetta_cage_intros.cpp) this intro scene is a tag cage match's team A as a handicap pair, turned half round: its
    // camera path is turned half round about the ring's middle when it starts (vendetta_ring.cpp)
    bool introTurnedHalf(uint32_t scene);
    // (vendetta_cage_intros.cpp) this intro scene is a tag cage match's team as a handicap pair: its two clips are made
    // to play together from one place, so on a ring of another shape both are moved by one move (the first's)
    bool introOneMove(uint32_t scene);

    // The computer in a cage match (vendetta_cage_cpu.cpp): each match's start; once a picture (the climb's clock);
    // cpuMayClimb: a computer gets onto the cage only from its own climb (a player always may); cpuTap: a computer's
    // tap this picture of a bar, at the game's kick-out pace for its skill; cpuRestPictures: how long a computer rests
    // on the truss before its button.
    void cpuMatchStarting();
    void cpuEveryPicture(uint8_t *rdram);
    bool cpuMayClimb(uint8_t *rdram, uint32_t fighter);
    bool cpuTap(uint8_t *rdram, uint32_t fighter, int32_t pictures);
    float cpuRestPictures(uint8_t *rdram, uint32_t fighter);
    // (vendetta_cage_climb.cpp) a fighter on the cage that can be shaken now: the side it is on (its outward normal)
    // and its place along it
    bool climberToShake(uint8_t *rdram, uint32_t fighter, float &nx, float &nz, float &along);
    // (vendetta_cage_climb.cpp) a fighter on the cell's wall in a cell match: its hips (x, z), the wall's outward normal,
    // and whether it can be shaken now (not getting on, not on the cell's top)
    bool cellClimber(uint8_t *rdram, uint32_t fighter, float &x, float &z, float &nx, float &nz, bool &canShake);
    // (vendetta_cage_climb.cpp) a computer that came down off the cage to shake a higher climber: true once, when it is
    // off the cage
    bool cpuDroppedToShake(uint8_t *rdram, uint32_t fighter);
    // (vendetta_cage_cpu.cpp) Hell in a Cell: a computer is let onto the cell's wall (from the strip) or off the roof
    // only when its own plan says so (a player always may)
    bool cellCpuMayClimb(uint8_t *rdram, uint32_t fighter);
    // (vendetta_cage_climb.cpp) a fighter on the cell's wall that got there from the roof (on its way down)
    bool cellClimbingDown(uint8_t *rdram, uint32_t fighter);
    // (vendetta_cage_climb.cpp) a fighter on the cage: the side it is on and its place along it
    bool climberSide(uint8_t *rdram, uint32_t fighter, float &nx, float &nz, float &along);
    void doorTo(bool open, float pictures);
    float doorOpen();
    // A cell's door (vendetta_cage_draw.cpp, the cell's model read at the match's start): its hinge's and latch's place;
    // false when the model has none. cellDoorBroken: its broken door drawn instead of the leaf (the .vcage's version 4).
    // doorRattle: the leaf kicked that far open (0 to 1 of the quarter turn) and swinging back shut over so many pictures
    bool cellDoor(float &hingeX, float &hingeZ, float &latchX, float &latchZ);
    float cellDoorTop(); // the leaf's highest point (0: no door)
    void cellDoorBroken(bool broken);
    // The roof's panels that break (the cell's model, version 5): the panel whose box (its whole polygons' x, z) holds
    // (x, z), or -1
    int cellPanelAt(float x, float z);
    // the roof's panel q's box on the floor when whole (x from, to, z from, to); false: no such panel
    bool cellPanelBox(int q, float &x0, float &x1, float &z0, float &z1);
    void doorRattle(float amount, float pictures);
    // (vendetta_cage_climb.cpp) one of the cage's clips posed on this fighter's own skeleton: the hips' farthest place
    // straight ahead or behind (the largest |z| in the clip's own space: x the wrestler's left, z ahead), at which frame,
    // the clip's last frame and, if asked, the hips at its first frame; false when the clip or the model can't be read.
    // setFighterState: a state set as the game's setter sets it.
    bool clipReach(uint8_t *rdram, uint32_t fighter, uint32_t clipNumber, float &reachX, float &reachZ, float &atFrame,
                   float &lastFrame, float *startX = nullptr, float *startZ = nullptr);
    // (vendetta_cage_climb.cpp) one of the cage's clips posed on this fighter's own skeleton up to a frame: how far its
    // body reaches straight ahead and behind (the climb's room points, each with its room from cage.json: the largest
    // z + room and -z + room in the clip's own space); false when the clip or the model can't be read
    bool clipBodyReach(uint8_t *rdram, uint32_t fighter, uint32_t clipNumber, float upToFrame, float &ahead, float &behind);
    // (vendetta_cage_climb.cpp) one of the cage's or the cell's clips posed on this fighter's own skeleton at a frame:
    // the root from the anchor in the clip's own space (across: the wrestler's left, up, ahead), as the climb's rules
    // measure a fall's and a landing's; false when the clip or the model can't be read
    bool clipRoot(uint8_t *rdram, uint32_t fighter, uint32_t clipNumber, float frame, float &across, float &up, float &ahead);
    void setFighterState(uint8_t *rdram, uint32_t fighter, uint32_t state);
    // the way the fighter's body faces now in the world (from its hips), in the facing's degrees
    float bodyFacingNow(uint8_t *rdram, uint32_t fighter);
    // Throws into the cage (vendetta_cage_throw.cpp): triangle with a direction in a grapple. Each match's start;
    // throwState: the climb's state routine asks first, each picture, for a fighter in a throw (true: handled).
    void throwMatchStarting(PS2Runtime &runtime);
    bool throwsReady(); // the cage's throw clips are in this match
    bool throwState(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime, uint32_t fighter);
    // VENDETTA_CAGETHROWLOG=1 (tests): each fighter's state, step, clip and buttons logged as they change (every picture)
    void throwWatch(uint8_t *rdram, uint32_t fighter);
}
