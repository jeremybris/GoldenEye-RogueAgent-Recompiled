// Split-screen co-op in the campaign, built on what is left of a co-op mode in the game: its session takes players in the
// middle of a level, and its respawn takes a place to come back at. The game's mode stays single player, so that story,
// checkpoints and saves go on as ever, and says co-op only while a function runs that needs to know.
#include "game/coop.h"

#include <algorithm>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cctype>
#include <deque>
#include <future>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "common/mouse.h"
#include "core/log.h"
#include "game/cheats.h"
#include "kernel/kernel.h"
#include "kernel/memory.h"
#include "xdk/hle.h"

using kernel::G;
using kernel::R32;
using kernel::W32;
using Clock = std::chrono::steady_clock;

constexpr uint32_t kSession = 0x4DD8E8, kSessionFlags = 4, kSessionGame = 0x288, kGameMode = 0x23C;
constexpr uint32_t kClients = 0x2A0, kClientSize = 0x30, kClientPort = 0x28;  // who holds a controller, 4
constexpr uint32_t kPlayers = 0x360, kPlayerSize = 0x58, kPlayerTeam = 0x28, kPlayerSkin = 0x2C;  // who plays, 8
constexpr uint32_t kClientCount = 0x4DD8E4;                                   // byte
constexpr uint32_t kMain = 0x487B68, kMainState = 0x6460;                     // 1 in play
constexpr uint32_t kMultiplayer = 4, kCoop = 5;

// of a player in the level; most of its virtual functions belong to the part at 16
constexpr uint32_t kPlayerIndex = 0x104;  // byte
constexpr uint32_t kBody = 16, kAlive = 0x106, kFlags = 0x240, kEntity = 0x2B0;
constexpr uint32_t kOnGround = 4, kUnsettled = 0x10000400;
constexpr int kPosition = 16, kHealth = 30, kSetMatrix = 82, kMatrix = 105;

constexpr double kRespawnSeconds = 5;  // the living player has to go this long without losing health
constexpr double kUnpluggedSeconds = 3;

namespace {
struct CoopMode {
    uint32_t at = R32(R32(kSession) + kSessionGame) + kGameMode, was = R32(at);
    CoopMode() { W32(at, kCoop); }
    ~CoopMode() { W32(at, was); }
};

struct Vec {
    float x, y, z, w = 1;
    float Distance(const Vec& o) const { return std::hypot(x - o.x, y - o.y, z - o.z); }
};

uint32_t Call(X86Context& ctx, uint32_t self, uint32_t fn, std::initializer_list<uint32_t> args = {}) {
    ctx.ecx = self;
    return kernel::CallGuest(ctx, fn, args);
}
uint32_t Virtual(X86Context& ctx, uint32_t self, int i, std::initializer_list<uint32_t> args = {}) {
    return Call(ctx, self, R32(R32(self) + 4 * i), args);
}

// room for the game to write to, on its stack
struct Scratch {
    X86Context& ctx;
    uint32_t at;
    Scratch(X86Context& c, uint32_t size) : ctx(c), at((c.esp - size) & ~15u), was(c.esp) { ctx.esp = at - 16; }
    ~Scratch() { ctx.esp = was; }
    uint32_t was;
};

uint32_t Client(int i) { return R32(kSession) + kClients + i * kClientSize; }
uint32_t Slot(int i) { return R32(kSession) + kPlayers + i * kPlayerSize; }
uint32_t FindPlayer(X86Context& ctx, uint32_t i) { return Call(ctx, 0, 0x15F410, {i}); }

float Health(X86Context& ctx, uint32_t player) {
    const uint32_t part = Virtual(ctx, player + kBody, kHealth);
    return G<float>(Virtual(ctx, R32(part + 0x1C), 3));
}
Vec Position(X86Context& ctx, uint32_t player) {
    Scratch s(ctx, 16);
    Virtual(ctx, player + kBody, kPosition, {s.at});
    Vec at = G<Vec>(s.at);
    at.w = 1;  // the game leaves whatever was there
    return at;
}
bool Clear(X86Context& ctx, const Vec& a, const Vec& b) {  // nothing solid between them
    Scratch s(ctx, 32);
    G<Vec>(s.at) = a;
    G<Vec>(s.at + 16) = b;
    return (Call(ctx, 0, 0x14E6D0, {s.at, s.at + 16}) & 0xFF) != 0;
}

std::atomic<bool> g_start{false}, g_plugged{false};
uint32_t g_seen[2] = {};  // the players in this level
uint32_t g_dead = 0;      // the one who waits to come back
uint32_t g_dead_state = 0;
uint32_t g_dying = 0;     // the one whose death is still being shown
uint32_t g_dying_state = 0;
double g_safe = 0;        // seconds the other has not been hurt for
float g_health = 0;
bool g_waiting = false;   // for a moment to let the second player in
std::deque<Vec> g_trail[2];  // where each has stood of late, the last one at the end
Vec g_last[2] = {{0, 0, 0, 0}, {0, 0, 0, 0}};  // and in the frame before, w = 0 for unknown
}  // namespace

