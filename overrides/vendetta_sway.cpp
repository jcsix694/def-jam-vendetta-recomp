// Def Jam Vendetta (USA, SLUS-20639) - pieces of a mod wrestler that sway: the sway's rules (see vendetta_sway.h).
// Copied into ps2xRuntime/src/runner/ by tools/sync_generated.py; edit this file in the repo's overrides/ folder.
//
// A position-based cloth: each point keeps its last place and the speed it moved at (part of it, by Swing), falls,
// is pulled toward its animated place by how held it is, then the links, the balls and the floor are met by moving the
// points (a few rounds), and the speed is what the point really moved. Held points (held 1) sit on their animated
// places and move nothing else's weight; a link's length is the one the animation gives it this picture, so the
// wrestler's size and any stretch in the weights carry over by themselves.
#include "vendetta_sway.h"

#include <cmath>
#include <cstring>
#include <vector>

namespace
{
    // The numbers (game units and pictures at 60 a second; a wrestler about 22 tall, about 1.85 m)
    constexpr float kGravity = 9.8f * 22.0f / 1.85f / 3600.0f; // a picture's fall in speed (the cell's fall uses it)
    constexpr float kKeepLeast = 0.88f;   // the speed kept a picture at Swing 0: about as damped as a hanging piece can
                                          // be and still come back at once (any less and it creeps back, as in honey)
    constexpr float kKeepMost = 0.985f;   // ... at Swing 100: swings past and back a few times before it settles
    constexpr float kPullMost = 0.30f;    // a picture's pull toward the animated place of a point held 1 short of fully
                                          // (as WrestleMania 19's 0.3 at the top); falls with held squared to 0
    constexpr float kHeldFully = 0.999f;  // held at least this: exactly on the animated place
    constexpr float kLinkStiff = 0.9f;    // how much of a link's error each round takes away (WrestleMania 19's 0.9)
    constexpr int kRounds = 6;            // rounds of links, balls and the floor a step
    constexpr float kMaxSpeed = 2.5f;     // the most a point moves a picture by its own speed (a catch for bad input)
    constexpr float kJump = 8.0f;         // the piece's animated middle moving this far in a picture: a jump, reset
    constexpr float kFloorGap = 0.05f;    // points stay this far above the floor
    constexpr float kStillSpeed = 0.01f;  // every point slower than this a picture: still
    constexpr int kStillPictures = 7;     // still this many pictures: the flutter starts (as Here Comes the Pain)
    constexpr float kFlutter = 0.06f;     // how far the flutter moves a free point to and fro (a shift of its place, never
                                          // of its speed, so it can't build up)
    constexpr float kFlutterTurn = 0.11f; // the flutter's phase a picture

    // The state: a head, then per point its place, its speed and its last animated place
    constexpr int kHead = 8;              // [0] started, [1] still pictures, [2] flutter phase, [3..5] last middle
    constexpr int kPer = 9;

