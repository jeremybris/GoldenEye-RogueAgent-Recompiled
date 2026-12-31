NEW: Play the entire campaign in split-screen co-op.

# GoldenEye: Rogue Agent - XBE Recomp

<a href="https://recomplauncher.com"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a>

An unofficial native Windows and Linux port of the original Xbox version of GoldenEye: Rogue Agent, with extended graphics options and other enhancements.

This port was created using the [Xbox XBE Recomp](https://github.com/TGP482/XboxXBE-Recomp) tool.

> [!NOTE]
> This project does not include any game assets. You must provide the files from your own legally acquired copy of the game to install or build.

## Installation

Download `GoldenEyeRA-<version>-Windows-x64.zip` from [Releases](https://github.com/jeremybris/GoldenEye-RogueAgent-Recompiled/releases) and extract all of it into a folder you can write to. To build it yourself instead, see [Building](#building).

- Put your game files in the `assets` folder. This can be an ISO, or the extracted data files. Three releases work: the USA one, the European one in English, Italian, Dutch and Swedish, and the Spanish one (GoldenEye: Agente Corrupto). The European disc asks for the language at each start, as on the console.
- Run `GoldenEyeRA.exe`. The first start compiles the game's code for your PC, this only happens once.
- Recomp settings are in the game's own menus: pause and choose **Options > Recomp Settings**, or **Profile Options > Recomp Settings** in the main menu. F10 opens them anywhere.
- **Quit Game**, the last row of the main menu, closes the game. From a level, pause and choose **Quit** first: that goes to the main menu.
  - Controller: D-pad or left stick to move and change, A for the next value, B to go back. A new monitor, display mode or resolution waits for X or the Apply button. Everything else applies at once.

To use a disc image or a folder of extracted files where it is, instead of the `assets` folder, start the game with `--game`: `GoldenEyeRA.exe --game "D:\Games\GoldenEye.iso"`.

### Linux

Download `GoldenEyeRA-<version>-Linux-x64.AppImage` instead. Make it executable, put your disc image in a folder named `assets` beside it and run it. Settings, saves, logs and the compiled code go into `~/.local/share/GoldenEyeRA` (or `$XDG_DATA_HOME/GoldenEyeRA`).

`GoldenEyeRA-<version>-Linux-x64.tar.xz` holds the same files as a plain folder, for a system that cannot run AppImages or to keep everything in one place: extract it, put your disc image in its `assets` folder and run `./GoldenEyeRA`.

The first start compiles the game's code with the compiler in the download. Settings and saves are the same files as on Windows, so copy `hdd` across to carry on. It is a native build: SDL3 for the window, input and sound, and Vulkan for the picture.

The Linux build is new and has only been run on a software Vulkan driver under X11. A real graphics card, a real controller, Wayland, HDR, several monitors and system link are untested there.

### With RecompLauncher

The release archives carry a `recomplauncher.json`, so [RecompLauncher](https://recomplauncher.com) can ask for your disc image, compile the game's code without a window, show the settings on the game's page and back up your saves. The game then keeps everything it writes (settings, saves, logs, caches, texture packs and the compiled code) in `recompdata` inside its folder instead of beside the exe. To carry on with files from a copy you ran without the launcher, copy its `hdd` folder and `settings.toml` into `recompdata`.

## Features

### Display
- **Monitor** - Picks the monitor the game shows on, for Fullscreen and Borderless (and where Windowed opens). Lists every connected monitor by its Windows number and desktop resolution.
- **Display Mode** - Switch between Fullscreen, Borderless (the default, at the desktop's resolution) and Windowed. Fullscreen and Borderless hide the mouse cursor. In Recomp Settings it shows while you move the mouse.
- **Resolution** - Defaults to your desktop resolution, replacing the original 640x480 resolution.
- **Render Resolution** - Renders the game at 20% to 200% of the output resolution, allowing supersampling or downscaling independent of the window size.
- **V-Sync** - Reduces screen tearing.
- **HDR Output** - Enables HDR10 output on displays with Windows HDR turned on, detected automatically. Highlights extend up to the display's peak brightness.
- **Shader Cache** - Compiled shaders are kept in `shadercache`, so an effect can only stutter the first time it is ever drawn. The folder can be deleted, it fills again.
- **Max Frame Rate** - 30, 60 (the default), 120, 180 or 240. The game's own clock counts in 60ths of a second, so the game itself always runs at 60 or below: above that, the port draws extra pictures between two of the game's frames, with everything part of the way along. The game's own frame goes up after them, so the controls answer about 10 ms later than at 60 (14 at 240), and each extra picture costs the graphics card as much as a frame. With V-Sync on, no more pictures are made than the monitor can show (120 on a 144 Hz one).
- **Colour Blind Mode** - Adjusts the colours for Protanopia, Deuteranopia or Tritanopia.

### Graphics
- **Renderer** - Choose between DirectX 12, DirectX 11 and Vulkan. Linux always uses Vulkan.
- **Multisample Antialiasing (MSAA)** - Enables 2x, 4x or 8x MSAA to smooth jagged edges while preserving a sharp image.
- **Anisotropic Filtering** - Forces the selected anisotropic filtering level on all textures.

### Textures
- **Texture Replacement** - Replaces the game's textures with the .dds or .png images in the textures\replacement folder beside the exe.
- **Texture Dumping** - Saves every texture the game uses into the textures\dumps folder beside the exe.
- **Dump Format** - Choose between PNG or DDS, which keeps the original compression and mipmaps.

### Keyboard and Mouse
The mouse turns the view directly, without the stick's ramp or dead zone. The keys are for the game's default button layout, *Precision*.

| In play | | In menus | |
|---|---|---|---|
| W A S D | Move | Arrows, W A S D | Move |
| Mouse | Look | Enter, Space | Select (A) |
| Left button | Fire right | Esc, Backspace | Back (B) |
| Right button | Scope, grenade, fire left | Q / R | X / Y |
| R | Reload | P | START |
| C, left Ctrl | Crouch | | |
| E / Q | Right / left action | | |
| F, middle button | Melee | | |
| Left Shift, Space | Activate the eye | | |
| 1 2 3 4 | Hack, MRI, shield, throw | | |
| Esc / Tab | Pause / BACK | | |

Mouse Sensitivity, Invert Mouse and Keyboard Layout are in Recomp Settings. **Keyboard Layout** set to ZQSD is for French (AZERTY) keyboards: Z Q S D move, and A does what Q does in the table. It changes while you play.

### Game
- **Widescreen** - Automatic, On or Off, changed while you play. It is the game's own 16:9 mode: a wider view, with the HUD in proportion and moved out to the edges of the screen (see Original HUD). Automatic turns it on when the resolution is wide. On in a 4:3 resolution, or Off in a wide one, adds black bars.
- **Field of View** - 60 to 110 degrees across a 4:3 screen, in steps of 5; widescreen adds to that at the sides. 70 is the original. More shows more around you, with everything, your gun included, further away. Scopes and scenes that move the view stay as they are.
- **Auto Aim** - On by default, as in the original game, which turns your view along with an enemy under the crosshair and has no setting for that. Off, the view goes only where you point it, with mouse or stick. Off also overrules Auto-Aim in the game's own Controller Options, which bends shots toward enemies near the crosshair.
- **Centered Crosshair** - Puts the crosshair in the middle of the screen (off by default). The original game has it a third of the way down, and the whole view with it, so shots land on it either way. On, you see less of the floor and more of the ceiling, and the gun sits lower.
- **Original HUD** - In widescreen, puts the HUD back where the original game has it: health, ammo, grenades and the rest end where a 4:3 screen would, away from the edges (off by default). No effect in 4:3.
- **Skip Intro Videos** - Leaves out the logo movies and the opening story movie (on by default). **Skip Mission Intros** leaves out the story movie before every later mission too.

### Cheats
**Cheat Codes**, below Recomp Settings in the pause menu's Options and in Profile Options, has a switch for each of the game's own codes. All are off by default, can be switched while you play, and stop when switched off. The codes themselves still work too.
- **Full Health And Armor** - Fills both up again after every hit. A hit that takes everything at once still kills. Campaign only.
- **Full GoldenEye Energy** - The eye's energy stays full. Campaign only.
- **All Eye Powers** - All four powers in every mission. Campaign only.
- **Paintball Mode** - Shots leave paint instead of bullet marks. Multiplayer only, as in the original: the missions have no paint marks.
- **All Levels And Multiplayer Extras** - Every mission, multiplayer map and power-up can be chosen. Unlike the code, it leaves the progress in your profile alone: switched off, you are back where you were.
- **All Multiplayer Skins** - Every multiplayer character can be chosen.
- **One Life Mode** - Adds that difficulty to the campaign's list.

Two more, campaign only:
- **Invincibility** - Hits, explosions and falls take no health or armour. Deaths the game stages itself, such as a drop into a pit, still count, so a level cannot get stuck.
- **Unlimited Ammo** - Reloads and grenades take nothing from what you carry, and you get a grenade if you had none left. You still reload. A gun that ran dry before you turned this on is gone: the game throws it away.

### Split-Screen Campaign
A second player can join any mission: press START on the second controller during play to come in on the lower half of the screen, and again to leave. With one controller, player one can use the keyboard and mouse, and START on that controller brings in player two.

- **Same abilities** - Player two has the same health, weapons, grenades and eye powers as player one, and looks like one of the mission's guards.
- **Coming back** - A player who dies cannot be revived. They come back next to the other one, once that one has not lost health for 5 seconds. Lost armor does not count. If both are dead, the game goes back to the last checkpoint with both players in.
- **Staying together** - When the mission moves one player somewhere else, the other one is brought along.
- **Leaving** - Unplugging the second controller for 3 seconds takes player two out as well. Progress is saved as player one's.

### Controller
Supports Xbox, PlayStation and Switch controllers, with hot plugging and rumble. If one does nothing, look for `input:` in the newest file in the `logs` folder: it says which controllers were found and whether a press on them reached the game. Please attach that log when you report it.

- **Cutscenes** - Hold A for half a second to skip one, also the first time it plays. A video that covers the loading of the next area can be skipped once that area is ready.
- **Gun vibration** - A shot shakes the side of the hand that fired it: left, right, or both for a two-handed gun. It follows the game's own vibration setting.

### General
- **Pause On Focus Loss** - Pauses the game and its sound while the window is in the background or minimized.
- **Audio Mode** - Plays in 5.1 surround, stereo or mono, picked automatically by default.

### Miscellaneous
- **Boot Splash** - Place a `splash.png` (or `.bmp`) beside the exe to display a splash screen at launch.

## System Requirements

### Minimum
- **OS**
  - Windows 10 64-bit, or 64-bit x86 Linux with glibc 2.35 or newer (Ubuntu 22.04, Debian 12, SteamOS 3)
- **GPU** with support for Direct3D 12, Direct3D 11 or Vulkan 1.3 (Vulkan 1.3 on Linux)

## Building

These steps are for Windows, see [Building on Linux](#building-on-linux) for the other.

### 1. Clone the Repository
Clone this repository using [Git](https://git-scm.com/).

### 2. Add the Required Game Files
Place your extracted game data files in the `assets` folder. `default.xbe` must be there, with the game's folders beside it. Building needs the USA release; the finished program then runs the European and the Spanish one as well.

### 3. Install Dependencies
Install Visual Studio 2022 with **Desktop development with C++**, **C++ Clang tools for Windows** and **C++ CMake tools for Windows** (`build.bat` offers to add the last two).

### 4. Build the Project
Run `build.bat`. The first build recompiles the game and takes a while. The exe is written to `out\build\release`.

### 5. Pack a Release
Run `release.bat v0.1.0` with the release's version (needs [7-Zip](https://www.7-zip.org)). It writes `GoldenEyeRA-v0.1.0-Windows-x64.zip`, with `recomplauncher.json` beside the exe and no game code.

### Building on Linux
1. Install the tools and the packages SDL builds against. On Ubuntu or Debian (CMake must be 3.25 or newer):
   ```sh
   sudo apt install clang lld cmake ninja-build git python3 pkg-config libx11-dev libxext-dev libxrandr-dev \
     libxcursor-dev libxi-dev libxfixes-dev libxss-dev libxkbcommon-dev libxtst-dev libwayland-dev \
     wayland-protocols libegl-dev libgl-dev libgles-dev libdrm-dev libgbm-dev libdecor-0-dev libasound2-dev \
     libpulse-dev libpipewire-0.3-dev libdbus-1-dev libudev-dev
   ```
2. Run `GE_ISO="<your image>.iso" tools/build.sh`. It takes `default.xbe` from your disc image, which must be the USA release, and writes `GoldenEyeRA`, `libdxcompiler.so` and `compiler` to `out/build/linux-release`.
3. Start `out/build/linux-release/GoldenEyeRA --game "<your image>.iso"`. The first start compiles the game's code.

`tools/package-linux.sh v0.1.4 --llvm /usr/lib/llvm-15` packs a release with that Clang and LLD in it. A build runs on systems with the glibc of the one it was built on or newer, so releases are built on Ubuntu 22.04. `tools/package-appimage.sh GoldenEyeRA-v0.1.4-Linux-x64.tar.xz` then makes the AppImage of it (needs `squashfs-tools`).

## Status

Checked with scripted input on Direct3D 12: all 19 campaign levels and 32 multiplayer maps start and draw, new profile to first mission, saving and loading a profile, pausing, one-minute fights at 60 fps. 120 fps in seven levels, a multiplayer match, the menus and a movie, 240 in two levels, with the same shots at the same moments as at 60; both held at 1920x1200 on an integrated Intel Arc B390 in the level with the most to draw of those. 180 only in the pause menu. 120 on Direct3D 11 and Vulkan in one level. Direct3D 11 and Vulkan: one level each. Quit Game from the main menu, with and without a level played first. Recomp Settings from both menus, with resolution and widescreen changed in a level. Cheats: hits, own grenades, a shotgun and grenades in two levels, switched on in the menu during a level, and no effect in a multiplayer map. Cheat Codes from both menus, and each code on and off: health, armor and energy in a level, the eye powers switched on during one, paint marks in a system link match, the lists of missions, maps, skins and difficulties, and the profile's progress after a mission it had not reached. Falls and pits with Invincibility are not checked yet. Skipping a mission's intro and one movie inside a mission with A held; the movie at a mission's end is not checked yet. Gun vibration, read from what is sent to the controller: one gun in either hand, both at once, two two-handed guns, a reload and a grenade. Centered Crosshair on and off: where shots land in 4:3 and widescreen, a rifle's scope, switched both ways in the menu with the scope up, the eye powers, and a system link match; split screen is not checked yet. Punches and the Mag-Rail at 20, 30 and 60 fps: one hit a punch and one shot a pull, at the same moments. Every row of Recomp Settings, Apply and Defaults with a stand-in Xbox controller, D-pad and stick. Two virtual Xbox controllers plugged in during a level: walking, firing, vibration, player two joining, and unplugging. Frame times in borderless: no late frame during play in a level whose shaders are in the cache. With an empty cache the game's shaders are compiled in the background while it starts, and a new effect then held the picture for up to about 50 ms in the two levels measured, where it was 200 ms and more. A gap of 50 ms or more, loading included, is written to the log as `stutter:` with what filled it. With the arguments and folder RecompLauncher gives it: compiling, cut short and carried on, an update in place, a new profile saved and loaded, Quit Game, and the main menu from extracted files.

On Linux, with a software Vulkan driver under X11 and keyboard and mouse: the first start's compiling, the menus, a new profile to the first mission, three other missions for a short while, saving and loading a profile, Recomp Settings with F10, borderless and windowed, sound reaching the output, and Quit Game. A virtual Xbox controller played in a mission and changed Recomp Settings. A held skipped a mission's intro, and shots from the right hand were seen for vibration. With the arguments and folder RecompLauncher gives it: a wrong copy refused, compiling, cut short and started again, every setting read from its file, and a start as far as the movie that plays when the title screen is left alone. The AppImage, run as it is and unpacked the way RecompLauncher does it: the first start or setup step, then the title screen.

Split-screen campaign, with scripted input: in all 19 levels joining, a fight, a death and coming back, over the three renderers. Leaving and joining again, both players dead, pausing, Restart Level, Quit, the second controller unplugged, one controller with the keyboard, player two's gun, grenades and eye powers, Invincibility and Unlimited Ammo, 120 fps, what can still happen to a dead player's body before they come back, and on Linux joining, coming back and leaving. Not checked yet: real controllers, finishing a mission, a checkpoint saved and loaded and a movie inside a mission with two players, and player two picking up weapons.

Field of View and Auto Aim: all 19 campaign levels over the three renderers at 110 degrees with Auto Aim off, and one level at 60, 70, 90 and 110. With the same mouse movement, the view follows a guard with Auto Aim on and stays where it was pointed with it off; the same for the game's own Auto-Aim. A rifle's scope at 70 and 110, Field of View with Centered Crosshair and in split screen, both rows changed in the menu during a level, and one level on Linux. Not checked yet: a match, the European disc, and Auto Aim off in split screen.

The HUD at the edges in widescreen: all 19 campaign levels over the three renderers, the split-screen campaign, a system link match, Widescreen switched both ways during a level, 4:3 left as it was, and Original HUD alone, in split screen and in a match, switched both ways during a level; on Linux one level, alone and in split screen. Not checked yet: a match with four players on one screen. The picked eye power shows large in every level that has it, in split screen for each player, and after switching Original HUD or Widescreen during a level.

Keyboard Layout: on Linux with a French layout and real key presses, every moved key in a level and in the menus, switched during a level; on Windows only the setting itself.

The European disc: the language menu, the menus and the first mission in Italian and Swedish, a profile saved with the USA disc, Recomp Settings from the pause menu, quitting to the main menu, and all 19 campaign levels with a second player joining, over the three renderers; on Linux the first start's compiling, the title screen in Italian and one level. Not checked yet: multiplayer and the movies with it.

The Spanish disc: the first start's compiling, the intro videos, the title screen, the menus and the first mission in Spanish, Recomp Settings from the pause menu, quitting to the main menu, and all 19 campaign levels with a second player joining, over the three renderers; on Linux the first start's compiling, the title screen and one level. Not checked yet: multiplayer with it.

Not checked yet: a full playthrough, moving from one mission to the next, the original's split-screen multiplayer, system link, a real controller, Recomp Settings with the game as extracted files instead of a disc image, a full 7.3 GB disc dump, RecompLauncher itself, and Linux with a real graphics card, a controller or Wayland. Xbox Live does not work.

## Testing tools

- `tools\test.sh <name> <seconds,...> [level] [input script]` builds, runs a separate copy, and saves frames to `analysis\`. See the notes at its top.
- `WINDOW=1` with `test.sh` pictures the window itself, with the Recomp Settings panel. `tools\bigf.py` unpacks a menu page's `.big`, `tools\aptdis.py` lists its scripts.
- `tools\sweep.ps1 -Levels 1_3,1_10` starts several levels side by side.
- `tools\live.py` finds which recompiled functions write an address, `tools\calls.sh` which ones call a function.
- `tools\cursor.ps1 -Mode borderless -At 5,8` reports the window's place and whether the mouse cursor shows. It covers the screen while it runs.
- `GE_LEVEL=1_50` in the environment starts in that level.

## Credits

- [Xbox XBE Recomp](https://github.com/TGP482/XboxXBE-Recomp), the recompiler and runtime this is built on.
- [XenonRecomp](https://github.com/hedge-dev/XenonRecomp) for the overridable function layout and instruction hooks.
- [Zydis](https://github.com/zyantific/zydis) for decoding x86 instructions, [toml++](https://github.com/marzer/tomlplusplus) for the configs, [Dear ImGui](https://github.com/ocornut/imgui) for the settings overlay and [SDL](https://github.com/libsdl-org/SDL) for the window, input and controllers.

## Licence

MIT, see [LICENSE](LICENSE). The SDK in `sdk/` has its own MIT licence, [sdk/LICENSE](sdk/LICENSE), and the libraries it uses are listed in [sdk/THIRD_PARTY.txt](sdk/THIRD_PARTY.txt). None of this covers the game, which belongs to its owners.
