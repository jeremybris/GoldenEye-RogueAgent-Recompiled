// The game's own cheat codes as switches. A code entered on the Extras page marks an entry of the cheat list as used, for
// good; one entered on the pause page fills something up once or flips a flag. Here each lasts as long as its row is on.
#include <bit>
#include <cmath>
#include <cstdlib>

#include "core/log.h"
#include "game/cheats.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

using kernel::G;
using kernel::R16;
using kernel::R32;
using kernel::W32;

CheatCode g_cheat_codes[kCheatCodes] = {
    {"FULL HEALTH AND ARMOR", "cheat_code_full_health", false},
    {"PAINTBALL MODE (MULTIPLAYER)", "cheat_code_paintball", false},
    {"FULL GOLDENEYE ENERGY", "cheat_code_goldeneye", false},
    {"ALL EYE POWERS", "cheat_code_eye_powers", false},
    {"ALL LEVELS AND MULTIPLAYER EXTRAS", "cheat_code_all_levels", false},
    {"ALL MULTIPLAYER SKINS", "cheat_code_all_skins", false},
    {"ONE LIFE MODE", "cheat_code_one_life", false},
};

static bool On(int code) { return g_cheat_codes[code].on; }

// ---- The Extras page's codes, and the eye powers
constexpr uint32_t kCheatList = 0x4DD868;  // -> {first, end} of pointers to {used, action, id}
constexpr struct { int code; uint32_t id; } kListed[] = {{kAllLevels, 0}, {kOneLife, 1}, {kPaintball, 2}, {kAllSkins, 4}};
constexpr uint32_t kEyePowersFlag = 0x4814C6;  // byte: every power, whatever the mission gives
constexpr uint32_t kMainObject = 0x487B68;
constexpr uint32_t kMatchRules = 0x611C;  // of the next multiplayer match
constexpr uint32_t kPaintballRule = 0x200;

void CheatCodesFrame() {
    static bool applied[kCheatCodes] = {};
    const uint32_t list = R32(kCheatList), game = R32(kMainObject);
    if (!list || !game) return;  // still starting
    for (const auto& [code, id] : kListed) {
        const bool on = On(code);
        if (!on && !applied[code]) continue;  // left to the game: the code can still be entered
        for (uint32_t p = R32(list); p != R32(list + 4); p += 4)
            if (const uint32_t cheat = R32(p); cheat && R32(cheat + 8) == id) W32(cheat, on);
        if (code == kPaintball) W32(game + kMatchRules, on ? R32(game + kMatchRules) | kPaintballRule : R32(game + kMatchRules) & ~kPaintballRule);
        applied[code] = on;
    }
    const bool eyes = On(kEyePowers) && CheatsCampaign();
    if (eyes || applied[kEyePowers]) G<uint8_t>(kEyePowersFlag) = eyes;
    applied[kEyePowers] = eyes;
}

// ---- All levels
// The code also writes the last mission into the profile as the furthest one reached. Here only the menus' scripts see it
// there, so the profile keeps the player's own progress.
constexpr uint32_t kProfileSize = 0x1038, kProfileSlot = 0x6314;
constexpr uint32_t kProgress = 0x40;                            // bits 12-17: the furthest mission, 18-23: the one to go on with
constexpr uint32_t kMissions = 0xF10, kMissionCount = 25;       // 4 bytes each: bits 0-2 the campaign, 3-9 the mission
constexpr uint32_t kProgressBits = 0x3F000, kProgressShift = 12, kNextBits = 0xFC0000, kNextShift = 18;

static uint32_t Profile(uint32_t player) {
    const uint32_t game = R32(kMainObject);
    return game + G<int8_t>(game + kProfileSlot + player) * kProfileSize;
}