bool CoopActive() { return CheatsCampaign() && G<uint8_t>(Client(1)) != 0; }

// ---- What a level sets aside ----------------------------------------------------------------------------------------
// It is for one player when the level loads with one, so the campaign always asks for two players' share. Voices of
// gunfire: 0x1A41F0 makes the lists, the others give their lengths.
X86_EXTERN_FUNC(__imp__sub_001A41F0);
X86_FUNC(sub_001A41F0) {
    uint8_t& clients = G<uint8_t>(kClientCount);
    const uint8_t was = clients;
    if (clients < 2) clients = 2;
    __imp__sub_001A41F0(ctx, base);
    clients = was;
}
static void Voices(X86Context& ctx, uint8_t* base, void (*original)(X86Context&, uint8_t*)) {
    uint8_t& clients = G<uint8_t>(kClientCount);
    const uint8_t was = clients;
    if (clients < 2) clients = 2;
    original(ctx, base);
    clients = was;
}
X86_EXTERN_FUNC(__imp__sub_001A2AC0);
X86_FUNC(sub_001A2AC0) { Voices(ctx, base, __imp__sub_001A2AC0); }
X86_EXTERN_FUNC(__imp__sub_001A2B00);
X86_FUNC(sub_001A2B00) { Voices(ctx, base, __imp__sub_001A2B00); }
X86_EXTERN_FUNC(__imp__sub_001A2B40);
X86_FUNC(sub_001A2B40) { Voices(ctx, base, __imp__sub_001A2B40); }

// 0x172510 (this = pool; object size, count, 0): the guns in players' hands, and players' bodies
constexpr uint32_t kGunPool = 0x4DDC00, kBodyPool = 0x4DDC30;
X86_EXTERN_FUNC(__imp__sub_00172510);
X86_FUNC(sub_00172510) {
    if (CheatsCampaign()) {
        uint32_t& count = G<uint32_t>(ctx.esp + 8);
        if (ctx.ecx == kGunPool) count *= 2;
        if (ctx.ecx == kBodyPool && count < 4) count = 4;
    }
    __imp__sub_00172510(ctx, base);
}

// 0x19EF40: is the screen split? Progress and pausing go by it, and are the campaign's own. So does drawing: a split
// screen has no shadows, and would keep the list of whom they are drawn for as it was when the second player came in.
X86_EXTERN_FUNC(__imp__sub_0019EF40);
X86_FUNC(sub_0019EF40) {
    __imp__sub_0019EF40(ctx, base);
    if (CheatsCampaign()) ctx.eax &= ~0xFFu;
}

// 0x173250 (this = what a player's HUD is laid out for; 1, name's hash) adds one property. The campaign asks for the whole
// screen; with two it is the layout for half of one, as in multiplayer. That has none of its own for Fort Knox.
constexpr uint32_t kHudIndex = 0x8F05EC, kHudNow = 0x8F05E8, kHudUpper = 4, kHudLower = 8;
static uint32_t Hash(X86Context& ctx, const char* name) {
    Scratch s(ctx, 32);
    std::strncpy(&G<char>(s.at), name, 32);
    return Call(ctx, 0, 0x2A0140, {s.at});
}
X86_EXTERN_FUNC(__imp__sub_00173250);
X86_FUNC(sub_00173250) {
    if (CoopActive()) {
        const X86Context saved = ctx;
        const uint32_t name = R32(ctx.esp + 8);
        if (name == Hash(ctx, "FortKnox")) {
            ctx = saved;
            return kernel::Return(ctx, 1, 2);
        }
        if (name == Hash(ctx, "Fullscreen")) {
            const bool lower = R32(kHudIndex) != 0;
            for (const char* tag : {"2SplitScreen", "HorizSplitScreen", lower ? "2MPB" : "2MPU"}) {
                const uint32_t hash = Hash(ctx, tag);
                ctx.ecx = saved.ecx;
                X86Context& c = ctx;
                c.esp -= 12;
                W32(c.esp, 0);
                W32(c.esp + 4, 1);
                W32(c.esp + 8, hash);
                __imp__sub_00173250(c, base);
            }
            W32(R32(kHudNow) + (lower ? kHudLower : kHudUpper), 1);
            ctx = saved;
            return kernel::Return(ctx, 1, 2);
        }
        ctx = saved;
    }
    __imp__sub_00173250(ctx, base);
}
// 0x9DA40 (this = view) makes a HUD, 0x1B5040 (this = HUD; player) and 0x16F520 (this = player; one) tie it to its player.
// The last also starts the player anew, with these three: not here.
static bool g_hud_only = false;
X86_EXTERN_FUNC(__imp__sub_001690F0);
X86_FUNC(sub_001690F0) {
    if (g_hud_only) return kernel::Return(ctx, 0, 0);
    __imp__sub_001690F0(ctx, base);
}
X86_EXTERN_FUNC(__imp__sub_0016E4D0);
X86_FUNC(sub_0016E4D0) {
    if (g_hud_only) return kernel::Return(ctx, 0, 1);
    __imp__sub_0016E4D0(ctx, base);
}
X86_EXTERN_FUNC(__imp__sub_0015D1C0);
X86_FUNC(sub_0015D1C0) {
    if (g_hud_only) return kernel::Return(ctx, 0, 1);
    __imp__sub_0015D1C0(ctx, base);
}
static void RemakeHud(X86Context& ctx, uint32_t player) {
    const uint32_t view = Virtual(ctx, player, 61);
    if (!view) return;
    Call(ctx, view, 0x9DA40);
    Call(ctx, R32(view + 0x2E4), 0x1B5040, {player});
    const uint32_t script = R32(player + 0x2AC);
    g_hud_only = true;
    Call(ctx, player, 0x16F520, {0});
    g_hud_only = false;
    W32(player + 0x2AC, script);
}

