#include "app/app.h"
#include "app/panel.h"
#include "common/europe.h"
#include "common/mouse.h"
#include "game/auto_aim.h"
#include "game/cheats.h"
#include "game/crosshair.h"
#include "game/field_of_view.h"
#include "game/hud.h"
#include "game/ui_patch.h"
#include "kernel/kernel.h"

extern bool g_ge_skip_intro, g_ge_skip_mission_intros;  // src/game/hooks.cpp
void GePadInput(int port, input::Pad& pad);  // pad_input.cpp: keyboard and scripted pad
extern uint32_t g_ge_keyboard_layout;        // pad_input.cpp

static bool Message(void* hwnd, uint32_t msg, uintptr_t wp, intptr_t lp, intptr_t* result) {
    return app::panel::Message(hwnd, msg, wp, lp, result) || mouse::Message(msg, lp, result);
}

// ---- Settings page: the port's own rows, and the panel in the colours of the game's menus

static const char* OnOff(bool on) { return on ? "ON" : "OFF"; }

static void DisplayRows() {
    static const char* const kNames[] = {"AUTOMATIC", "ON", "OFF"};
    if (int step = app::panel::OptionRow("WIDESCREEN", kNames[app::g_widescreen < 3 ? app::g_widescreen : 0])) {
        app::g_widescreen = uint32_t(app::panel::Wrap(int(app::g_widescreen), step, 3));
        app::Save();
    }
    const std::string fov = std::to_string(g_ge_field_of_view) + (g_ge_field_of_view == kOriginalFov ? " (ORIGINAL)" : "");
    if (int step = app::panel::OptionRow("FIELD OF VIEW", fov.c_str())) {
        g_ge_field_of_view = uint32_t(app::panel::StepRange(int(g_ge_field_of_view), kMinFov, kMaxFov, 5, step));
        app::Save();
    }
}

static void FlagRow(const char* label, bool& flag) {
    if (!app::panel::OptionRow(label, OnOff(flag))) return;
    flag = !flag;
    app::Save();
}

static void KeyboardRow() {
    static const char* const kNames[] = {"WASD", "ZQSD"};
    if (int step = app::panel::OptionRow("KEYBOARD LAYOUT", kNames[g_ge_keyboard_layout == 1])) {
        g_ge_keyboard_layout = uint32_t(app::panel::Wrap(g_ge_keyboard_layout == 1, step, 2));
        app::Save();
    }
}

static void GameRows() {
    app::panel::Section("GAME");
    const std::string speed = std::to_string(mouse::sensitivity) + "%";
    if (int step = app::panel::OptionRow("MOUSE SENSITIVITY", speed.c_str())) {
        mouse::sensitivity = uint32_t(app::panel::StepRange(int(mouse::sensitivity), 10, 400, 10, step));
        app::Save();
    }
    FlagRow("INVERT MOUSE", mouse::invert_y);
    KeyboardRow();
    FlagRow("AUTO AIM", g_ge_auto_aim);
    FlagRow("CENTERED CROSSHAIR", g_ge_centered_crosshair);
    FlagRow("ORIGINAL HUD", g_ge_original_hud);
    FlagRow("SKIP INTRO VIDEOS", g_ge_skip_intro);
    FlagRow("SKIP MISSION INTROS", g_ge_skip_mission_intros);
}

static void CheatRows() {
    app::panel::Section("THE GAME'S CHEAT CODES");
    for (CheatCode& code : g_cheat_codes) FlagRow(code.label, code.on);
    app::panel::Section("MORE CHEATS (CAMPAIGN)");
    FlagRow("INVINCIBILITY", g_ge_invincible);
    FlagRow("UNLIMITED AMMO", g_ge_unlimited_ammo);
}

static void RestoreCheatRows() {
    for (CheatCode& code : g_cheat_codes) code.on = false;
    g_ge_invincible = g_ge_unlimited_ammo = false;
    app::Save();
}

static void RestoreGameRows() {
    mouse::sensitivity = 100;
    g_ge_keyboard_layout = 0;
    mouse::invert_y = g_ge_centered_crosshair = g_ge_original_hud = false;
    g_ge_skip_intro = g_ge_auto_aim = true;
    g_ge_skip_mission_intros = false;
}

// the panel's text in the menus' own typeface, read from the player's disc
static void Loaded() {
    static std::vector<uint8_t> font;
    if (!kernel::ReadGameFile("D:\\data\\shared\\ui\\fe\\fonts\\eurostib.ttf", font) || font.empty()) return;
    constexpr float kDrawn = 40.0f, kShown = 18.0f;  // drawn large, as the panel grows with the window
    ImFontConfig config;
    config.FontDataOwnedByAtlas = false;
    ImGuiIO& io = ImGui::GetIO();
    if (ImFont* f = io.Fonts->AddFontFromMemoryTTF(font.data(), int(font.size()), kDrawn, &config)) {
        f->Scale = kShown / kDrawn;
        io.FontDefault = f;
    }
}

