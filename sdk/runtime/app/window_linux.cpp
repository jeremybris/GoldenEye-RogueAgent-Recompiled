// Linux: the game window and its events through SDL3, where Windows has its window procedure and message loop
// (main.cpp). SDL's video and events are the main thread's alone: it creates the window, runs RunEvents and is the
// only one to pump. The other threads ask it through user events (ApplyDisplay, OpenGameWindow, Quit) and
// read what it keeps for them (Desktop, Monitors, KeyHeld, the refresh rate).
#include <SDL3/SDL.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cwchar>
#include <future>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "app/app.h"
#include "app/panel.h"
#include "core/log.h"

namespace app {

void HostKeyDown(int vk);  // main.cpp: the host's own keys, by Windows virtual-key code

namespace {

const std::thread::id g_main = std::this_thread::get_id();  // set before main runs, on its thread
std::atomic<SDL_Window*> g_window{nullptr};
SDL_WindowID g_window_id = 0;
std::atomic<uint32_t> g_event{0};  // the user event's type, its code one of these
enum : int32_t { kApplyDisplay = 1, kOpenWindow, kOpenWindowApply, kClose };
std::atomic<bool> g_running{false};  // RunEvents is taking events
bool g_quit = false;
bool g_mode_changed = false;  // the display is in a mode of ours (exclusive full screen)

// kept by the main thread for the others
std::atomic<uint32_t> g_desktop_width{0}, g_desktop_height{0}, g_refresh{0};
std::atomic<bool> g_focus{false};
std::atomic<bool> g_background{false};  // the focus was there and went, or the window is minimized
std::mutex g_monitors_lock;
std::vector<Monitor> g_monitors;
std::map<std::string, std::vector<Mode>> g_modes;  // by Monitor::device
std::atomic<bool> g_held[256];  // by Windows virtual-key code

std::string g_monitor;        // main thread: the monitor setting the window was last placed by
MouseLook g_look{};           // main thread
bool g_looking = false;       // main thread: the mouse is held for the look
bool g_cursor_hidden = false; // main thread

bool OnMain() { return std::this_thread::get_id() == g_main; }

// main thread; false without a display
bool Video() {
    static const bool ok = [] {
        // the window class's name on Windows: what the desktop knows the program by
        SDL_SetHint(SDL_HINT_APP_NAME, Utf8(kGame.title).c_str());
        SDL_SetHint(SDL_HINT_APP_ID, Utf8(kGame.name).c_str());
        // closing is the close request's business alone (GameInfo::message may take it); SDL_EVENT_QUIT is then
        // what SIGINT and SIGTERM send
        SDL_SetHint(SDL_HINT_QUIT_ON_LAST_WINDOW_CLOSE, "0");
        if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) {
            LOGE("window: SDL video failed to start: %s", SDL_GetError());
            return false;
        }
        g_event = SDL_RegisterEvents(1);
        return true;
    }();
    return ok;
}

// main thread: the window's display, the primary one before there is a window
SDL_DisplayID Display() {
    SDL_Window* window = g_window.load();
    SDL_DisplayID display = window ? SDL_GetDisplayForWindow(window) : 0;
    return display ? display : SDL_GetPrimaryDisplay();
}

// main thread: a display as Monitor::device names it, two of the same name told apart by their number
std::string DeviceName(SDL_DisplayID display, int number) {
    const char* name = SDL_GetDisplayName(display);
    return std::string(name ? name : "display") + " " + std::to_string(number);
}

// main thread: the setting's display, the primary one for an empty or an unplugged one
SDL_DisplayID FindDisplay(const std::string& device) {
    SDL_DisplayID found = 0;
    int count = 0;
    SDL_DisplayID* displays = device.empty() ? nullptr : SDL_GetDisplays(&count);
    for (int i = 0; i < count && !found; i++)
        if (DeviceName(displays[i], i + 1) == device) found = displays[i];
    SDL_free(displays);
    return found ? found : SDL_GetPrimaryDisplay();
}

// main thread: the display's own modes, and the usual window sizes that fit on it, smallest first
std::vector<Mode> ReadModes(SDL_DisplayID display, Mode desktop) {
    std::vector<Mode> modes{desktop};
    int count = 0;
    SDL_DisplayMode** own = SDL_GetFullscreenDisplayModes(display, &count);
    for (int i = 0; i < count; i++) {
        float density = own[i]->pixel_density > 0 ? own[i]->pixel_density : 1.0f;
        modes.push_back({uint32_t(std::lround(own[i]->w * density)), uint32_t(std::lround(own[i]->h * density))});
    }
    SDL_free(own);
    for (Mode m : {Mode{1280, 720}, Mode{1600, 900}, Mode{1920, 1080}, Mode{2560, 1440}, Mode{3840, 2160}})
        if (m.width <= desktop.width && m.height <= desktop.height) modes.push_back(m);
    std::erase_if(modes, [](const Mode& m) { return m.width < 640; });
    std::sort(modes.begin(), modes.end(), [](const Mode& a, const Mode& b) {
        return a.width != b.width ? a.width < b.width : a.height < b.height;
    });
    auto same = [](const Mode& a, const Mode& b) { return a.width == b.width && a.height == b.height; };
    modes.erase(std::unique(modes.begin(), modes.end(), same), modes.end());
    return modes;
}

void ReadMonitors() {
    std::vector<Monitor> list;
    std::map<std::string, std::vector<Mode>> modes;
    int count = 0;
    SDL_DisplayID* displays = SDL_GetDisplays(&count);
    for (int i = 0; i < count; i++) {
        const SDL_DisplayMode* m = SDL_GetDesktopDisplayMode(displays[i]);
        if (!m) continue;
        float density = m->pixel_density > 0 ? m->pixel_density : 1.0f;
        Mode mode{uint32_t(std::lround(m->w * density)), uint32_t(std::lround(m->h * density))};
        list.push_back({DeviceName(displays[i], i + 1), i + 1, mode, displays[i] == SDL_GetPrimaryDisplay()});
        modes[list.back().device] = ReadModes(displays[i], mode);
    }
    SDL_free(displays);
    std::lock_guard lock(g_monitors_lock);
    g_monitors = std::move(list);
    g_modes = std::move(modes);
}

// main thread: the desktop's mode in pixels, whatever mode the display is in now, and the refresh rate it has now
void ReadDisplay() {
    ReadMonitors();
    SDL_DisplayID display = Display();
    if (const SDL_DisplayMode* m = SDL_GetDesktopDisplayMode(display)) {
        float density = m->pixel_density > 0 ? m->pixel_density : 1.0f;
        g_desktop_width = uint32_t(std::lround(m->w * density));
        g_desktop_height = uint32_t(std::lround(m->h * density));
    }
    const SDL_DisplayMode* now = SDL_GetCurrentDisplayMode(display);
    g_refresh = now && now->refresh_rate > 1 ? uint32_t(std::lround(now->refresh_rate)) : 0;
}

// main thread only
void ApplyNow() {
    SDL_Window* window = g_window.load();
    if (!window) return;
    const Settings& s = Get();
    std::string monitor;
    {
        std::lock_guard lock(UiLock());
        monitor = s.monitor;
    }
    // only when the setting changed, so a window dragged to another monitor stays there
    if (monitor != g_monitor) {
        g_monitor = monitor;
        SDL_SetWindowFullscreen(window, false);
        SDL_SyncWindow(window);
        int middle = int(SDL_WINDOWPOS_CENTERED_DISPLAY(FindDisplay(monitor)));
        SDL_SetWindowPosition(window, middle, middle);
        SDL_SyncWindow(window);
    }
    ReadDisplay();
    SDL_DisplayID display = Display();
    Mode desk{g_desktop_width, g_desktop_height}, out = Output();
    if (s.display_mode == DisplayMode::Windowed) {
        SDL_SetWindowFullscreen(window, false);  // out of a mode of ours too
        g_mode_changed = false;
        SDL_SetWindowBordered(window, true);
        // the window is sized in SDL's units, the output in pixels
        float density = SDL_GetWindowPixelDensity(window);
        if (density <= 0) density = 1.0f;
        int w = std::max(int(std::lround(out.width / density)), 1), h = std::max(int(std::lround(out.height / density)), 1);
        SDL_SetWindowSize(window, w, h);
        SDL_Rect area;
        if (SDL_GetDisplayUsableBounds(display, &area))
            SDL_SetWindowPosition(window, area.x + (area.w - w) / 2, area.y + (area.h - h) / 2);
    } else {
        // the desktop's own size is no mode change: the borderless kind of full screen, as the borderless setting
        SDL_DisplayMode mode{};
        bool change = s.display_mode == DisplayMode::Fullscreen && s.width && s.height &&
                      (s.width != desk.width || s.height != desk.height) &&
                      SDL_GetClosestFullscreenDisplayMode(display, int(s.width), int(s.height), 0, true, &mode);
        SDL_SetWindowFullscreenMode(window, change ? &mode : nullptr);
        SDL_SetWindowFullscreen(window, true);
        g_mode_changed = change;
    }
}

// what Windows calls the key: letters by what the layout makes of them, as its virtual-key codes are, the rest by
// their place on the keyboard; 0 for a key the table leaves out
int VirtualKey(SDL_Keycode key, SDL_Scancode code) {
    if (key >= SDLK_A && key <= SDLK_Z) return 'A' + int(key - SDLK_A);
    if (code >= SDL_SCANCODE_A && code <= SDL_SCANCODE_Z) return 'A' + int(code - SDL_SCANCODE_A);
    if (code >= SDL_SCANCODE_1 && code <= SDL_SCANCODE_9) return '1' + int(code - SDL_SCANCODE_1);
    if (code >= SDL_SCANCODE_F1 && code <= SDL_SCANCODE_F12) return 0x70 + int(code - SDL_SCANCODE_F1);
    if (code >= SDL_SCANCODE_KP_1 && code <= SDL_SCANCODE_KP_9) return 0x61 + int(code - SDL_SCANCODE_KP_1);
    switch (code) {
        case SDL_SCANCODE_0: return '0';
        case SDL_SCANCODE_BACKSPACE: return 0x08;
        case SDL_SCANCODE_TAB: return 0x09;
        case SDL_SCANCODE_RETURN:
        case SDL_SCANCODE_KP_ENTER: return 0x0D;
        case SDL_SCANCODE_PAUSE: return 0x13;
        case SDL_SCANCODE_CAPSLOCK: return 0x14;
        case SDL_SCANCODE_ESCAPE: return 0x1B;
        case SDL_SCANCODE_SPACE: return 0x20;
        case SDL_SCANCODE_PAGEUP: return 0x21;
        case SDL_SCANCODE_PAGEDOWN: return 0x22;
        case SDL_SCANCODE_END: return 0x23;
        case SDL_SCANCODE_HOME: return 0x24;
        case SDL_SCANCODE_LEFT: return 0x25;
        case SDL_SCANCODE_UP: return 0x26;
        case SDL_SCANCODE_RIGHT: return 0x27;
        case SDL_SCANCODE_DOWN: return 0x28;
        case SDL_SCANCODE_PRINTSCREEN: return 0x2C;
        case SDL_SCANCODE_INSERT: return 0x2D;
        case SDL_SCANCODE_DELETE: return 0x2E;
        case SDL_SCANCODE_LGUI: return 0x5B;
        case SDL_SCANCODE_RGUI: return 0x5C;
        case SDL_SCANCODE_KP_0: return 0x60;
        case SDL_SCANCODE_KP_MULTIPLY: return 0x6A;
        case SDL_SCANCODE_KP_PLUS: return 0x6B;
        case SDL_SCANCODE_KP_MINUS: return 0x6D;
        case SDL_SCANCODE_KP_PERIOD: return 0x6E;
        case SDL_SCANCODE_KP_DIVIDE: return 0x6F;
        case SDL_SCANCODE_NUMLOCKCLEAR: return 0x90;
        case SDL_SCANCODE_SCROLLLOCK: return 0x91;
        case SDL_SCANCODE_LSHIFT: return 0xA0;
        case SDL_SCANCODE_RSHIFT: return 0xA1;
        case SDL_SCANCODE_LCTRL: return 0xA2;
        case SDL_SCANCODE_RCTRL: return 0xA3;
        case SDL_SCANCODE_LALT: return 0xA4;
        case SDL_SCANCODE_RALT: return 0xA5;
        case SDL_SCANCODE_SEMICOLON: return 0xBA;
        case SDL_SCANCODE_EQUALS: return 0xBB;
        case SDL_SCANCODE_COMMA: return 0xBC;
        case SDL_SCANCODE_MINUS: return 0xBD;
        case SDL_SCANCODE_PERIOD: return 0xBE;
        case SDL_SCANCODE_SLASH: return 0xBF;
        case SDL_SCANCODE_GRAVE: return 0xC0;
        case SDL_SCANCODE_LEFTBRACKET: return 0xDB;
        case SDL_SCANCODE_BACKSLASH: return 0xDC;
        case SDL_SCANCODE_RIGHTBRACKET: return 0xDD;
        case SDL_SCANCODE_APOSTROPHE: return 0xDE;
        default: return 0;
    }
}

void ReleaseKeys() {
    for (auto& held : g_held) held = false;
}

// a key of the game window's: kept for KeyHeld, then GameInfo::message as WM_KEYDOWN or WM_KEYUP has it, then the host
void Key(const SDL_KeyboardEvent& e) {
    int vk = VirtualKey(e.key, e.scancode);
    if (!vk) return;
    g_held[vk] = e.down;
    // Shift, Ctrl and Alt are one key each to a window message, and to GetAsyncKeyState as well as a left and a right
    if (vk >= 0xA0 && vk <= 0xA5) {
        int left = vk & ~1;
        vk = 0x10 + (vk - 0xA0) / 2;
        g_held[vk] = g_held[left] || g_held[left + 1];
    }
    // with Alt held, and for Alt itself, Windows sends WM_SYSKEYDOWN, which no one here reads
    if ((e.mod & SDL_KMOD_ALT) || vk == 0x12) return;
    intptr_t lp = e.repeat ? intptr_t(1) << 30 : 0;
    SDL_Window* window = g_window.load();
    if (intptr_t result = 0; kGame.message && kGame.message(window, e.down ? kMsgKeyDown : kMsgKeyUp, uintptr_t(vk), lp, &result))
        return;
    if (e.down && !e.repeat) HostKeyDown(vk);
}

// a mouse button by its Windows code: left 1, right 2, middle 4
void Button(const SDL_MouseButtonEvent& e) {
    int vk = e.button == SDL_BUTTON_LEFT ? 1 : e.button == SDL_BUTTON_RIGHT ? 2 : e.button == SDL_BUTTON_MIDDLE ? 4 : 0;
    if (vk) g_held[vk] = e.down;
}

// The mouse cursor over the game when it fills the screen: hidden, but for the settings panel, which the mouse works
// too. There it shows as the mouse moves and goes again once it rests.
constexpr uint64_t kCursorRestMs = 2500;
uint64_t g_mouse_moved = 0;

bool HideCursor() {
    if (Get().display_mode == DisplayMode::Windowed || !g_focus) return false;
    return !panel::IsOpen() || !g_mouse_moved || SDL_GetTicks() - g_mouse_moved > kCursorRestMs;
}

// several times a second, and as the mouse moves
void FollowMouse() {
    SDL_Window* window = g_window.load();
    bool look = window && g_focus && g_look.wanted && g_look.wanted();
    if (look != g_looking) {
        SDL_SetWindowRelativeMouseMode(window, look);  // hides the cursor while it lasts
        g_looking = look;
    }
    if (!panel::IsOpen()) g_mouse_moved = 0;
    bool hide = HideCursor();
    if (hide == g_cursor_hidden) return;
    g_cursor_hidden = hide;
    if (hide) SDL_HideCursor();
    else SDL_ShowCursor();
}

// kOpenWindow
void Open(bool apply) {
    SDL_Window* window = g_window.load();
    CloseSplash();
    if (apply) ApplyNow();
    SDL_ShowWindow(window);
    SDL_RaiseWindow(window);
}

void Event(const SDL_Event& e) {
    {
        std::lock_guard lock(UiLock());
        if (UiPlatformEvent(&e)) return;
    }
    switch (e.type) {
        case SDL_EVENT_KEY_DOWN:
        case SDL_EVENT_KEY_UP:
            if (e.key.windowID == g_window_id) Key(e.key);
            return;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
        case SDL_EVENT_MOUSE_BUTTON_UP:
            if (e.button.windowID == g_window_id) Button(e.button);
            return;
        case SDL_EVENT_MOUSE_MOTION:
            if (e.motion.windowID != g_window_id) return;
            if (g_looking) g_look.motion(e.motion.xrel, e.motion.yrel);
            g_mouse_moved = SDL_GetTicks();
            FollowMouse();
            return;
        case SDL_EVENT_WINDOW_FOCUS_GAINED:
            if (e.window.windowID != g_window_id) return;
            g_focus = true;
            g_background = false;
            FollowMouse();
            return;
        case SDL_EVENT_WINDOW_MINIMIZED:
            if (e.window.windowID == g_window_id) g_background = true;
            return;
        case SDL_EVENT_WINDOW_RESTORED:
            if (e.window.windowID == g_window_id && g_focus) g_background = false;
            return;
        case SDL_EVENT_WINDOW_FOCUS_LOST:
            // a display mode of ours steps aside for the desktop here as on Windows, the window minimized: SDL does
            // that itself for an exclusive mode, and comes back to the mode with the window
            if (e.window.windowID != g_window_id) return;
            g_focus = false;
            g_background = true;
            ReleaseKeys();
            FollowMouse();
            return;
        case SDL_EVENT_WINDOW_DISPLAY_CHANGED:
        case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
        case SDL_EVENT_DISPLAY_ADDED:
        case SDL_EVENT_DISPLAY_REMOVED:
        case SDL_EVENT_DISPLAY_DESKTOP_MODE_CHANGED:
        case SDL_EVENT_DISPLAY_CURRENT_MODE_CHANGED:
        case SDL_EVENT_DISPLAY_CONTENT_SCALE_CHANGED:
            ReadDisplay();
            return;
        case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
            if (e.window.windowID != g_window_id) return;
            if (intptr_t result = 0; kGame.message && kGame.message(g_window.load(), kMsgClose, 0, 0, &result)) return;
            g_quit = true;
            return;
        case SDL_EVENT_QUIT:
            g_quit = true;
            return;
    }
    if (e.type != g_event.load()) return;
    SDL_Window* window = g_window.load();
    switch (e.user.code) {
        case kApplyDisplay:
            if (SDL_GetWindowFlags(window) & SDL_WINDOW_MINIMIZED) SDL_RestoreWindow(window);
            ApplyNow();
            break;
        case kOpenWindow:
        case kOpenWindowApply:
            Open(e.user.code == kOpenWindowApply);
            if (e.user.data1) static_cast<std::promise<void>*>(e.user.data1)->set_value();
            break;
        case kClose: {
            // as the close button
            SDL_Event close{};
            close.type = SDL_EVENT_WINDOW_CLOSE_REQUESTED;
            close.window.windowID = g_window_id;
            Event(close);
            break;
        }
    }
}

// to the main thread's queue; false before the window is there
bool Post(int32_t code, void* data = nullptr) {
    uint32_t type = g_event.load();
    if (!type || !g_window.load()) return false;
    SDL_Event e{};
    e.type = type;
    e.user.code = code;
    e.user.data1 = data;
    return SDL_PushEvent(&e);
}

}  // namespace

