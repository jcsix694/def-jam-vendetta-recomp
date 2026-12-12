#pragma once

// Work to be done once a hooked game routine has really returned. The scheduler can leave a routine part way through (its
// turn is over: the C++ call comes back with the program counter still inside the routine) and go on with it later, so
// code placed after the call would run too early, or be left out. callThen runs `post` at once when the routine came back
// to its caller, else from the caller's return address, whose table slot first runs what waits there.

#include "ps2_runtime.h"
#include "ps2_runtime_macros.h"
#include <functional>
#include <mutex>
#include <unordered_map>
#include <utility>
#include <vector>

namespace vendetta_callthen
{
    using Fn = PS2Runtime::RecompiledFunction;
    using Post = std::function<void(uint8_t *, R5900Context *)>;

    struct Pending
    {
        uint32_t ra, sp;
        Post post;
    };

    inline std::mutex g_lock;
    inline std::unordered_map<uint32_t, Fn> g_behind; // a return address's own function, behind ours
    inline std::vector<Pending> g_pending;            // in the order they are to run

    inline void atReturn(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime)
    {
        const uint32_t pc = ctx->pc, sp = getRegU32(ctx, 29);
        std::vector<Pending> run;
        Fn behind = nullptr;
        {
            std::lock_guard<std::mutex> lock(g_lock);
            if (const auto it = g_behind.find(pc); it != g_behind.end())
                behind = it->second;
            for (auto p = g_pending.begin(); p != g_pending.end();)
                if (p->ra == pc && p->sp == sp)
                {
                    run.push_back(std::move(*p));
                    p = g_pending.erase(p);
                }
                else
                    ++p;
        }
        for (Pending &p : run)
            p.post(rdram, ctx);
        if (behind)
            behind(rdram, ctx, runtime);
    }

    inline bool defer(PS2Runtime &runtime, uint32_t ra, uint32_t sp, Post post)
    {
        std::lock_guard<std::mutex> lock(g_lock);
        if (!g_behind.count(ra))
        {
            const Fn behind = runtime.lookupFunction(ra);
            if (!behind || behind == atReturn || !runtime.replaceFunction(ra, atReturn))
                return false;
            g_behind[ra] = behind;
        }
        g_pending.push_back({ra, sp, std::move(post)});
        return true;
    }

    // `fn` called, then `post`. False: the routine was left early and its return can't be waited for (post is lost).
    inline bool callThen(uint8_t *rdram, R5900Context *ctx, PS2Runtime *runtime, Fn fn, Post post)
    {
        const uint32_t ra = getRegU32(ctx, 31), sp = getRegU32(ctx, 29);
        {
            // the same call made again: one left before that never came back is not waited for any more
            std::lock_guard<std::mutex> lock(g_lock);
            std::erase_if(g_pending, [&](const Pending &p) { return p.ra == ra && p.sp == sp; });
        }
        try
        {
            fn(rdram, ctx, runtime);
        }
        catch (...)
        {
            (void)defer(*runtime, ra, sp, std::move(post));
            throw;
        }
        if (ctx->pc == ra && getRegU32(ctx, 29) == sp)
        {
            post(rdram, ctx);
            return true;
        }
        return defer(*runtime, ra, sp, std::move(post));
    }
}