// Radio messages, tutorials and the like go to the HUD that was the last one at work: the first player's here, always.
// These four make a HUD the one at work.
static void MessagesToFirst(X86Context& ctx) {
    const uint32_t first = FindPlayer(ctx, 0);  // while a level loads this is not the one in g_seen yet
    const uint32_t view = first ? Virtual(ctx, first, 61) : 0;
    if (view && R32(view + 0x2E4)) W32(kHudNow, R32(view + 0x2E4));
}
static void ThenMessagesToFirst(X86Context& ctx, uint8_t* base, void (*original)(X86Context&, uint8_t*)) {
    original(ctx, base);
    if (!CoopActive()) return;
    const X86Context saved = ctx;
    MessagesToFirst(ctx);
    ctx = saved;
}
X86_EXTERN_FUNC(__imp__sub_001B5B80);  // a HUD's own turn in a frame, two ways
X86_FUNC(sub_001B5B80) { ThenMessagesToFirst(ctx, base, __imp__sub_001B5B80); }
X86_EXTERN_FUNC(__imp__sub_001B6530);
X86_FUNC(sub_001B6530) { ThenMessagesToFirst(ctx, base, __imp__sub_001B6530); }
X86_EXTERN_FUNC(__imp__sub_0015F6B0);  // a player's own prompts, two ways
X86_FUNC(sub_0015F6B0) { ThenMessagesToFirst(ctx, base, __imp__sub_0015F6B0); }
X86_EXTERN_FUNC(__imp__sub_0015FA60);
X86_FUNC(sub_0015FA60) { ThenMessagesToFirst(ctx, base, __imp__sub_0015FA60); }

// 0x1C0630 decides on a pause, and a player's missing controller is one: 0x11C920 (port) says 2 for one that is there.
// Without the second one the campaign goes on, and its player leaves.
static bool g_pausing = false;
X86_EXTERN_FUNC(__imp__sub_001C0630);
X86_FUNC(sub_001C0630) {
    g_pausing = true;
    __imp__sub_001C0630(ctx, base);
    g_pausing = false;
}
X86_EXTERN_FUNC(__imp__sub_0011C920);
X86_FUNC(sub_0011C920) {
    if (g_pausing && G<uint8_t>(ctx.esp + 4) == 1 && CoopActive()) return kernel::Return(ctx, 2, 1);
    __imp__sub_0011C920(ctx, base);
}

// A checkpoint holds the number of players, then each one's state in the same place, and is player one's alone here, so a
// game saved by two goes on as one's and the other way round. 0xB0B30 (this, write; ret 4) writes it, 0x168660 (this =
// player) a player.
constexpr uint32_t kPlayerCount = 0x4DD8E5;  // byte
X86_EXTERN_FUNC(__imp__sub_000B0B30);
X86_FUNC(sub_000B0B30) {
    uint8_t& players = G<uint8_t>(kPlayerCount);
    const uint8_t was = players;
    if (CoopActive()) players = 1;
    __imp__sub_000B0B30(ctx, base);
    players = was;
}
X86_EXTERN_FUNC(__imp__sub_00168660);
X86_FUNC(sub_00168660) {
    if (CoopActive() && G<uint8_t>(ctx.ecx + kPlayerIndex) != 0) return kernel::Return(ctx, 0, 0);
    __imp__sub_00168660(ctx, base);
}

