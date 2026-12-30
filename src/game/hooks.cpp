// Hooks for GoldenEye: Rogue Agent's default.xbe. A strong definition replaces the recompiled function at that address.
#include <bit>
#include <cstdlib>
#include <cstring>

#include "app/app.h"
#include "app/panel.h"
#include "common/mouse.h"
#include "core/host_file.h"
#include "core/log.h"
#include "game/auto_aim.h"
#include "game/cheats.h"
#include "game/crosshair.h"
#include "game/rumble.h"
#include "game/ui_patch.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

// ---- Intro movies ----------------------------------------------------------------------------------------------------
// 0x19F970 (this = movie name; path out, extension on the stack; ret 8) writes a movie's path and returns whether the
// file is there. The game goes on by itself when a movie is missing, so those to skip are reported missing: the three logos
// and Fort Knox's story intro, and the other missions' intros (data\game.cfg's intro_movie) if asked.
bool g_ge_skip_intro = true;  // settings.toml: skip_intro
bool g_ge_skip_mission_intros = false;  // settings.toml: skip_mission_intros

X86_EXTERN_FUNC(__imp__sub_0019F970);
X86_FUNC(sub_0019F970) {
    const char* name = reinterpret_cast<const char*>(base + ctx.ecx);
    static const bool no_movies = std::getenv("GE_NO_MOVIES") != nullptr;  // for testing: none at all
    bool skip = no_movies;
    if (g_ge_skip_intro)
        for (const char* logo : {"THX", "MGM", "EAG", "FK_IN01"}) skip |= !_stricmp(name, logo);
    if (g_ge_skip_mission_intros) skip |= std::strlen(name) == 7 && !_strnicmp(name + 2, "_IN", 3);  // AE_IN01 and so on
    if (skip) {
        LOGR("movie %s skipped", name);
        uint32_t out;
        std::memcpy(&out, base + ctx.esp + 4, 4);
        base[out] = 0;
        kernel::Return(ctx, 0, 2);
        return;
    }
    __imp__sub_0019F970(ctx, base);
}

// ---- Starting level --------------------------------------------------------------------------------------------------
// 0xAB9A0 (this = level manager; level name; ret 4) picks the level by its section in data\game.cfg. At boot the name
// comes from D:\level.ini, a developer's file the disc does not have. GE_LEVEL=1_3 in the environment stands in for
// it, for testing: the first call alone, so the game's own level changes work as always.
X86_EXTERN_FUNC(__imp__sub_000AB9A0);
X86_FUNC(sub_000AB9A0) {
    static bool first = true;
    uint32_t name;
    std::memcpy(&name, base + ctx.esp + 4, 4);
    const char* level = std::getenv("GE_LEVEL");
    if (first && name && level && *level && std::strlen(level) < 32) {
        LOGR("starting level %s, not %s (GE_LEVEL)", level, reinterpret_cast<char*>(base + name));
        std::strcpy(reinterpret_cast<char*>(base + name), level);  // the caller's 128-byte buffer
    }
    first = false;
    __imp__sub_000AB9A0(ctx, base);
}

// ---- Mouse look ------------------------------------------------------------------------------------------------------
// 0x160F30 (this = the player's view; up/down stick, ?, across stick, their two scales, two raw stick amounts) is the
// look of one frame in play. It ends by turning the view with 0x160BE0 (radians, 1) and tilting it with 0x160DC0
// (radians), which hold the game's own limits: the mouse's part goes in there, past the stick's ramp and dead zone.
constexpr float kRadiansPerCount = 0.04f * 0.017453292f;
constexpr uint32_t kViewClient = 0x105;  // byte: which local player
constexpr uint32_t kViewPitch = 0x1E8;
constexpr uint32_t kViewFlags = 0x240;
constexpr uint32_t kViewOnRails = 0x1080;  // byte: a held view that may still turn a little
constexpr uint32_t kViewNoLook = 0x20201000;
constexpr uint32_t kViewHeld = 0x10000400;

static float g_mouse_across = 0, g_mouse_up = 0;  // radians still to add in this frame's look