static void Init() {
    app::panel::SetColors({
        .background = {0.05f, 0.04f, 0.02f, 0.96f},
        .border = {0.62f, 0.50f, 0.24f, 0.90f},
        .line = {0.62f, 0.50f, 0.24f, 0.45f},
        .text = {0.93f, 0.63f, 0.10f, 1.0f},
        .heading = {0.92f, 0.88f, 0.74f, 1.0f},
        .selected = {0.36f, 0.31f, 0.17f, 1.0f},
        .tab = {0.14f, 0.11f, 0.06f, 1.0f},
        .tab_hovered = {0.27f, 0.23f, 0.12f, 1.0f},
        .button = {0.17f, 0.14f, 0.08f, 1.0f},
        .button_hovered = {0.45f, 0.38f, 0.20f, 1.0f},
    });
    app::panel::AddRows({"RESOLUTION", DisplayRows, [] { app::g_widescreen = 0; g_ge_field_of_view = kOriginalFov; }});
    app::panel::AddRows({"AUDIO MODE", GameRows, RestoreGameRows});
    app::panel::AddTab({kCheatTab, CheatRows, RestoreCheatRows});
    InstallUiPatches();
}

// what the runtime asks of the game; strings must be set, hooks may stay null
const app::GameInfo app::kGame = {
    .title = L"GoldenEye: Rogue Agent",               // window and splash
    .short_title = L"GoldenEye",             // message boxes
    .name = L"GoldenEyeRA",               // window classes, crash dumps, handover event
    .log = "goldeneye",                        // log file prefix
    .settings = "settings.toml",          // settings file beside the exe
    .splash = L"splash",                  // optional splash.png or splash.bmp beside the exe
    .missing = L"Put the game in the assets folder: its disc image (.iso), or default.xbe with its folders beside it.",
    .images = {{"default.xbe", "GoldenEyeRA"}},  // each recompiled xbe and its exe, for title launches
    .options = {{"skip_intro", &g_ge_skip_intro, nullptr},  // game settings kept in the settings file
                {"skip_mission_intros", &g_ge_skip_mission_intros, nullptr},
                {"auto_aim", &g_ge_auto_aim, nullptr},
                {"centered_crosshair", &g_ge_centered_crosshair, nullptr},
                {"original_hud", &g_ge_original_hud, nullptr},
                {"cheat_invincible", &g_ge_invincible, nullptr},
                {"cheat_unlimited_ammo", &g_ge_unlimited_ammo, nullptr},
                {g_cheat_codes[kFullHealth].setting, &g_cheat_codes[kFullHealth].on, nullptr},
                {g_cheat_codes[kPaintball].setting, &g_cheat_codes[kPaintball].on, nullptr},
                {g_cheat_codes[kGoldeneye].setting, &g_cheat_codes[kGoldeneye].on, nullptr},
                {g_cheat_codes[kEyePowers].setting, &g_cheat_codes[kEyePowers].on, nullptr},
                {g_cheat_codes[kAllLevels].setting, &g_cheat_codes[kAllLevels].on, nullptr},
                {g_cheat_codes[kAllSkins].setting, &g_cheat_codes[kAllSkins].on, nullptr},
                {g_cheat_codes[kOneLife].setting, &g_cheat_codes[kOneLife].on, nullptr},
                {"widescreen", nullptr, &app::g_widescreen},
                {"field_of_view", nullptr, &g_ge_field_of_view},
                {"keyboard_layout", nullptr, &g_ge_keyboard_layout},
                {"mouse_sensitivity", nullptr, &mouse::sensitivity},
                {"mouse_invert_y", &mouse::invert_y, nullptr}},
    .load = nullptr,                      // reads more from the settings file's toml::table
    .save = nullptr,                      // writes more into it
    .init = Init,                         // after the settings load, before the window and boot
    .loaded = Loaded,                     // image in memory, before its entry point runs
    .window = mouse::Start,               // the game window is up
    .message = Message,                   // window messages first; true takes one
    .ui = app::panel::Draw,               // ImGui drawing each frame, the settings panel on F10
    .pad = GePadInput,                    // keyboard as port 0, scripted pad (pad_input.cpp)
    .rumble = nullptr,                    // changes a rumble before it is set
    .max_fps = 60,                        // its clock counts 1/60 s and takes each frame for one at least
    .adapt = AdaptEurope,                 // the European discs' program (europe.cpp)
};