// ---- Bodies: how the players see each other -------------------------------------------------------------------------
// The game gives a player a body in multiplayer alone, and a campaign level has neither the models nor the animations.
// One of the level's own characters lends its looks here, and a multiplayer level on the same disc the animations: their
// scripts out of its archive, their data out of its bank. All that lies outside the game's own memory.
constexpr uint32_t kAvatar = 0x108, kTemplates = 0x4DDB90, kTemplateSize = 128, kWorld = 0x46C5A0;
constexpr uint32_t kBank = 0x4A4C28, kBankFile = 0x8F0088, kBankFileSize = 0x8F008C;

namespace {
struct Script {
    std::vector<uint8_t> data;
    uint32_t guest = 0;
};
std::map<std::string, Script> g_scripts;  // by name, small letters
std::vector<uint8_t> g_bank_file;
uint32_t g_bank = 0;
std::future<bool> g_reading;
bool g_animated = false;
uint32_t g_body_key = 0;  // of the character to make instead of a multiplayer one

std::string Small(std::string s) {
    for (char& c : s) c = char(std::tolower(uint8_t(c)));
    return s;
}
uint32_t OwnMemory(uint32_t size) {
    mem::LeaveOut(size);
    return mem::AllocSystem(size, 16);
}

// an archive: "BIGF"-like head, count at 4 (2 bytes), then place and size (3 bytes each) and name of each file
bool ReadAnimations() {
    std::vector<uint8_t> viv;
    if (!kernel::ReadGameFile("D:\\data\\2\\2_1\\level.viv", viv) || !kernel::ReadGameFile("D:\\data\\2\\2_1\\anim.bnk", g_bank_file)) return false;
    if (viv.size() < 6 || g_bank_file.size() < 12) return false;
    const auto three = [&](size_t i) { return size_t(viv[i]) << 16 | size_t(viv[i + 1]) << 8 | viv[i + 2]; };
    const int count = viv[4] << 8 | viv[5];
    size_t at = 6;
    for (int i = 0; i < count && at + 7 < viv.size(); i++) {
        const size_t place = three(at), size = three(at + 3);
        const auto end = std::find(viv.begin() + at + 6, viv.end(), 0);
        const std::string name = Small(std::string(viv.begin() + at + 6, end));
        at = end - viv.begin() + 1;
        if (name.starts_with("multiplayeravatar") && name.ends_with(".aso") && place + size <= viv.size())
            g_scripts[name].data.assign(viv.begin() + place, viv.begin() + place + size);
    }
    return !g_scripts.empty();
}
}  // namespace

// 0x1B3970 (name, size out; cdecl) finds a file of the level
X86_EXTERN_FUNC(__imp__sub_001B3970);
X86_FUNC(sub_001B3970) {
    const uint32_t name = R32(ctx.esp + 4), size = R32(ctx.esp + 8);
    __imp__sub_001B3970(ctx, base);
    if (ctx.eax || !g_animated || !name || !CheatsCampaign()) return;
    const std::string wanted = Small(&G<char>(name));
    if (!wanted.starts_with("multiplayeravatar")) return;
    auto i = g_scripts.find(wanted);
    if (i == g_scripts.end() && wanted.starts_with("multiplayeravataractions")) i = g_scripts.find("multiplayeravataractionsp90.aso");
    if (i == g_scripts.end()) return LOGW("coop: no %s", wanted.c_str());
    Script& s = i->second;
    if (!s.guest) s.guest = OwnMemory(uint32_t(s.data.size()));
    std::memcpy(&G<uint8_t>(s.guest), s.data.data(), s.data.size());  // anew each time: the game turns its offsets into addresses
    if (size) W32(size, uint32_t(s.data.size()));
    ctx.eax = s.guest;
}
// 0x680C0 (this = bank; name's hash) finds an animation
X86_EXTERN_FUNC(__imp__sub_000680C0);
X86_FUNC(sub_000680C0) {
    const X86Context saved = ctx;
    __imp__sub_000680C0(ctx, base);
    if (ctx.eax || !g_bank || saved.ecx != R32(kBank) || !CheatsCampaign()) return;
    ctx = saved;
    ctx.ecx = g_bank;
    __imp__sub_000680C0(ctx, base);
}
// 0x1466F0 (this = characters; name's hash, kind, one) makes a character
X86_EXTERN_FUNC(__imp__sub_001466F0);
X86_FUNC(sub_001466F0) {
    if (g_body_key) W32(ctx.esp + 4, g_body_key);
    __imp__sub_001466F0(ctx, base);
}

