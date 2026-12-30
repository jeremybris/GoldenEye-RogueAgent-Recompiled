#pragma once
#include <cstdint>

extern bool g_ge_auto_aim;  // settings.toml: auto_aim

// at the start of the tilt and the turn (hooks.cpp), their step at esp + 4: drops it if it is the game's help and that is off
void AutoAimStep(uint32_t esp);
