// Cutscenes end when A is held for a moment. All of the game's are movies, played by 0x19FCF0, which asks one of the
// functions below each frame whether to go on. The game's own rule stays: a press of START or A ends a movie the profile
// has seen, and none ends a mission's movie the first time.
#include "game/skip.h"

#include <algorithm>
#include <chrono>

#include "core/log.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

using Clock = std::chrono::steady_clock;
constexpr auto kHold = std::chrono::milliseconds(500);

static bool g_down[4] = {}, g_swallow[4] = {};
static Clock::time_point g_since[4], g_movie;
static uint32_t g_reads = 0;

void SkipPad(int port, input::Pad& p) {
    if (port < 0 || port >= 4) return;
    g_reads++;
    const bool down = p.analog[0] >= 0x40;
    if (down && !g_down[port]) g_since[port] = Clock::now();
    g_down[port] = down;
    if (!down) g_swallow[port] = false;
    if (g_swallow[port]) p.analog[0] = 0;
}

// 0x19FCF0 (this = movie; path, the function to ask, another) plays a movie to its end
X86_EXTERN_FUNC(__imp__sub_0019FCF0);
X86_FUNC(sub_0019FCF0) {
    g_movie = Clock::now();
    __imp__sub_0019FCF0(ctx, base);
}

// the answer in al: 0 ends the movie
static void Ask(X86Context& ctx, void (*original)(X86Context&, uint8_t*), uint8_t* base, bool loads = false) {
    const uint32_t movie = kernel::R32(ctx.esp + 4);
    const uint32_t reads = g_reads;
    original(ctx, base);
    if (!(ctx.eax & 0xFF)) return;
    if (reads == g_reads) {  // the game leaves the controllers unread when it would not end the movie
        if (loads) return;   // as the place it leads to is still loading
        const uint32_t eax = ctx.eax, ecx = ctx.ecx;
        ctx.ecx = 0x4E6090;
        kernel::CallGuest(ctx, 0x11D360, {0x3F800000});
        ctx.eax = eax;
        ctx.ecx = ecx;
    }
    const auto now = Clock::now();
    for (int i = 0; i < 4; i++) {
        if (!g_down[i] || now - std::max(g_since[i], g_movie) < kHold) continue;
        LOGR("movie %s skipped: A held", reinterpret_cast<const char*>(base + movie));
        for (int k = 0; k < 4; k++) g_swallow[k] = g_down[k];
        ctx.eax &= ~0xFFu;
        return;
    }
}

X86_EXTERN_FUNC(__imp__sub_000B34D0);  // missions' intros and endings
X86_FUNC(sub_000B34D0) { Ask(ctx, __imp__sub_000B34D0, base); }
X86_EXTERN_FUNC(__imp__sub_000DDAC0);  // in a mission
X86_FUNC(sub_000DDAC0) { Ask(ctx, __imp__sub_000DDAC0, base); }
X86_EXTERN_FUNC(__imp__sub_000EB240);  // in a mission, on the way to another place
X86_FUNC(sub_000EB240) { Ask(ctx, __imp__sub_000EB240, base, true); }
X86_EXTERN_FUNC(__imp__sub_001CC020);  // from the menus
X86_FUNC(sub_001CC020) { Ask(ctx, __imp__sub_001CC020, base); }