X86_EXTERN_FUNC(__imp__sub_00160F30);
X86_FUNC(sub_00160F30) {
    auto f = [&](int i) { float v; std::memcpy(&v, base + ctx.esp + 4 + 4 * i, 4); return v; };
    float dx, dy;
    CheatsLook(ctx);
    CheatCodesLook(ctx);
    GunRumbleLook(ctx);
    mouse::Looked();
    const bool first = base[ctx.ecx + kViewClient] == 0;  // the mouse is player one's
    if (first) mouse::Take(dx, dy);
    const uint32_t flags = kernel::R32(ctx.ecx + kViewFlags);
    const bool look = first && !(flags & kViewNoLook) && (!(flags & kViewHeld) || base[ctx.ecx + kViewOnRails]);
    if (look) {
        const float k = kRadiansPerCount * float(mouse::sensitivity) / 100.0f;
        g_mouse_across = -dx * k;  // the game turns left by a positive step
        g_mouse_up = mouse::invert_y ? dy * k : -dy * k;
    }
    static const bool trace = std::getenv("GE_TRACE_LOOK") != nullptr;
    static uint32_t n = 0;
    if (trace && n++ % 30 == 0)
        LOGR("look %08X from %08X: %.3f %.4f %.3f %.3f %.3f %.3f %.3f flags %08X pitch %.4f mouse %.4f %.4f", ctx.ecx,
             kernel::R32(ctx.esp), f(0), f(1), f(2), f(3), f(4), f(5), f(6), flags,
             std::bit_cast<float>(kernel::R32(ctx.ecx + kViewPitch)), g_mouse_across, g_mouse_up);
    __imp__sub_00160F30(ctx, base);
    g_mouse_across = g_mouse_up = 0;
}

static void AddToStep(uint32_t esp, uint8_t* base, float& amount) {
    float v;
    std::memcpy(&v, base + esp + 4, 4);
    v += amount;
    std::memcpy(base + esp + 4, &v, 4);
    amount = 0;
}

X86_EXTERN_FUNC(__imp__sub_00160BE0);
X86_FUNC(sub_00160BE0) {
    AutoAimStep(ctx.esp);
    if (g_mouse_across != 0) AddToStep(ctx.esp, base, g_mouse_across);
    __imp__sub_00160BE0(ctx, base);
}

X86_EXTERN_FUNC(__imp__sub_00160DC0);
X86_FUNC(sub_00160DC0) {
    AutoAimStep(ctx.esp);
    if (g_mouse_up != 0) AddToStep(ctx.esp, base, g_mouse_up);
    __imp__sub_00160DC0(ctx, base);
}

// ---- Settings in the menus, widescreen -------------------------------------------------------------------------------
// 0x1CFA00 (this = UI manager; command, arguments; ret 8) runs the FSCommands of the menus' scripts. recompMenu,
// recompCheats and recompQuit come from the buttons ui_patch.cpp adds. The game's widescreen flag, a byte of its main object that everything it draws reads each
// frame, follows the port's WIDESCREEN row. The A/V Options page sets it too, from a row the Xbox release does not show.
constexpr uint32_t kMainObject = 0x487B68;
constexpr uint32_t kGameWidescreen = 0x631B;

X86_EXTERN_FUNC(__imp__sub_001CFA00);
X86_FUNC(sub_001CFA00) {
    const char* command = reinterpret_cast<const char*>(base + kernel::R32(ctx.esp + 4));
    if (!std::strncmp(command, kRecompCommand, std::strlen(kRecompCommand))) {
        LOGR("Recomp Settings opened from the menu");
        app::panel::Open();
        kernel::Return(ctx, 1, 2);
        return;
    }
    if (!std::strncmp(command, kCheatCommand, std::strlen(kCheatCommand))) {
        LOGR("Cheat Codes opened from the menu");
        app::panel::Open(kCheatTab);
        kernel::Return(ctx, 1, 2);
        return;
    }
    if (!std::strncmp(command, kQuitCommand, std::strlen(kQuitCommand))) {
        LOGR("Quit Game chosen in the menu");
        app::Quit();
        kernel::Return(ctx, 1, 2);
        return;
    }
    __imp__sub_001CFA00(ctx, base);
}

void WidescreenFrame() {  // game thread, as it reads the controllers
    CheatCodesFrame();
    CrosshairFrame();
    if (const uint32_t game = kernel::R32(kMainObject))
        *static_cast<uint8_t*>(kernel::HostPtr(game + kGameWidescreen)) = app::Widescreen();
}
