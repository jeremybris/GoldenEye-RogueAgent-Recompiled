// Field of View. 0x15C3F0 (this = player; returns half the angle across a 4:3 screen, in degrees, in st0) is asked by the
// player's camera each frame. Beside the current angle the player keeps the plain one: a scope, or a scene that moves
// the view, makes the two differ, and is left as the game has it.
#include "game/field_of_view.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "core/log.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

using kernel::G;
using kernel::R32;

uint32_t g_ge_field_of_view = kOriginalFov;

constexpr uint32_t kPlayerFov = 0x1F4, kPlayerPlainFov = 0x544;
constexpr uint32_t kSceneKeeps = 0x91434;  // returns here: a scene notes the angle, and sets it again when it ends
constexpr float kRadians = 0.017453292f;

static float Widened(float half) {
    const float asked = float(std::clamp(g_ge_field_of_view, kMinFov, kMaxFov));
    const float k = std::tan(asked * 0.5f * kRadians) / std::tan(float(kOriginalFov) * 0.5f * kRadians);
    return std::atan(std::tan(half * kRadians) * k) / kRadians;
}

X86_EXTERN_FUNC(__imp__sub_0015C3F0);
X86_FUNC(sub_0015C3F0) {
    float& fov = G<float>(ctx.ecx + kPlayerFov);
    const float game = fov, plain = G<float>(ctx.ecx + kPlayerPlainFov);
    static const bool trace = std::getenv("GE_TRACE_FOV") != nullptr;
    static uint32_t n = 0;
    const bool widen = g_ge_field_of_view != kOriginalFov && game == plain && R32(ctx.esp) != kSceneKeeps;
    if (widen) fov = Widened(game);
    if (trace && n++ % 60 == 0) LOGR("fov %08X from %08X: %.3f plain %.3f, now %.3f", ctx.ecx, R32(ctx.esp), game, plain, fov);
    __imp__sub_0015C3F0(ctx, base);
    fov = game;
}
