// The port's own cheats: invincibility and unlimited ammo, for the player and in the campaign alone.
//
// The game has switches of its own for both (0x4814B4 and 0x4814B5, and flag 0x40 of the player), but its scripts and its
// profile change them too, so they are left as they are and the cheats act where health and ammo are taken.
#include "game/cheats.h"

#include <bit>
#include <cstdlib>
#include <cstring>

#include "core/log.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

bool g_ge_invincible = false;
bool g_ge_unlimited_ammo = false;

using kernel::R32;
using kernel::W32;

constexpr uint32_t kSession = 0x4DD8E8;   // -> what 0xAC670 returns: how the game is connected, 2 and 3 over a network
constexpr uint32_t kSessionGame = 0x288;  // -> the game being played
constexpr uint32_t kGameMode = 0x23C;     // 4 = multiplayer
constexpr uint32_t kPlayerFlags = 0x240;
constexpr uint32_t kFlagInvincible = 0x40;  // the damage code leaves health alone, and the knock of explosions out

bool CheatsCampaign() {
    const uint32_t session = R32(kSession);
    if (!session || R32(session) == 2 || R32(session) == 3) return false;
    const uint32_t game = R32(session + kSessionGame);
    return game && R32(game + kGameMode) != 4;
}
static bool Invincible() { return g_ge_invincible && CheatsCampaign(); }
static bool UnlimitedAmmo() { return g_ge_unlimited_ammo && CheatsCampaign(); }
static float Arg(const X86Context& ctx, int i) { return std::bit_cast<float>(R32(ctx.esp + 4 + 4 * i)); }

static const bool g_trace = std::getenv("GE_TRACE_CHEATS") != nullptr;  // for testing

// ---- Invincibility
// 0x168060 (this = player; hit, result; ret 8) takes a hit off armour, then health.
static int g_in_hit = 0;

X86_EXTERN_FUNC(__imp__sub_00168060);
X86_FUNC(sub_00168060) {
    const uint32_t flags = ctx.ecx + kPlayerFlags;
    const bool on = Invincible();
    const bool set = on && !(R32(flags) & kFlagInvincible);
    if (g_trace) LOGR("cheats: hit of %.1f on %08X, invincible %d", std::bit_cast<float>(R32(R32(ctx.esp + 4) + 0x30)), ctx.ecx, on);
    if (set) W32(flags, R32(flags) | kFlagInvincible);
    g_in_hit += on;
    __imp__sub_00168060(ctx, base);
    g_in_hit -= on;
    if (set) W32(flags, R32(flags) & ~kFlagInvincible);
}

// 0x164350 and 0x1644F0 (this = player; change, show it; ret 8) change the two kinds of armour. A hit takes none.
X86_EXTERN_FUNC(__imp__sub_00164350);
X86_FUNC(sub_00164350) {
    if (g_in_hit && Arg(ctx, 0) < 0) return kernel::Return(ctx, 0, 2);
    __imp__sub_00164350(ctx, base);
}

X86_EXTERN_FUNC(__imp__sub_001644F0);
X86_FUNC(sub_001644F0) {
    if (g_in_hit && Arg(ctx, 0) < 0) return kernel::Return(ctx, 0, 2);
    __imp__sub_001644F0(ctx, base);
}

// 0x167550 (this = player; change, hit, show it, ?; ret 16) changes health, for falls as well. The game kills with exactly
// -500, in a pit or when a mission has to end: that stays, or the level could not go on.
constexpr float kKill = -500.0f;

X86_EXTERN_FUNC(__imp__sub_00167550);
X86_FUNC(sub_00167550) {
    const float change = Arg(ctx, 0);
    const bool skip = change < 0 && change != kKill && Invincible();
    if (g_trace && change < 0) LOGR("cheats: health %.1f on %08X from %08X%s", change, ctx.ecx, R32(ctx.esp), skip ? ", kept" : "");
    if (skip) return kernel::Return(ctx, 0, 4);
    __imp__sub_00167550(ctx, base);
}

// ---- Unlimited ammo
// 0x16A3F0 (this = player; ammo type, change, most, may pass it; ret 16, returns the new amount) changes the ammo carried.
// Reloads, thrown grenades and discharges take from it.
X86_EXTERN_FUNC(__imp__sub_0016A3F0);
X86_FUNC(sub_0016A3F0) {
    const int32_t change = int32_t(R32(ctx.esp + 8));
    const bool keep = change < 0 && UnlimitedAmmo();
    if (g_trace) LOGR("cheats: ammo %08X %+d from %08X%s", R32(ctx.esp + 4), change, R32(ctx.esp), keep ? ", kept" : "");
    if (keep) W32(ctx.esp + 8, 0);
    __imp__sub_0016A3F0(ctx, base);
}

// 0x1F6670 (this = weapon) says whether the weapon has unlimited ammo, for the HUD and for a reload cut short
X86_EXTERN_FUNC(__imp__sub_001F6670);
X86_FUNC(sub_001F6670) {
    __imp__sub_001F6670(ctx, base);
    if (UnlimitedAmmo()) ctx.eax = 1;
}

// The weapons in hand get a magazine to load when none is left, so the cheat also
// helps when the grenades are all thrown. (An empty gun the game throws away by itself.)
constexpr uint32_t kHands[] = {0x254, 0x260};  // player: -> what each hand holds
constexpr uint32_t kGetWeapon = 0x254;         // its virtual function for the weapon
constexpr uint32_t kWeaponData = 0x1D0;        // weapon: -> +4 magazine (short), +0xC ammo type, +0x68 most carried (short)

void CheatsLook(X86Context& ctx) {
    static uint32_t n = 0;
    if (g_trace && n % 600 == 0) LOGR("cheats: session %u, mode %u", R32(R32(kSession)), R32(R32(R32(kSession) + kSessionGame) + kGameMode));
    if (n++ % 30 || !UnlimitedAmmo()) return;
    const uint32_t player = ctx.ecx;
    auto call = [&](uint32_t self, uint32_t fn, std::initializer_list<uint32_t> args) {
        ctx.ecx = self;
        return kernel::CallGuest(ctx, fn, args);
    };
    for (const uint32_t hand : kHands) {
        const uint32_t held = R32(player + hand);
        const uint32_t weapon = held ? call(held, R32(R32(held) + kGetWeapon), {}) : 0;
        const uint32_t data = weapon ? R32(weapon + kWeaponData) : 0;
        if (!data) continue;
        const uint32_t type = R32(data + 0xC);
        const int32_t magazine = int16_t(R32(data + 4)), most = int16_t(R32(data + 0x68));
        if (magazine <= 0 || !(call(player, 0x167DA0, {type}) & 0xFF)) continue;  // it uses none
        const int32_t left = int32_t(call(player, 0x167DD0, {type}));
        if (left < magazine) call(player, 0x16A3F0, {type, uint32_t(magazine - left), uint32_t(most), 0});
    }
    ctx.ecx = player;
}