// main thread, once: the window as the settings have it, shown unless it waits hidden for a handover's first frames;
// false after telling the player why there is none
bool CreateGameWindow(bool show) {
    SDL_Window* window = Video() ? SDL_CreateWindow(Utf8(kGame.title).c_str(), 1280, 720,
                                                    SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE |
                                                        SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_HIDDEN)
                                 : nullptr;
    if (!window) {
        LOGE("window: no game window: %s", SDL_GetError());
        MessageBox(Utf8(kGame.short_title),
                   std::string("The game window could not be opened: ") + SDL_GetError() +
                       "\n\nThe game needs a desktop session (Wayland or X11) and a graphics driver with Vulkan.",
                   true);
        return false;
    }
    g_window_id = SDL_GetWindowID(window);
    g_window = window;
    // relaunched: the previous instance's window (kernel::Relaunch), so this one opens on the same monitor, where
    // the desktop tells a window its place (X11; Wayland keeps it to itself)
    int left, top, right, bottom;
    if (std::wstring rect = Argument(L"--window");
        std::swscanf(rect.c_str(), L"%d,%d,%d,%d", &left, &top, &right, &bottom) == 4) {
        SDL_SetWindowPosition(window, left, top);
        g_monitor = Get().monitor;
    }
    ApplyNow();
    // A hidden window's frames go nowhere on Wayland and its presents may wait for ever, which the handover's wait
    // for the first frames would not survive: there the window is up from the start.
    const char* driver = SDL_GetCurrentVideoDriver();
    if (show || !driver || std::string(driver) != "x11") SDL_ShowWindow(window);
    LOGI("window: SDL video driver %s", driver ? driver : "?");
    return true;
}

