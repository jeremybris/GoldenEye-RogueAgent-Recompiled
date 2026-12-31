GOLDENEYE: ROGUE AGENT (XBOX) - RECOMPILED, LINUX BUILD
An unofficial native Linux port of the original Xbox version of GoldenEye: Rogue Agent.
https://github.com/jeremybris/GoldenEye-RogueAgent-Recompiled

This download contains NO game code and NO game data. You need your own copy of the game:
a disc image (.iso) of GoldenEye: Rogue Agent for the original Xbox, made from your own disc: the USA
release, the European one in English, Italian, Dutch and Swedish, or the Spanish one.
Not affiliated with or endorsed by Electronic Arts, MGM, Danjaq or Microsoft.


HOW TO START

The AppImage: make it executable, put your disc image (.iso) into a folder named "assets" beside it,
and start it. A disc image somewhere else:  ./GoldenEyeRA-*.AppImage --game "/path/GoldenEye.iso"

The .tar.xz archive, the same files as a plain folder:

1. Extract the whole archive into a folder you can write to:  tar -xf GoldenEyeRA-*-Linux-x64.tar.xz
2. Copy your disc image (.iso) into the "assets" folder.
3. Start GoldenEyeRA (from a terminal: ./GoldenEyeRA).

The FIRST start translates the game's code from your disc image for your PC. A progress window
shows while it works; it takes a few minutes and happens only once.

To use a disc image where it is, without copying it:  ./GoldenEyeRA --game "/path/GoldenEye.iso"


REQUIREMENTS

A 64-bit x86 Linux with glibc 2.35 or newer (Ubuntu 22.04, Debian 12, Fedora 36, SteamOS 3 and later).
A graphics card and driver with Vulkan 1.3. X11 or Wayland. About 4 GB of free space including your
disc image.

If the archive has no "compiler/llvm" folder, the first start needs Clang and LLD from your system:
  Ubuntu / Debian:  sudo apt install clang lld
  Fedora:           sudo dnf install clang lld
  Arch:             sudo pacman -S clang lld


SETTINGS AND CONTROLS

Pause and choose Options > Recomp Settings, or Profile Options > Recomp Settings in the main menu.
F10 opens them anywhere. Quit Game is the last row of the main menu.
The keyboard and mouse controls are listed in README.md on the project's page.


WHERE THINGS ARE

Beside the program; for the AppImage in ~/.local/share/GoldenEyeRA (or $XDG_DATA_HOME/GoldenEyeRA):

  hdd/E/UDATA/4541005d/ .. your saves
  settings.toml .......... your settings
  logs/goldeneye.log ..... the log of the last run
  shadercache/ ........... compiled shaders (safe to delete); the AppImage's are in cache/shaders
  GoldenEyeRA.so ......... the game's code, translated on your PC at the first start; the AppImage's is in build/

In the plain folder, keep GoldenEyeRA, libdxcompiler.so and the compiler and assets folders together.
Saves are the same files as the Windows build's: copy "hdd" across to carry on.
Under RecompLauncher (recomplauncher.com) these are in the "recompdata" folder instead, and the
launcher asks for your disc image, so nothing goes in "assets".


KNOWN ISSUES

The Linux build is new. It has been run on a software Vulkan driver (llvmpipe) under X11 only: the menus,
a new game, the start of four missions, saving and loading a profile, Recomp Settings and Quit Game.
A virtual controller worked. A real graphics card, a real controller, Wayland, HDR, several monitors and system link are untested.

To report a problem, describe where you were and attach logs/goldeneye.log:
https://github.com/jeremybris/GoldenEye-RogueAgent-Recompiled/issues


CREDITS AND LICENCES

Built on Xbox XBE Recomp by TGP482 (MIT): https://github.com/TGP482/XboxXBE-Recomp
The libraries built into the program are listed in compiler/THIRD_PARTY.txt. When the compiler
folder holds Clang and LLD, they are from the LLVM project (compiler/llvm/LLVM-LICENSE.txt).
libdxcompiler.so is Microsoft's DirectX Shader Compiler. The AppImage starts with the AppImage
project's runtime (MIT): https://github.com/AppImage/type2-runtime This port's own code is MIT licensed
(LICENSE.txt). The game belongs to its owners.