    struct V3
    {
        float x, y, z;
    };
    V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
    V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
    V3 operator*(V3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
    float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
    V3 cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
    float length(V3 a) { return std::sqrt(dot(a, a)); }

    V3 get(const float *f) { return {f[0], f[1], f[2]}; }
    void put(float *f, V3 v)
    {
        f[0] = v.x;
        f[1] = v.y;
        f[2] = v.z;
    }

    bool usable(const SwayPiece *piece, const float *state, const float *animated, const SwayPicture *picture)
    {
        if (!piece || !state || !animated || !picture || piece->points <= 0 || !piece->held)
            return false;
        if ((piece->links > 0 && !piece->link) || (piece->triangles > 0 && !piece->triangle) || piece->links < 0 ||
            piece->triangles < 0 || (picture->balls > 0 && !picture->ball))
            return false;
        for (int32_t n = 0; n < 2 * piece->links; ++n)
            if (piece->link[n] < 0 || piece->link[n] >= piece->points)
                return false;
        for (int32_t n = 0; n < 3 * piece->triangles; ++n)
            if (piece->triangle[n] < 0 || piece->triangle[n] >= piece->points)
                return false;
        return true;
    }

    float held(const SwayPiece *piece, int32_t i)
    {
        const float h = piece->held[i];
        return h != h ? 1.0f : h < 0.0f ? 0.0f : h > 1.0f ? 1.0f : h; // a broken number: held
    }

    V3 middle(const float *animated, int32_t points)
    {
        V3 m{0, 0, 0};
        for (int32_t i = 0; i < points; ++i)
            m = m + get(animated + 3 * i);
        return m * (1.0f / static_cast<float>(points));
    }

    // Each point's normal from the triangles round it (each triangle's, by its area), from `at` (points x 3)
    void normals(const SwayPiece *piece, const float *at, V3 *out)
    {
        for (int32_t i = 0; i < piece->points; ++i)
            out[i] = {0, 0, 0};
        for (int32_t t = 0; t < piece->triangles; ++t)
        {
            const int32_t *k = piece->triangle + 3 * t;
            const V3 a = get(at + 3 * k[0]), b = get(at + 3 * k[1]), c = get(at + 3 * k[2]);
            const V3 n = cross(b - a, c - a);
            for (int j = 0; j < 3; ++j)
                out[k[j]] = out[k[j]] + n;
        }
    }

    // The quaternion (x, y, z, w) turning direction a onto direction b the shortest way (none when either is nothing)
    void turnBetween(V3 a, V3 b, float *q)
    {
        const float la = length(a), lb = length(b);
        q[0] = q[1] = q[2] = 0.0f;
        q[3] = 1.0f;
        if (la < 1e-12f || lb < 1e-12f)
            return;
        a = a * (1.0f / la);
        b = b * (1.0f / lb);
        const float c = dot(a, b);
        if (c < -0.9999f)
        {
            // opposite: half a turn about any line across a
            V3 axis = cross(a, V3{1, 0, 0});
            if (length(axis) < 1e-3f)
                axis = cross(a, V3{0, 1, 0});
            axis = axis * (1.0f / length(axis));
            q[0] = axis.x;
            q[1] = axis.y;
            q[2] = axis.z;
            q[3] = 0.0f;
            return;
        }
        const V3 axis = cross(a, b);
        const float w = 1.0f + c, n = std::sqrt(w * w + dot(axis, axis));
        q[0] = axis.x / n;
        q[1] = axis.y / n;
        q[2] = axis.z / n;
        q[3] = w / n;
    }

    void reset(const SwayPiece *piece, float *state, const float *animated)
    {
        std::memset(state, 0, sizeof(float) * (kHead + kPer * piece->points));
        state[0] = 1.0f;
        put(state + 3, middle(animated, piece->points));
        for (int32_t i = 0; i < piece->points; ++i)
        {
            float *s = state + kHead + kPer * i;
            put(s, get(animated + 3 * i));
            put(s + 6, get(animated + 3 * i));
        }
    }

    bool broken(const float *state, int32_t points)
    {
        for (int32_t n = 0; n < kHead + kPer * points; ++n)
            if (!std::isfinite(state[n]))
                return true;
        return false;
    }

    // One step of `dt` pictures toward the animated places `target` (points x 3)
    void step(const SwayPiece *piece, float *state, const float *target, const SwayPicture *picture, float dt,
              V3 *start)
    {
        const int32_t n = piece->points;
        const float swing = piece->swing != piece->swing ? 50.0f : piece->swing < 0 ? 0.0f : piece->swing > 100 ? 100.0f
                                                                                                            : piece->swing;
        const float keep = std::pow(kKeepLeast + (kKeepMost - kKeepLeast) * swing / 100.0f, dt);
        const bool flutter = state[1] >= static_cast<float>(kStillPictures);
        const float phase = state[2];
        for (int32_t i = 0; i < n; ++i)
        {
            float *s = state + kHead + kPer * i;
            const V3 x = get(s), aim = get(target + 3 * i);
            start[i] = x;
            const float h = held(piece, i);
            if (h >= kHeldFully)
            {
                put(s, aim);
                continue;
            }
            V3 v = get(s + 3) * keep;
            v.y -= kGravity * dt;
            V3 p = x + v * dt;
            const float pull = 1.0f - std::pow(1.0f - kPullMost * h * h, dt);
            p = p + (aim - p) * pull;
            put(s, p);
        }
        for (int round = 0; round < kRounds; ++round)
        {
            for (int32_t l = 0; l < piece->links; ++l)
            {
                const int32_t a = piece->link[2 * l], b = piece->link[2 * l + 1];
                // each end moves by how free it is; a fully held end not at all
                const float wa2 = held(piece, a) >= kHeldFully ? 0.0f : 1.0f - held(piece, a);
                const float wb2 = held(piece, b) >= kHeldFully ? 0.0f : 1.0f - held(piece, b);
                if (wa2 + wb2 <= 0.0f)
                    continue;
                float *sa = state + kHead + kPer * a, *sb = state + kHead + kPer * b;
                const V3 xa = get(sa), xb = get(sb);
                const V3 d = xb - xa;
                const float len = length(d);
                if (len < 1e-6f)
                    continue;
                const float rest = length(get(target + 3 * b) - get(target + 3 * a));
                const V3 fix = d * ((len - rest) / len * kLinkStiff / (wa2 + wb2));
                put(sa, xa + fix * wa2);
                put(sb, xb - fix * wb2);
            }
            for (int32_t i = 0; i < n; ++i)
            {
                if (held(piece, i) >= kHeldFully)
                    continue;
                float *s = state + kHead + kPer * i;
                V3 x = get(s);
                for (int32_t b = 0; b < picture->balls; ++b)
                {
                    const SwayBall &ball = picture->ball[b];
                    const V3 c{ball.x, ball.y, ball.z};
                    const V3 d = x - c;
                    const float len = length(d);
                    if (len >= ball.radius || ball.radius <= 0.0f)
                        continue;
                    x = len > 1e-6f ? c + d * (ball.radius / len) : V3{c.x, c.y + ball.radius, c.z};
                }
                if (x.y < picture->floor + kFloorGap)
                    x.y = picture->floor + kFloorGap;
                put(s, x);
            }
        }
        float fastest = 0.0f;
        for (int32_t i = 0; i < n; ++i)
        {
            float *s = state + kHead + kPer * i;
            V3 v = (get(s) - start[i]) * (1.0f / dt);
            const float speed = length(v);
            if (speed > kMaxSpeed)
                v = v * (kMaxSpeed / speed);
            put(s + 3, held(piece, i) >= kHeldFully ? V3{0, 0, 0} : v);
            if (held(piece, i) < kHeldFully && speed > fastest)
                fastest = speed;
        }
        // the flutter: each free point shifted by this picture's change of a small to-and-fro, after the speeds are
        // taken, so it moves the place only
        const float next = phase + kFlutterTurn * dt;
        if (flutter)
            for (int32_t i = 0; i < n; ++i)
            {
                const float h = held(piece, i);
                if (h >= kHeldFully)
                    continue;
                float *s = state + kHead + kPer * i;
                const float k = static_cast<float>(i), f = kFlutter * (1.0f - h);
                s[0] += f * (std::sin(next + 0.7f * k) - std::sin(phase + 0.7f * k));
                s[2] += f * (std::cos(0.8f * next + 0.5f * k) - std::cos(0.8f * phase + 0.5f * k));
            }
        state[1] = fastest < kStillSpeed ? state[1] + dt : 0.0f;
        state[2] = std::fmod(next, 6.2831853f);
    }
}

extern "C" {

int32_t sway_version(void)
{
    return SWAY_VERSION;
}

int32_t sway_state_floats(int32_t points)
{
    return points > 0 ? kHead + kPer * points : kHead;
}

SwayResult sway_step(const SwayPiece *piece, float *state, const float *animated, const SwayPicture *picture,
                     float *places, float *turns)
{
    SwayResult result{0, 0.0f};
    if (!usable(piece, state, animated, picture))
    {
        if (piece && animated && places && piece->points > 0)
            std::memcpy(places, animated, sizeof(float) * 3 * piece->points);
        if (piece && turns)
            for (int32_t i = 0; i < piece->points; ++i)
            {
                turns[4 * i] = turns[4 * i + 1] = turns[4 * i + 2] = 0.0f;
                turns[4 * i + 3] = 1.0f;
            }
        result.reset = 1;
        return result;
    }
    const int32_t n = piece->points;
    const V3 now = middle(animated, n);
    const bool jumped = state[0] != 0.0f && length(now - get(state + 3)) > kJump;
    if (state[0] == 0.0f || picture->reset || jumped || broken(state, n))
    {
        reset(piece, state, animated);
        result.reset = 1;
    }
    else if (picture->step > 0.0f)
    {
        // a step longer than a picture is cut into pictures, the animated places eased from the last picture's
        const float s = picture->step;
        const int parts = static_cast<int>(std::ceil(s - 1e-4f));
        const float dt = s / static_cast<float>(parts);
        std::vector<float> target(3 * static_cast<size_t>(n));
        std::vector<V3> start(n);
        for (int k = 1; k <= parts; ++k)
        {
            const float t = static_cast<float>(k) / static_cast<float>(parts);
            for (int32_t i = 0; i < n; ++i)
            {
                const V3 was = get(state + kHead + kPer * i + 6), is = get(animated + 3 * i);
                put(target.data() + 3 * i, was + (is - was) * t);
            }
            step(piece, state, target.data(), picture, dt, start.data());
        }
        for (int32_t i = 0; i < n; ++i)
            put(state + kHead + kPer * i + 6, get(animated + 3 * i));
        put(state + 3, now);
    }
    else
    {
        // paused: everything where it was; the held points on the pose (the same pose while paused)
        for (int32_t i = 0; i < n; ++i)
            if (held(piece, i) >= kHeldFully)
                put(state + kHead + kPer * i, get(animated + 3 * i));
    }
    for (int32_t i = 0; i < n; ++i)
    {
        const V3 x = get(state + kHead + kPer * i);
        if (places)
            put(places + 3 * i, x);
        if (held(piece, i) < kHeldFully)
        {
            const float d = length(x - get(animated + 3 * i));
            if (d > result.moved)
                result.moved = d;
        }
    }
    if (turns)
    {
        std::vector<V3> was(n), is(n);
        std::vector<float> packed(3 * static_cast<size_t>(n));
        for (int32_t i = 0; i < n; ++i)
            put(packed.data() + 3 * i, get(state + kHead + kPer * i));
        normals(piece, animated, was.data());
        normals(piece, packed.data(), is.data());
        for (int32_t i = 0; i < n; ++i)
            turnBetween(was[i], is[i], turns + 4 * i);
    }
    return result;
}

}
