// Centered Crosshair. The game draws the world through a sheared camera: the point looked at, with the crosshair on it, is
// a third of the way down the screen, not halfway. Each view keeps that shift, and the camera, the crosshair and the HUD
// all read it from there, so without it shots still land on the crosshair. Scopes raise their frame to the same
// height with a number of their own, in pixels of a 640x480 screen; the eye powers ask for that too, though nothing moves.
#include "game/crosshair.h"

#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

using kernel::G;
using kernel::R32;

bool g_ge_centered_crosshair = false;

constexpr uint32_t kViews = 0x4DE070, kViewSize = 0x80, kViewCount = 10;
constexpr uint32_t kViewShift = 0x14, kViewChanged = 0x71;  // of half the view's height; byte: rebuild the matrix
constexpr float kShift = -0.333f;
constexpr uint32_t kScopeRaise = 0x40A1F4, kEyeRaise = 0x46F544;  // read when a scope comes up or an eye power starts
constexpr float kRaise = -80.0f;

void CrosshairFrame() {
    static bool centered[kViewCount] = {}, raised = true;
    const bool on = g_ge_centered_crosshair;
    for (uint32_t i = 0; i < kViewCount; ++i) {
        const uint32_t view = kViews + i * kViewSize;
        float& shift = G<float>(view + kViewShift);
        // the game sets the shift again with every level; a scene that turns it off itself is left alone
        if (on ? shift != kShift : !centered[i]) continue;
        if (on || shift == 0.0f) {
            shift = on ? 0.0f : kShift;
            G<uint8_t>(view + kViewChanged) = 1;
        }
        centered[i] = on;
    }
    if (raised == !on) return;
    raised = !on;
    G<float>(kScopeRaise) = G<float>(kEyeRaise) = on ? 0.0f : kRaise;
}

// 0x1DA2D0 (this = the eye's frame on the HUD; time on the stack; ret 4) moves the frame to its place each frame. A scope
// that is up while the setting changes gets the new place.
constexpr uint32_t kFrameZoom = 0x11C, kFrameRaise = 0x134;

X86_EXTERN_FUNC(__imp__sub_001DA2D0);
X86_FUNC(sub_001DA2D0) {
    const uint32_t frame = ctx.ecx;
    if (R32(frame + kFrameZoom) != ~0u) G<float>(frame + kFrameRaise) = G<float>(kScopeRaise);
    __imp__sub_001DA2D0(ctx, base);
}