static bool Animations(X86Context& ctx) {
    if (g_reading.valid()) {
        g_animated = g_reading.get();
        if (g_animated) {
            const uint32_t size = uint32_t(g_bank_file.size()), at = OwnMemory(size);
            std::memcpy(&G<uint8_t>(at), g_bank_file.data(), size);
            g_bank_file = {};
            const uint32_t was[3] = {R32(kBankFile), R32(kBankFileSize), R32(kBank)};
            W32(kBankFile, at);
            W32(kBankFileSize, size);
            Call(ctx, 0, 0x67560);  // readies the bank loaded last
            g_bank = R32(kBank);
            W32(kBankFile, was[0]);
            W32(kBankFileSize, was[1]);
            W32(kBank, was[2]);
        }
        LOGR("coop: %zu scripts of animations%s", g_scripts.size(), g_animated ? "" : ", players stay unseen");
    }
    return g_animated;
}

static void GiveBody(X86Context& ctx, uint32_t player) {
    if (R32(player + kAvatar) || !Animations(ctx)) return;
    constexpr uint32_t kKey = 0x34, kSkeleton = 0x28;
    static const char* which = std::getenv("GE_COOP_BODY");  // for testing
    uint32_t left = which ? std::atoi(which) : 0;
    g_body_key = 0;
    for (uint32_t i = 0; i < R32(kTemplates + 4); i++) {
        const uint32_t t = R32(kTemplates) + i * kTemplateSize;
        if (!R32(t + kSkeleton)) continue;
        g_body_key = R32(t + kKey);
        if (!left--) break;
    }
    if (!g_body_key) return;
    CoopMode mode;
    const uint32_t avatar = Call(ctx, Call(ctx, 0, 0x1B1720, {0x310}), 0x18ECC0);
    Call(ctx, avatar, 0x18D1C0, {player});
    LOGR("coop: %08X looks like %08X", player, g_body_key);
    g_body_key = 0;
    W32(player + kAvatar, avatar);
    if (int32_t(Virtual(ctx, player, 5)) > 0) Virtual(ctx, avatar, 1, {Virtual(ctx, player, 4, {0})});
    const uint32_t body = Virtual(ctx, avatar + kBody, 39);
    Call(ctx, R32(kWorld), 0x19B7D0, {body ? body + kBody : 0, 0});
    Virtual(ctx, body, 31);
    Call(ctx, body, 0x18C250);
    Virtual(ctx, avatar + kBody, 10, {0});  // an update of no time, or the gun in its hands has no place when first drawn
}

// ---- Coming and going -----------------------------------------------------------------------------------------------
static bool Floor(X86Context& ctx, const Vec& at) { return !Clear(ctx, at, {at.x, at.y, at.z - 2.5f, 1}); }
static bool Settled(uint32_t player) { return (R32(player + kFlags) & (kUnsettled | kOnGround)) == kOnGround; }

// a matrix for a place by a player: where they have just been, or a step to a side
static void Beside(X86Context& ctx, uint32_t matrix, uint32_t beside) {
    const std::deque<Vec>& trail = g_trail[beside == g_seen[1]];
    const Vec at = Position(ctx, beside);
    Vec to = at;
    bool found = false;
    for (auto p = trail.rbegin(); p != trail.rend() && !found; ++p) {
        const float d = p->Distance(at);
        if (d > 8) break;
        if (d < 1.2f || std::fabs(p->z - at.z) > 1.5f || !Clear(ctx, *p, at) || !Floor(ctx, *p)) continue;
        to = *p;
        found = true;
    }
    for (int i = 0; i < 16 && !found; i++) {
        const float far = i < 8 ? 1.0f : 0.6f, turn = 0.785398f * float(i % 8);
        const Vec p{at.x + far * std::cos(turn), at.y + far * std::sin(turn), at.z, 1};
        if (!Clear(ctx, p, at) || !Floor(ctx, p)) continue;
        to = p;
        found = true;
    }
    Virtual(ctx, beside + kBody, kMatrix, {matrix});
    G<Vec>(matrix + 48) = to;
    LOGR("coop: player at %.1f %.1f %.1f, the other at %.1f %.1f %.1f%s", to.x, to.y, to.z, at.x, at.y, at.z,
         found ? "" : ", no room beside");
}

// 0x16FB90 (this = player; reset the HUD, matrix, effects that need a body) puts a player back with full health
static void Spawn(X86Context& ctx, uint32_t player, uint32_t beside) {
    Scratch s(ctx, 64);
    Beside(ctx, s.at, beside);
    g_last[player == g_seen[1]].w = 0;
    CoopMode mode;
    if (G<uint8_t>(player + kAlive)) Call(ctx, player, 0x15D550);  // gives up what it is about to get anew
    Call(ctx, player, 0x16FB90, {0, s.at, 0});
}

