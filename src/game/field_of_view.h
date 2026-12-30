#pragma once
#include <cstdint>

constexpr uint32_t kOriginalFov = 70, kMinFov = 60, kMaxFov = 110;

extern uint32_t g_ge_field_of_view;  // settings.toml: field_of_view, degrees across a 4:3 screen as in the game's data
