// Auto Aim. The game helps a player's aim in two ways, each frame:
//  - 0x162490 (this = player; time; ret 4) turns the view along with the enemy the crosshair touches. It works out the
//    view that stays on the target and passes the difference to the tilt (0x160DC0) and the turn (0x160BE0) that the look
//    uses. Nothing in the game's menus turns this off.
//  - 0x15FB90 points the shots at the nearest enemy around the crosshair, which is then hidden. That is Auto-Aim in the
//    game's Controller Options, off unless the player turns it on; 0x171340 (this = player; on or off; ret 4) hands the
//    profile's choice to the player each frame.
// Off here, the first still picks its target but turns nothing, and the second is off whatever the profile says.
#include "game/auto_aim.h"

#include <cstdlib>

#include "core/log.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

using kernel::G;

bool g_ge_auto_aim = true;

static const bool g_trace = std::getenv("GE_TRACE_AIM") != nullptr;
static bool g_following = false;  // inside 0x162490

X86_EXTERN_FUNC(__imp__sub_00162490);
X86_FUNC(sub_00162490) {
    g_following = true;
    __imp__sub_00162490(ctx, base);
    g_following = false;
}

void AutoAimStep(uint32_t esp) {
    if (!g_following) return;
    float& step = G<float>(esp + 4);
    if (g_trace && step != 0) LOGR("auto aim turns %.5f%s", step, g_ge_auto_aim ? "" : ", left out");
    if (!g_ge_auto_aim) step = 0;
}

X86_EXTERN_FUNC(__imp__sub_00171340);
X86_FUNC(sub_00171340) {
    static const bool chosen = std::getenv("GE_OWN_AUTO_AIM") != nullptr;  // for testing: as if every profile had it on
    if (chosen) G<uint32_t>(ctx.esp + 4) = 1;
    if (!g_ge_auto_aim) G<uint32_t>(ctx.esp + 4) = 0;
    __imp__sub_00171340(ctx, base);
}