// The level moves a player at times, at once or in a ride, and shuts the way behind: the other comes along. If the second
// player has only fallen, out of a helicopter for one, it is they who come back.
static void Follow(X86Context& ctx) {
    constexpr float kFar = 8;
    for (int i = 0; i < 2; i++) {
        if (!Settled(g_seen[i])) continue;
        const Vec at = Position(ctx, g_seen[i]), was = g_last[i];
        g_last[i] = at;
        if (!was.w || was.Distance(at) < kFar || Position(ctx, g_seen[1 - i]).Distance(at) < kFar) continue;
        const bool fell = i == 1 && std::hypot(at.x - was.x, at.y - was.y) < kFar;
        const int moves = fell ? 1 : 1 - i;
        if (!Settled(g_seen[1 - moves])) continue;
        LOGR("coop: player %d %s %.1f m, so player %d moves", i + 1, fell ? "fell" : "was moved", was.Distance(at), moves + 1);
        Scratch s(ctx, 64);
        Beside(ctx, s.at, g_seen[1 - moves]);
        Virtual(ctx, g_seen[moves] + kBody, kSetMatrix, {s.at});
        g_last[moves].w = 0;
    }
}

// the second player is new in the level: what only multiplayer gives them, and a place
static void Arrive(X86Context& ctx) {
    const uint32_t stats = Call(ctx, 0, 0xBBFF0);
    if (!R32(R32(stats + 0x14) + 4)) {  // a score sheet, which every shot is written on
        Scratch s(ctx, 32);
        std::memcpy(&G<char>(s.at), "Player1Stats", 13);
        Call(ctx, stats, 0xBC9C0, {s.at, 1});
    }
    Spawn(ctx, g_seen[1], g_seen[0]);
    for (const uint32_t player : g_seen) GiveBody(ctx, player);
}

static void Join(X86Context& ctx) {
    const uint32_t first = FindPlayer(ctx, 0);
    if (!first || !G<uint8_t>(first + kAlive) || Health(ctx, first) <= 0) return;
    for (uint32_t i = 0; i < kClientSize; i += 4) W32(Client(1) + i, R32(Client(0) + i));
    G<uint8_t>(Client(1) + kClientPort) = 1;
    G<uint8_t>(kClientCount)++;
    Call(ctx, Slot(1), 0xADA20, {1, Client(1) + 1, R32(Slot(0) + kPlayerTeam), R32(Slot(0) + kPlayerSkin)});
    RemakeHud(ctx, first);  // before the other's, which comes next
    Call(ctx, 0, 0x13ABA0, {Slot(1)});
    g_seen[1] = FindPlayer(ctx, 1);
    LOGR("coop: second player in, %08X beside %08X", g_seen[1], first);
    if (g_seen[1]) Arrive(ctx);
}

// Enemies fight in groups, kept in a map from 0x489130: parent, left, right, name, group. 0x1A560 (this = the group's
// targets; one) has a group and all in it forget a target, as when it dies.
static void Forget(X86Context& ctx, uint32_t node, uint32_t target) {
    constexpr uint32_t kLeft = 8, kRight = 12, kGroup = 20, kTargets = 0x60;
    if (!node) return;
    Forget(ctx, R32(node + kLeft), target);
    Forget(ctx, R32(node + kRight), target);
    Call(ctx, R32(node + kGroup) + kTargets, 0x1A560, {target});
}

static void Leave(X86Context& ctx) {
    const uint32_t second = FindPlayer(ctx, 1);
    if (second) {
        Scratch s(ctx, 16);
        W32(s.at, 0);
        W32(s.at + 4, R32(second + kEntity));
        W32(s.at + 8, 0);
        Forget(ctx, R32(R32(0x489130) + 4), s.at);
        Call(ctx, 0, 0x13AA10, {second});
    }
    if (G<uint8_t>(Slot(1))) Call(ctx, Slot(1), 0xABF70);
    if (G<uint8_t>(Client(1))) Call(ctx, Client(1), 0xABEF0);
    Call(ctx, 0, 0x1353C0);  // one view again
    if (g_seen[0]) RemakeHud(ctx, g_seen[0]);
    const bool alone = g_dead && g_dead != second;
    g_dead = g_dying = 0;
    g_seen[1] = 0;
    LOGR("coop: second player out");
    if (alone) Call(ctx, g_dead_state, 0xD2360, {0});  // no one is left
}

