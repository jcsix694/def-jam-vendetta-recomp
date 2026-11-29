/* Def Jam Vendetta (USA, SLUS-20639) - pieces of a mod wrestler that sway (long hair, tassels, a robe): the sway's
 * rules, one copy for every program that shows it.
 * Copied into ps2xRuntime/src/runner/ by tools/sync_generated.py; edit this file in the repo's overrides/ folder.
 *
 * A swaying piece is a set of points (each a mesh point of the piece, however many copies of it the model's format
 * keeps), the links between them (the piece's edges) and its triangles. Each picture the caller works out where the
 * animation puts every point (its bone weights, in the world) and hands those places over; the rules move the points
 * from where they were the picture before: the speed they carry (Swing), gravity, a pull back toward the animated
 * place by how held each point is (0 free to 1 held: a held point sits exactly on it), the links kept at the lengths
 * the animation gives them this picture, balls the points are pushed out of (the body), the floor, and a small flutter
 * when the piece has been still a while. Then, per point, its place and the turn that takes its animated normal to
 * its swayed one (so every copy keeps its own normal and length, turned alike).
 *
 * Nothing else: no game memory, no files, no logging, no globals. The state between pictures is the caller's (a float
 * array, sway_state_floats(points) long, one per piece per fighter). The game calls the rules every picture (the
 * wrestler draw); another program can build this file into a library (SWAY_DLL defined: the functions exported) and
 * call the same functions.
 *
 * Plain C structs of float and int32_t only, so any language can lay them out; plain C++17 inside. sway_version()
 * changes whenever a struct or a function here changes.
 *
 * Units: the game's (a wrestler about 22 tall, y up); time in the game's pictures (60 a second at full speed): `step`
 * is the game's time step for this picture (1 at full speed, 0 paused, less in slow motion).
 */
#ifndef VENDETTA_SWAY_H
#define VENDETTA_SWAY_H

#include <stdint.h>

#if defined(SWAY_DLL)
#define SWAY_API __declspec(dllexport)
#else
#define SWAY_API
#endif

#define SWAY_VERSION 1

#ifdef __cplusplus
extern "C" {
#endif

/* A swaying piece, as its file gives it (nothing here changes from picture to picture). */
typedef struct SwayPiece
{
    int32_t points;          /* how many points */
    int32_t links;           /* how many links */
    int32_t triangles;       /* how many triangles */
    const float *held;       /* points: 0 (free) to 1 (held: exactly on its animated place) */
    const int32_t *link;     /* links x 2: the two points */
    const int32_t *triangle; /* triangles x 3: the three points */
    float swing;             /* 0 to 100: how much speed it carries (0 trails and settles, 100 swings past and back) */
} SwayPiece;

/* A ball the points are kept out of (a part of the body), this picture, in the world. */
typedef struct SwayBall
{
    float x, y, z, radius;
} SwayBall;

/* This picture. */
typedef struct SwayPicture
{
    float step;              /* the game's time step (1 at full speed, 0 paused) */
    float floor;             /* the floor's height under the fighter */
    int32_t reset;           /* 1: put every point on its animated place, no speed (a match start, a replay pass) */
    int32_t balls;           /* how many balls */
    const SwayBall *ball;
} SwayPicture;

/* What a step did. */
typedef struct SwayResult
{
    int32_t reset;           /* 1: the points were put on their animated places (asked, the first picture, or a jump) */
    float moved;             /* the farthest a free point is from its animated place now (for logging) */
} SwayResult;

SWAY_API int32_t sway_version(void);

/* The floats of a piece's state (the caller keeps them between pictures; zeros = not started). */
SWAY_API int32_t sway_state_floats(int32_t points);

/* One picture: `animated` the points' animated places (points x 3), `state` the piece's state; out: `places` (points x
 * 3) and `turns` (points x 4, a quaternion x, y, z, w: the animated normal of a point turned by it is its swayed
 * normal; may be null). A piece the rules can't use (no points, a link or a triangle naming no point) is handed back on
 * its animated places. */
SWAY_API SwayResult sway_step(const SwayPiece *piece, float *state, const float *animated, const SwayPicture *picture,
                              float *places, float *turns);

#ifdef __cplusplus
}
#endif

#endif
