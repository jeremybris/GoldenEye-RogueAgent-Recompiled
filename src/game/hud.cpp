// The HUD in widescreen. The game lays it out for a 640x480 screen and fits that, as a 4:3 box, into the middle of a wide
// one. What belongs to a side of the box goes to the same side of the screen here; the middle stays. Original HUD in Recomp
// Settings leaves it all in the box.
#include "game/hud.h"

#include <cmath>

#include "kernel/kernel.h"
#include "xdk/hle.h"

using kernel::G;
using kernel::R32;

bool g_ge_original_hud = false;

constexpr uint32_t kMain = 0x487B68, kWidescreen = 0x631B;

// of a part of the HUD: a tree, each placed from the middle of the one above, or from the edge of it by the offset
constexpr uint32_t kX = 0x10, kEdgeX = 0x30, kWidth = 0x44, kScaleX = 0x50, kParent = 0x5C, kChildren = 0x60, kFlags = 0xFC;
constexpr uint32_t kPart = 8;      // of a list's node: the part
constexpr uint32_t kFree = 0x800;  // goes by the whole screen: crosshair, scope lines
constexpr uint32_t kDamageArcs = 0x409CA8;  // lie on a circle around the crosshair
constexpr uint32_t kMessages = 0x40AAC0;    // a multiplayer match's, a wide panel written from its left edge

constexpr uint32_t kMatrix = 0x8F0840, kMiddle = 0x8F0870;  // from the box to pixels of the view: across, its middle
constexpr uint32_t kScreen = 0x488AD0 + 0x4F0, kView = 0x120, kViewWidth = 0x18;
constexpr float kSafe = 0.904f;     // of a wide view's width, what the game keeps to
constexpr float kBox = 3.0f / 4;    // of that, what the box takes
constexpr int kDeep = 16;
constexpr float kSide = 0.5f;       // of half the box: this far from the middle is at a side

static bool Wide() { return !g_ge_original_hud && G<uint8_t>(R32(kMain) + kWidescreen) != 0; }
static float Place(uint32_t part) { return G<float>(part + kX) + G<float>(part + kEdgeX); }

// how much farther out a part goes: only the topmost one at a side, which takes along what is in it
static float Outward(uint32_t part) {
    const float across = G<float>(kMatrix);
    if (!Wide() || (R32(part + kFlags) & kFree) || across <= 0) return 0;
    const float middle = G<float>(R32(R32(kScreen) + kView) + kViewWidth) / 2;  // in pixels, as is the next
    const float half = middle * kSafe, box = half * kBox / across;  // half the box: 320, or 640 in half a screen
    // from the topmost part down to this one: where each is, and how large a unit is in it
    uint32_t parts[kDeep];
    int count = 0;
    for (uint32_t p = part; p; p = R32(p + kParent)) {
        if (count == kDeep) return 0;
        parts[count++] = p;
    }
    float x = 0, scale = 1;
    for (int i = count - 1;; i--) {
        const uint32_t p = parts[i];
        x += Place(p) * scale;
        const bool side = std::fabs(x) >= box * kSide || R32(p) == kMessages;
        if (i == 0) {
            if (!side) return 0;
            break;
        }
        scale *= G<float>(p + kScaleX);
        const float width = G<float>(p + kWidth) * scale;  // 0 of a mere group; a panel stays whole
        if (side || scale <= 0 || R32(p) == kDamageArcs || (width != 0 && width < box * 1.9f)) return 0;
    }
    const float off = (middle - G<float>(kMiddle)) / across;  // a quarter of the screen has its box off the middle
    return (x < 0 ? off - (half / across - box) : off + (half / across - box)) / scale;
}

// 0x1BBFA0 (this = part; matrix) puts a part's place into a matrix
X86_EXTERN_FUNC(__imp__sub_001BBFA0);
X86_FUNC(sub_001BBFA0) {
    float& x = G<float>(ctx.ecx + kX);
    const float was = x, out = Outward(ctx.ecx);
    x += out;
    __imp__sub_001BBFA0(ctx, base);
    x = was;
}

// has a part and all in it work out their corners again. The virtual that does so too, number 4, is for once after loading:
// some parts gather their children in lists there, and with those in twice the eye's powers no longer show which is picked.
static void Refresh(X86Context& ctx, uint32_t part) {
    ctx.ecx = part;
    kernel::CallGuest(ctx, 0x1BB810, {});
    const uint32_t head = R32(part + kChildren);
    for (uint32_t node = R32(head); node != head; node = R32(node)) Refresh(ctx, R32(node + kPart));
}

// 0x1BAB80 (this = a HUD's parts, two lists) draws a HUD. Parts at rest keep their corners, so a change of shape has to
// reach every one, in each of up to four HUDs.
X86_EXTERN_FUNC(__imp__sub_001BAB80);
X86_FUNC(sub_001BAB80) {
    constexpr uint32_t kLists = 4, kListSize = 20;
    static bool wide = false;
    static int left = 0;
    if (wide != Wide()) {
        wide = !wide;
        left = 8;
    }
    if (left) {
        left--;
        const X86Context saved = ctx;
        for (uint32_t list = saved.ecx + kLists; list != saved.ecx + kLists + 2 * kListSize; list += kListSize) {
            const uint32_t head = R32(list);
            for (uint32_t node = R32(head); node != head; node = R32(node)) Refresh(ctx, R32(node + kPart));
        }
        ctx = saved;
    }
    __imp__sub_001BAB80(ctx, base);
}
