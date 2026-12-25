// Vibration when a gun fires, on the side of the hand that holds it: the left motor for the left hand, the right one for the
// right hand, both for a gun that takes two hands. A shot is seen by the rounds in the gun's magazine going down. A thrown
// grenade is none.
#include "game/rumble.h"

#include <bit>
#include <cstdlib>

#include "core/log.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"

using kernel::R32;

constexpr uint32_t kHands[2] = {0x24C, 0x250};  // player: -> what the right and the left hand hold
constexpr uint32_t kGrenades = 0x260;           // -> its grenades, held in the left hand when no gun is
constexpr uint32_t kGetWeapon = 0x254;          // its virtual function for the weapon
constexpr uint32_t kPadIndex = 0x70;            // the player's virtual function for the controller, 0xFF without one
constexpr uint32_t kWeaponData = 0x1D0;
constexpr uint32_t kDataTwoHanded = 0x119;      // byte
constexpr uint32_t kWeaponLoaded = 0x1EA;       // short: rounds in the magazine

// 0x11CF30 (this = the controllers; controller, effect, motor, strength 0-1, seconds) starts an effect. It is the game's
// own, so its vibration setting and its pause menu keep their say. Effect 13 is a steady push on one motor.
constexpr uint32_t kControllers = 0x4E6090, kStartEffect = 0x11CF30, kSteady = 13;
constexpr uint32_t kControllerSize = 0xBEC, kMotorSize = 0x24, kMotorTime = 0x4C;  // seconds left of its effect
constexpr float kSeconds = 0.12f;
constexpr float kStrength[2] = {0.75f, 1.0f};  // left is the heavy motor

static const bool g_trace = std::getenv("GE_TRACE_RUMBLE") != nullptr;  // for testing

struct Hand {
    uint32_t weapon = 0;
    int loaded = 0;
};
struct Player {
    uint32_t guest = 0;
    Hand hands[2];
};
static Player g_players[4];

void GunRumbleLook(X86Context& ctx) {
    const uint32_t player = ctx.ecx;
    auto call = [&](uint32_t self, uint32_t fn, std::initializer_list<uint32_t> args) {
        ctx.ecx = self;
        return kernel::CallGuest(ctx, fn, args);
    };
    const uint32_t pad = call(player, R32(R32(player) + kPadIndex), {}) & 0xFF;
    if (pad < 4) {
        Player& p = g_players[pad];
        if (p.guest != player) p = {player, {}};
        bool motor[2] = {};  // left, right
        for (int i = 0; i < 2; i++) {
            const uint32_t held = R32(player + kHands[i]);
            const uint32_t weapon = held ? call(held, R32(R32(held) + kGetWeapon), {}) : 0;
            const uint32_t data = weapon ? R32(weapon + kWeaponData) : 0;
            const int loaded = data ? int16_t(kernel::R16(weapon + kWeaponLoaded)) : 0;
            Hand& h = p.hands[i];
            if (data && h.weapon == weapon && loaded < h.loaded && held != R32(player + kGrenades)) {
                const bool both = kernel::G<uint8_t>(data + kDataTwoHanded) != 0;
                motor[0] |= both || i == 1;
                motor[1] |= both || i == 0;
                if (g_trace) LOGR("rumble: hand %d fired %08X, %d to %d, two-handed %d", i, weapon, h.loaded, loaded, both);
            }
            if (g_trace && h.weapon != weapon) LOGR("rumble: hand %d holds %08X, %d loaded", i, weapon, loaded);
            h = {weapon, loaded};
        }
        for (uint32_t m = 0; m < 2; m++) {
            if (!motor[m]) continue;
            // a longer effect of the game's, such as an explosion's, is left to finish
            const uint32_t left = kControllers + pad * kControllerSize + m * kMotorSize + kMotorTime;
            if (std::bit_cast<float>(R32(left)) > kSeconds) continue;
            call(kControllers, kStartEffect,
                 {pad, kSteady, m, std::bit_cast<uint32_t>(kStrength[m]), std::bit_cast<uint32_t>(kSeconds)});
        }
    }
    ctx.ecx = player;
}