// main thread: the events until the window is closed, where Windows has its message loop
void RunEvents() {
    g_running = true;
    SDL_Event e;
    while (!g_quit) {
        // a menu opens and closes without an event, so the mouse is looked at between them too
        if (SDL_WaitEventTimeout(&e, 50)) Event(e);
        static uint64_t next = 0;
        if (uint64_t now = SDL_GetTicks(); now >= next) {
            next = now + 50;
            FollowMouse();
        }
    }
    g_running = false;
    // the desktop gets its mode back
    if (SDL_Window* window = g_window.load(); window && g_mode_changed) {
        SDL_SetWindowFullscreen(window, false);
        SDL_SyncWindow(window);
    }
}

void SetWindowTitle(const std::string& title) {
    if (SDL_Window* window = g_window.load()) SDL_SetWindowTitle(window, title.c_str());
}

// the game window's display's refresh rate, 0 when unreadable; any thread
uint32_t DisplayRefresh() { return g_refresh; }

void* Window() { return g_window.load(); }

void ApplyDisplay() { Post(kApplyDisplay); }

void OpenGameWindow(bool apply) {
    if (!g_window.load()) return;
    if (OnMain()) {
        Open(apply);
        return;
    }
    // answered once the main thread has done it, as SendMessage is
    std::promise<void> done;
    if (Post(apply ? kOpenWindowApply : kOpenWindow, &done)) done.get_future().wait();
}

