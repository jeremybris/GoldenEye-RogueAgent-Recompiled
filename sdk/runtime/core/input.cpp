// controllers through SDL: Xbox, PlayStation and Switch pads read into the console controller's report
#include "core/input.h"

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <iterator>
#include <mutex>
#include <utility>
#include <vector>

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif

#include <SDL3/SDL.h>

#include "app/app.h"
#include "core/log.h"

namespace input {

namespace {

// a controller takes the lowest free port when it is plugged in and keeps it until it is unplugged
std::mutex g_lock;
bool g_sdl = false;
SDL_Gamepad* g_pads[4] = {};
bool g_used[4] = {};  // something on it was pressed since it was plugged in, for the log

bool ThroughXInput(SDL_Gamepad* pad) {
    const char* path = SDL_GetGamepadPath(pad);
    return path && !SDL_strncmp(path, "XInput", 6);
}

// XInput reads whichever program is in front; the player's presses in another one are not for the game. For unattended
// tests, XBE_PAD_BACKGROUND=1 takes them all the same
bool InFront() {
#ifdef _WIN32
    static const bool always = std::getenv("XBE_PAD_BACKGROUND") != nullptr;
    if (always) return true;
    DWORD pid = 0;
    HWND front = GetForegroundWindow();
    return front && GetWindowThreadProcessId(front, &pid) && pid == GetCurrentProcessId();
#else
    return true;
#endif
}

void AddPad(SDL_JoystickID id) {
    for (SDL_Gamepad* pad : g_pads)
        if (pad && SDL_GetGamepadID(pad) == id) return;
    SDL_Gamepad** slot = std::find(std::begin(g_pads), std::end(g_pads), nullptr);
    if (slot == std::end(g_pads)) return;
    *slot = SDL_OpenGamepad(id);
    g_used[slot - g_pads] = false;
    const char* name = *slot ? SDL_GetGamepadName(*slot) : SDL_GetError();
    // in every log: players report controllers that do nothing
    LOGR("input: controller %d %s: %s%s", int(slot - g_pads) + 1, *slot ? "plugged in" : "failed to open", name ? name : "",
         *slot && ThroughXInput(*slot) ? " (XInput)" : "");
}

void RemovePad(SDL_JoystickID id) {
    for (int i = 0; i < 4; i++) {
        if (!g_pads[i] || SDL_GetGamepadID(g_pads[i]) != id) continue;
        SDL_CloseGamepad(g_pads[i]);
        g_pads[i] = nullptr;
        LOGR("input: controller %d unplugged", i + 1);
    }
}

#ifdef _WIN32
// once a millisecond at most, however many ports and threads read
void UpdatePads() {
    static uint64_t last = 0;
    uint64_t now = SDL_GetTicks();
    if (!g_sdl || now == last) return;
    last = now;
    SDL_PumpEvents();
    SDL_Event e;
    while (SDL_PeepEvents(&e, 1, SDL_GETEVENT, SDL_EVENT_FIRST, SDL_EVENT_LAST) == 1) {
        if (e.type == SDL_EVENT_GAMEPAD_ADDED) AddPad(e.gdevice.which);
        else if (e.type == SDL_EVENT_GAMEPAD_REMOVED) RemovePad(e.gdevice.which);
    }
}
#else
// Linux: SDL has the window too, and its events are the main thread's alone to pump and to take (app/window_linux.cpp),
// which is also what keeps the controllers' state fresh. Here the list of controllers is only compared with the open
// ones, a few times a second, under SDL's joystick lock; nothing is pumped and no event is taken.
void UpdatePads() {
    static uint64_t next = 0;
    uint64_t now = SDL_GetTicks();
    if (!g_sdl || now < next) return;
    next = now + 250;
    SDL_LockJoysticks();
    for (int i = 0; i < 4; i++) {
        if (!g_pads[i] || SDL_GamepadConnected(g_pads[i])) continue;
        SDL_CloseGamepad(g_pads[i]);
        g_pads[i] = nullptr;
        LOGR("input: controller %d unplugged", i + 1);
    }
    // one that failed to open is not tried, and logged, again until it has been unplugged
    static std::vector<SDL_JoystickID> failed;
    std::vector<SDL_JoystickID> still;
    int count = 0;
    if (SDL_JoystickID* ids = SDL_GetGamepads(&count)) {
        for (int i = 0; i < count; i++) {
            bool before = std::find(failed.begin(), failed.end(), ids[i]) != failed.end();
            if (!before) AddPad(ids[i]);
            bool open = std::any_of(std::begin(g_pads), std::end(g_pads),
                                    [&](SDL_Gamepad* pad) { return pad && SDL_GetGamepadID(pad) == ids[i]; });
            bool full = std::find(std::begin(g_pads), std::end(g_pads), nullptr) == std::end(g_pads);
            if (before || (!open && !full)) still.push_back(ids[i]);
        }
        SDL_free(ids);
    }
    failed = std::move(still);
    SDL_UnlockJoysticks();
}
#endif

// a controller's state as the console's report
void Read(SDL_Gamepad* pad, Pad& p) {
    constexpr SDL_GamepadButton kButtons[] = {
        SDL_GAMEPAD_BUTTON_DPAD_UP,   SDL_GAMEPAD_BUTTON_DPAD_DOWN,  SDL_GAMEPAD_BUTTON_DPAD_LEFT,
        SDL_GAMEPAD_BUTTON_DPAD_RIGHT, SDL_GAMEPAD_BUTTON_START,     SDL_GAMEPAD_BUTTON_BACK,
        SDL_GAMEPAD_BUTTON_LEFT_STICK, SDL_GAMEPAD_BUTTON_RIGHT_STICK};
    for (int i = 0; i < 8; i++) p.buttons |= uint16_t(SDL_GetGamepadButton(pad, kButtons[i]) << i);
    // A B X Y black white
    constexpr SDL_GamepadButton kAnalog[] = {SDL_GAMEPAD_BUTTON_SOUTH, SDL_GAMEPAD_BUTTON_EAST,
                                             SDL_GAMEPAD_BUTTON_WEST,  SDL_GAMEPAD_BUTTON_NORTH,
                                             SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER};
    for (int i = 0; i < 6; i++) p.analog[i] = SDL_GetGamepadButton(pad, kAnalog[i]) ? 0xFF : 0;
    auto axis = [&](SDL_GamepadAxis a) { return int(SDL_GetGamepadAxis(pad, a)); };
    // 0 to 32767 into 0 to 255
    p.analog[6] = uint8_t(std::max(axis(SDL_GAMEPAD_AXIS_LEFT_TRIGGER), 0) >> 7);
    p.analog[7] = uint8_t(std::max(axis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER), 0) >> 7);
    // SDL's sticks have y down
    // not plain negation: -32768 has no positive
    p.lx = int16_t(axis(SDL_GAMEPAD_AXIS_LEFTX));
    p.ly = int16_t(-1 - axis(SDL_GAMEPAD_AXIS_LEFTY));
    p.rx = int16_t(axis(SDL_GAMEPAD_AXIS_RIGHTX));
    p.ry = int16_t(-1 - axis(SDL_GAMEPAD_AXIS_RIGHTY));
}

std::atomic<bool> g_swapped{false};
int Plugged(int port) { return g_swapped && port >= 0 && port < 2 ? 1 - port : port; }  // the controller for a port

}  // namespace

