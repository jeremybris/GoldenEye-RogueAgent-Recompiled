#pragma once
#include "core/input.h"

// Game thread, as it reads a controller: notes A for the cutscenes, and keeps it from the game after a skip until let go.
void SkipPad(int port, input::Pad& p);