void Quit() {
    if (!Post(kClose) && OnMain()) g_quit = true;
}

bool KeyHeld(int windows_vk) { return windows_vk >= 0 && windows_vk < 256 && g_focus && g_held[windows_vk]; }

bool WindowInBackground() { return g_background; }

void SetMouseLook(const MouseLook& look) { g_look = look; }

std::vector<Monitor> Monitors() {
    {
        std::lock_guard lock(g_monitors_lock);
        if (!g_monitors.empty()) return g_monitors;
    }
    return {{"", 1, Desktop(), true}};
}

std::vector<Mode> MonitorModes(const std::string& device) {
    std::lock_guard lock(g_monitors_lock);
    auto it = g_modes.find(device);
    return it == g_modes.end() ? std::vector<Mode>{} : it->second;
}

// The desktop's size in pixels on the game window's display. The main thread asks SDL; the others (the renderer's
// menu, each frame's Widescreen) get what it read last, at the window's start and at each change of display.
Mode Desktop() {
    if (OnMain() && Video()) ReadDisplay();
    return {g_desktop_width, g_desktop_height};
}

bool MessageBox(const std::string& title, const std::string& text, bool error, bool yes_no) {
    struct Box {
        const std::string& title;
        const std::string& text;
        bool error, yes_no, parent, answer;
    } box{title, text, error, yes_no, false, false};
    // SDL shows a box without its video started and from any thread, but while the main thread runs the window's
    // events the box is its to show
    bool hand_over = !OnMain() && g_running;
    box.parent = OnMain() || hand_over;  // the game window is touched on its own thread only
    auto show = [](void* data) {
        Box& b = *static_cast<Box*>(data);
        // No is what Enter and Escape give: a question here asks before something that may go wrong
        const SDL_MessageBoxButtonData yes_no[] = {
            {0, 1, "Yes"},
            {SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT | SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, "No"}};
        const SDL_MessageBoxButtonData ok[] = {
            {SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT | SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 1, "OK"}};
        SDL_MessageBoxData data_{};
        data_.flags = b.error ? SDL_MESSAGEBOX_ERROR : b.yes_no ? SDL_MESSAGEBOX_WARNING : SDL_MESSAGEBOX_INFORMATION;
        SDL_Window* window = g_window.load();
        data_.window = b.parent && window && !(SDL_GetWindowFlags(window) & SDL_WINDOW_HIDDEN) ? window : nullptr;
        data_.title = b.title.c_str();
        data_.message = b.text.c_str();
        data_.numbuttons = b.yes_no ? 2 : 1;
        data_.buttons = b.yes_no ? yes_no : ok;
        int pressed = 0;
        if (SDL_ShowMessageBox(&data_, &pressed)) {
            b.answer = pressed == 1;
            return;
        }
        // no display, or nothing on it that shows a message: the terminal gets it, and a question its careful answer
        LOGW("message box: %s (%s: %s)", SDL_GetError(), b.title.c_str(), b.text.c_str());
        std::fprintf(stderr, "%s: %s\n", b.title.c_str(), b.text.c_str());
        b.answer = !b.yes_no;
    };
    if (hand_over) SDL_RunOnMainThread(show, &box, true);
    else show(&box);
    return box.answer;
}

}  // namespace app
