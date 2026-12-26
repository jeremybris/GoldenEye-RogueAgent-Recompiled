#pragma once
extern bool g_ge_centered_crosshair;  // settings.toml: centered_crosshair
void CrosshairFrame();                // game thread, as it reads the controllers
