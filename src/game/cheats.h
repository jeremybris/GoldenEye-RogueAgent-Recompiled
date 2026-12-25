#pragma once
struct X86Context;

// settings.toml: cheat_invincible, cheat_unlimited_ammo; the CHEATS rows of the settings. Campaign only.
extern bool g_ge_invincible, g_ge_unlimited_ammo;

// the game's own cheat codes, on while their row is: settings.toml cheat_code_...
struct CheatCode {
    const char* label;
    const char* setting;
    bool on;
};
enum { kFullHealth, kPaintball, kGoldeneye, kEyePowers, kAllLevels, kAllSkins, kOneLife, kCheatCodes };
extern CheatCode g_cheat_codes[kCheatCodes];
inline constexpr const char* kCheatTab = "CHEAT CODES";

bool CheatsCampaign();                 // a mission, not multiplayer, is being played
void CheatCodesFrame();                // game thread, as it reads the controllers
void CheatCodesLook(X86Context& ctx);  // as CheatsLook

void CheatsLook(X86Context& ctx);  // game thread, ctx.ecx = the player whose look is about to run