// ---- Dying ----------------------------------------------------------------------------------------------------------
// 0xD1F80 (this = a player's state for it; one) begins the death of a player.
X86_EXTERN_FUNC(__imp__sub_000D1F80);
X86_FUNC(sub_000D1F80) {
    const uint32_t state = ctx.ecx, player = R32(R32(state + 8) + 0x22C);
    __imp__sub_000D1F80(ctx, base);
    if (!CoopActive() || g_dead) return;
    g_dying = player;
    g_dying_state = state;
    g_safe = 0;
    LOGR("coop: %08X dying", player);
}
// 0xD2360 (this = a player's state for it; one) ends the death of a player. Alone that is the end of the try; in co-op the
// game leaves the player to 0x14E7A0 (their manager; player). So the first to die waits, and the second ends the try.
X86_EXTERN_FUNC(__imp__sub_000D2360);
X86_FUNC(sub_000D2360) {
    const uint32_t player = R32(R32(ctx.ecx + 8) + 0x22C);
    if (!CoopActive() || (g_dead && g_dead != player)) {
        if (g_dead) LOGR("coop: both dead");
        return __imp__sub_000D2360(ctx, base);
    }
    if (g_dying != player) g_safe = 0;
    g_dying = 0;
    g_dead_state = ctx.ecx;
    CoopMode mode;
    __imp__sub_000D2360(ctx, base);
}
X86_EXTERN_FUNC(__imp__sub_0014E7A0);
X86_FUNC(sub_0014E7A0) {
    if (!CoopActive()) return __imp__sub_0014E7A0(ctx, base);
    g_dead = R32(ctx.esp + 4);
    LOGR("coop: %08X dead", g_dead);
    kernel::Return(ctx, 0, 1);
}

// 0x1AAAA0 (this = a player's states, or anyone's; event) has the state they are in act on an event. While the first to die
// waits, their body still lies there, and what happens to it can start a melee move, which needs the gun they no longer have.
X86_EXTERN_FUNC(__imp__sub_001AAAA0);
X86_FUNC(sub_001AAAA0) {
    constexpr uint32_t kOwner = 0x22C;
    if (g_dead && CoopActive() && R32(ctx.ecx + kOwner) == g_dead && !G<uint8_t>(g_dead + kAlive)) return kernel::Return(ctx, 0, 1);
    __imp__sub_001AAAA0(ctx, base);
}

// for testing: GE_COOP_KILL=15:1,30:0 kills player two 15 s after the start, player one after 30 s; 20:2 and 20:3 put them 12 m
// away, 20:4 player two 12 m down, 20:69 sends player two event 69 (shield broken; any from 30 up). GE_COOP_WAIT=12 has the dead
// wait 12 s
static void KillForTest(X86Context& ctx) {
    static const char* next = std::getenv("GE_COOP_KILL");
    static const char* t0 = std::getenv("GE_INPUT_T0");
    if (!next || !t0) return;
    using namespace std::chrono;
    const double now = double(duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count() - std::atoll(t0)) / 1000;
    double at;
    int who;
    if (std::sscanf(next, "%lf:%d", &at, &who) != 2 || now < at) return;
    next = std::strchr(next, ',') ? std::strchr(next, ',') + 1 : "";
    LOGR("coop: test does %d", who);
    constexpr int kSend = 32, kFirstEvent = 30;
    if (who >= kFirstEvent) return void(g_seen[1] && Virtual(ctx, g_seen[1] + kBody, kSend, {uint32_t(who), 0, 0}));
    if (who >= 2 && g_seen[1]) {
        const uint32_t player = g_seen[who == 2 ? 0 : 1];
        Scratch s(ctx, 64);
        Virtual(ctx, player + kBody, kMatrix, {s.at});
        G<float>(s.at + (who == 4 ? 56 : 52)) -= 12;
        return void(Virtual(ctx, player + kBody, kSetMatrix, {s.at}));
    }
    if (g_seen[who & 1]) Call(ctx, g_seen[who & 1], 0x167550, {std::bit_cast<uint32_t>(-500.0f), 0, 0, 0});
}

static void Respawn(X86Context& ctx, double seconds) {
    constexpr uint32_t kTimer = 0x24;  // of the state: running, seconds left
    const uint32_t player = g_dead ? g_dead : g_dying;
    const int living = player == g_seen[0] ? 1 : 0;
    const uint32_t other = g_seen[living];
    const float health = Health(ctx, other);
    g_safe = health <= 0 || health < g_health ? 0 : g_safe + seconds;
    g_health = health;
    static const char* wait = std::getenv("GE_COOP_WAIT");
    if (g_safe < (wait ? std::atof(wait) : kRespawnSeconds)) return;
    if (!g_dead) {  // the picture goes black for a while yet: enough of that
        if (G<uint8_t>(g_dying_state + kTimer)) G<float>(g_dying_state + kTimer + 4) = 0;
        return;
    }
    if (!Settled(other)) return;
    g_dead = 0;
    LOGR("coop: %08X back, the other unhurt for %.1f s", player, g_safe);
    Spawn(ctx, player, other);
}

