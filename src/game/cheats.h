#pragma once
struct X86Context;

// settings.toml: cheat_invincible, cheat_unlimited_ammo; the CHEATS rows of the settings. Campaign only.
extern bool g_ge_invincible, g_ge_unlimited_ammo;

void CheatsLook(X86Context& ctx);  // game thread, ctx.ecx = the player whose look is about to run
