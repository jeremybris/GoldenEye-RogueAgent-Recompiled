#pragma once

// the script commands the new buttons send, FSCommand:recompMenu and so on; hooks.cpp opens the settings or quits
inline constexpr const char* kRecompCommand = "recompMenu";
inline constexpr const char* kQuitCommand = "recompQuit";

void InstallUiPatches();  // before boot