// 0x1C9610 (this = UI, +0x338 the player; variable, value out; ret 8) writes what a menu's script asks about the profile
X86_EXTERN_FUNC(__imp__sub_001C9610);
X86_FUNC(sub_001C9610) {
    const uint32_t profile = Profile(R32(ctx.ecx + 0x338)), at = profile + kProgress, kept = R32(at);
    uint32_t last = 0;
    while (last < kMissionCount && (R16(profile + kMissions + 4 * last) & 0x3FF) != (1 | 11 << 3)) last++;
    const bool all = On(kAllLevels) && last < kMissionCount;
    if (all) W32(at, (kept & ~kProgressBits) | last << kProgressShift);
    __imp__sub_001C9610(ctx, base);
    if (all) W32(at, (R32(at) & ~kProgressBits) | (kept & kProgressBits));
}

// 0xB1600 (profile, player; ret 8) notes the mission being played as the furthest one, 0xB1690 (the same) as the one to go
// on with. Neither is kept for one the player could not have reached yet.
X86_EXTERN_FUNC(__imp__sub_000B1600);
X86_FUNC(sub_000B1600) {
    const uint32_t at = Profile(R32(ctx.esp + 8)) + kProgress, kept = R32(at) & kProgressBits;
    __imp__sub_000B1600(ctx, base);
    const uint32_t now = R32(at) & kProgressBits;
    if (On(kAllLevels) && now > kept + (1 << kProgressShift)) W32(at, (R32(at) & ~kProgressBits) | kept);
}

X86_EXTERN_FUNC(__imp__sub_000B1690);
X86_FUNC(sub_000B1690) {
    const uint32_t at = Profile(R32(ctx.esp + 8)) + kProgress, kept = R32(at) & kNextBits;
    __imp__sub_000B1690(ctx, base);
    const uint32_t now = R32(at);
    if (On(kAllLevels) && (now & kNextBits) >> kNextShift > (now & kProgressBits) >> kProgressShift)
        W32(at, (now & ~kNextBits) | kept);
}

// ---- Full health and armor, full goldeneye energy
// What the codes do once, done whenever something is missing.
constexpr uint32_t kHeal = 0x168620, kFillArmor = 0x167510;  // this = player
constexpr uint32_t kPlayerTuning = 0xE0;                      // -> +0xB4 most health, +0xC0 most armor
constexpr uint32_t kMostArmor = 0x498;                        // below 0 until first asked for
constexpr uint32_t kEnergy = 0xF34, kMostEnergy = 0x4EA070;

static float F(uint32_t at) { return std::bit_cast<float>(R32(at)); }

void CheatCodesLook(X86Context& ctx) {
    if (!On(kFullHealth) && !On(kGoldeneye)) return;
    if (!CheatsCampaign()) return;
    const uint32_t player = ctx.ecx;
    auto call = [&](uint32_t self, uint32_t fn, std::initializer_list<uint32_t> args) {
        ctx.ecx = self;
        return kernel::CallGuest(ctx, fn, args);
    };
    if (On(kGoldeneye)) W32(player + kEnergy, R32(kMostEnergy));
    if (On(kFullHealth)) {
        // as the game's own readers of both go
        const uint32_t part = player + 0x10;
        const uint32_t body = R32(call(part, R32(R32(part) + 0x78), {}) + 0x1C);
        const uint32_t life = call(body, R32(R32(body) + 0xC), {});  // health, armor
        const uint32_t tuning = R32(player + kPlayerTuning);
        const float most_armor = F(player + kMostArmor) < 0 ? F(tuning + 0xC0) : F(player + kMostArmor);
        if (F(life) > 0) {  // the dead stay dead
            if (F(life) < F(tuning + 0xB4)) call(player, kHeal, {});
            if (F(life + 4) < most_armor) call(player, kFillArmor, {});
        }
        static const bool trace = std::getenv("GE_TRACE_CHEATS") != nullptr;
        static uint32_t n = 0;
        if (trace && n++ % 300 == 0) LOGR("cheats: health %.1f of %.1f, armor %.1f of %.1f", F(life), F(tuning + 0xB4), F(life + 4), most_armor);
    }
    ctx.ecx = player;
}