// ---- Each frame -----------------------------------------------------------------------------------------------------
static void Frame(X86Context& ctx) {
    static Clock::time_point last, plugged;
    const auto now = Clock::now();
    const double seconds = std::min(std::chrono::duration<double>(now - last).count(), 0.1);
    last = now;
    const bool start = g_start.exchange(false);
    if (!CheatsCampaign() || !(R32(R32(kSession) + kSessionFlags) & 2) || R32(R32(kMain) + kMainState) != 1) return;
    if (g_plugged) plugged = now;
    const uint32_t seen[2] = {FindPlayer(ctx, 0), CoopActive() ? FindPlayer(ctx, 1) : 0};
    if (std::memcmp(seen, g_seen, sizeof(seen))) {
        if (seen[0] != g_seen[0]) {  // another level, or the same one again
            g_dead = g_dying = 0;
            g_waiting = false;
            g_trail[0].clear();
        }
        g_trail[1].clear();
        g_last[0].w = g_last[1].w = 0;
        std::memcpy(g_seen, seen, sizeof(seen));
        LOGR("coop: players %08X %08X", seen[0], seen[1]);
        if (!g_reading.valid() && !g_animated && g_scripts.empty()) g_reading = std::async(std::launch::async, ReadAnimations);
        if (seen[0] && seen[1]) Arrive(ctx);
    }
    if (!seen[0]) return;
    if (seen[1]) MessagesToFirst(ctx);
    if (!mouse::InPlay()) return;  // paused
    for (int i = 0; i < 2; i++) {
        if (!seen[i] || seen[i] == g_dead || seen[i] == g_dying || !Settled(seen[i])) continue;
        const Vec at = Position(ctx, seen[i]);
        if (!g_trail[i].empty() && g_trail[i].back().Distance(at) < 0.5f) continue;
        g_trail[i].push_back(at);
        if (g_trail[i].size() > 64) g_trail[i].pop_front();
    }
    KillForTest(ctx);
    if (g_seen[1] && (g_dead || g_dying)) Respawn(ctx, seconds);
    if (g_seen[1] && !g_dead && !g_dying) Follow(ctx);
    if (!CoopActive()) {
        if (start) g_waiting = !g_waiting;
        if (g_waiting && Settled(seen[0])) {  // not while the level holds them, as in a ride
            g_waiting = false;
            plugged = now;
            Join(ctx);
        }
    } else if (start || now - plugged > std::chrono::duration<double>(kUnpluggedSeconds)) {
        Leave(ctx);
    }
    if (!CoopActive() && !g_waiting && !g_start) input::SwapFirst(false);
}

// 0xADE50 (this = the session) runs once a frame, between the game's updates of the level
X86_EXTERN_FUNC(__imp__sub_000ADE50);
X86_FUNC(sub_000ADE50) {
    const X86Context saved = ctx;
    Frame(ctx);
    ctx = saved;
    __imp__sub_000ADE50(ctx, base);
}

static std::atomic<bool> g_keyboard{false};  // is what player one used last
void CoopKeyboard() { g_keyboard = true; }

void CoopPad(int port, input::Pad& p) {
    constexpr uint16_t kStart = 0x10;
    constexpr int kPushed = 12000;
    static bool held = false;   // the second controller's START
    static bool still = false;  // START down since the only controller went back to player one
    static bool swapped = false;
    const bool down = p.buttons & kStart;
    if (port == 0) {
        if (!CheatsCampaign()) input::SwapFirst(false);  // back in the menus
        if (std::exchange(swapped, input::FirstSwapped()) && !swapped) still = true;
        still = still && down;
        if (still) p.buttons &= ~kStart;
        if (std::any_of(std::begin(p.analog), std::end(p.analog), [](uint8_t v) { return v > 60; }) || (p.buttons & ~kStart) ||
            std::abs(p.lx) > kPushed || std::abs(p.ly) > kPushed || std::abs(p.rx) > kPushed || std::abs(p.ry) > kPushed)
            g_keyboard = false;
        if (!down || still || swapped || g_plugged || !g_keyboard || !CheatsCampaign() || !mouse::InPlay()) return;
        LOGR("coop: the only controller goes to the second player");
        input::SwapFirst(true);
        held = swapped = true;
        g_start = true;
        p = {.connected = true};
        return;
    }
    if (port != 1) return;
    g_plugged = p.connected;
    if (!CheatsCampaign()) {
        held = down;
        return;
    }
    if (down && !held && mouse::InPlay()) g_start = true;
    held = down;
    p.buttons &= ~kStart;
}