void SwapFirst(bool on) {
    if (g_swapped == on) return;
    for (int port = 0; port < 2; port++) Rumble(port, 0, 0);
    g_swapped = on;
}
bool FirstSwapped() { return g_swapped; }

void Init() {
    if (g_sdl) return;  // started already for the game code window
    // XInput takes Xbox pads: WGI finds them too, but gives nothing they do while Windows does not count the game's window
    // as the focused one. WGI has the others and HIDAPI takes PlayStation and Switch pads. Reads come from the guest's threads,
    // so SDL's own thread takes the device notices. (Windows' hints: Linux has none of these drivers, and its main
    // thread's event loop takes the notices.)
    SDL_SetHint(SDL_HINT_JOYSTICK_THREAD, "1");
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    SDL_SetHint(SDL_HINT_JOYSTICK_WGI, "1");
    SDL_SetHint(SDL_HINT_JOYSTICK_RAWINPUT, "0");
    SDL_SetHint(SDL_HINT_XINPUT_ENABLED, "1");
    SDL_SetHint(SDL_HINT_JOYSTICK_DIRECTINPUT, "0");
    if (!SDL_Init(SDL_INIT_GAMEPAD)) {
        LOGE("input: SDL failed to start, no controllers: %s", SDL_GetError());
        return;
    }
    int v = SDL_GetVersion();
    LOGI("input: SDL %d.%d.%d", SDL_VERSIONNUM_MAJOR(v), SDL_VERSIONNUM_MINOR(v), SDL_VERSIONNUM_MICRO(v));
    std::lock_guard lock(g_lock);
    g_sdl = true;
    int count = 0;
    if (SDL_JoystickID* ids = SDL_GetGamepads(&count)) {
        for (int i = 0; i < count; i++) AddPad(ids[i]);
        SDL_free(ids);
    }
}

Pad Poll(int port) {
    Pad p;
    const int from = Plugged(port);
    {
        std::lock_guard lock(g_lock);
        UpdatePads();
        if (SDL_Gamepad* pad = from >= 0 && from < 4 ? g_pads[from] : nullptr) {
            p.connected = true;
            if (!ThroughXInput(pad) || InFront()) Read(pad, p);
            const bool pressed = p.buttons || std::any_of(std::begin(p.analog), std::end(p.analog), [](uint8_t v) { return v > 60; });
            if (pressed && !std::exchange(g_used[from], true)) LOGR("input: controller %d in use", from + 1);
        }
    }
    if (app::kGame.pad) app::kGame.pad(port, p);
    return p;
}

bool AnyController() { return SDL_HasGamepad(); }

uint16_t HeldOnAnyController() {
    constexpr std::pair<SDL_GamepadButton, uint16_t> kFaceButtons[] = {
        {SDL_GAMEPAD_BUTTON_SOUTH, 0x1000}, {SDL_GAMEPAD_BUTTON_EAST, 0x2000},
        {SDL_GAMEPAD_BUTTON_WEST, 0x4000},  {SDL_GAMEPAD_BUTTON_NORTH, 0x8000}};
    std::lock_guard lock(g_lock);
    UpdatePads();
    uint16_t held = 0;
    for (SDL_Gamepad* pad : g_pads)
        for (auto [button, mask] : kFaceButtons)
            if (pad && SDL_GetGamepadButton(pad, button) && (!ThroughXInput(pad) || InFront())) held |= mask;
    return held;
}

// the motors run until set again
void Rumble(int port, uint16_t left, uint16_t right) {
    if (app::kGame.rumble) app::kGame.rumble(port, left, right);
    port = Plugged(port);
    std::lock_guard lock(g_lock);
    if (port >= 0 && port < 4 && g_pads[port]) SDL_RumbleGamepad(g_pads[port], left, right, 0);
}

}  // namespace input
