# Heavenly Sword — static recompilation for PC (macOS; Windows and Android experimental)

<a href="https://recomplauncher.com"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a>

🌐 **English** · [Português (BR)](README.pt-BR.md)

A native port of **Heavenly Sword** (PS3, disc `BCUS98132`, v01.00) to
**macOS/arm64**, built with static recompilation: the game's PowerPC and SPU
code is translated to C/C++ and compiled into a native executable, with
graphics on Metal. It is not an emulator. The same translation also builds
for **Windows** (x86_64, Vulkan or D3D12, experimental) and **Android**
(arm64, Vulkan, in progress on a Snapdragon tablet).

**It boots, plays the prologue through and runs chapter 1's fort battle**,
at 59.7–59.8 fps mean in clean courtyard probes on Apple silicon (menus and
videos stay at the game's 30). The [app](#the-app) (latest release: v0.1.4)
or [a terminal](#building-from-source) rebuilds the game from your own disc.

| Platform | State | How to get it |
| --- | --- | --- |
| **macOS** (Apple silicon) | ✅ the main platform: prologue and chapter 1, a sustained 60 fps in the heaviest fight | [the app](#on-macos), installed with one Terminal line |
| **Windows** (x86_64) | 🧪 experimental: plays, 23–28 fps in the prologue battle at 1440p | [built from source](#on-windows-experimental) (Vulkan, or D3D12) |
| **Android** (arm64) | 🚧 in progress: boots, plays the prologue and chapter 1; 21–22 fps in chapter 1's fight at 720p on a Snapdragon 8s Gen 4 tablet, aiming for a steady 30 | [an APK built on your Mac](#on-android-in-progress) from your own disc |
| **Linux** | ⏳ planned | |

| | |
| --- | --- |
| [<img src="docs/screenshots/01-main-menu.png" width="420" alt="Main menu: Start New Game, Subtitles">](docs/screenshots/01-main-menu.png)<br>The main menu | [<img src="docs/screenshots/02-attract-video.png" width="420" alt="The menu's attract video">](docs/screenshots/02-attract-video.png)<br>The menu's attract video (Bink) |
| [<img src="docs/screenshots/04-prologue-army.png" width="420" alt="The army charging in the prologue cinematic">](docs/screenshots/04-prologue-army.png)<br>The prologue's opening, in real time | [<img src="docs/screenshots/03-prologue-battle.png" width="420" alt="Nariko on the battlefield of the prologue">](docs/screenshots/03-prologue-battle.png)<br>Nariko in the first battle |
| [<img src="docs/screenshots/05-past-the-load.png" width="420" alt="The game running on into the prologue's chapter">](docs/screenshots/05-past-the-load.png)<br>Past the level load that used to black out | [<img src="docs/screenshots/06-chapter-select.png" width="420" alt="The menu the prologue returns to">](docs/screenshots/06-chapter-select.png)<br>The menu it returns to, CHAPTER SELECT unlocked |
| [<img src="docs/screenshots/07-fort-battle.png" width="420" alt="Chapter 1's fort battle">](docs/screenshots/07-fort-battle.png)<br>Chapter 1: the fort battle | |

<sub>Frames from the port itself running on an Apple-silicon Mac, built from
the player's own disc, at the game's 1280×720. Heavenly Sword © Sony
Interactive Entertainment, developed by Ninja Theory; shown only to document
the port.</sub>

Built on [ps3recomp](https://github.com/sp00nznet/ps3recomp) v0.20.0, with
the layout, tools, launcher and toolkit patch of the author's
[Afro Samurai port](https://github.com/erikomis/afro-samurai-recomp). See
[CREDITS.md](CREDITS.md).

> [!WARNING]
> **Early alpha, not played from start to finish.** The game runs from boot
> through the prologue and into chapter 1's fort battle on Apple silicon
> macOS; Windows and Android are experimental. The rest of the game has not been played yet. What is
> missing is in [ROADMAP.md](ROADMAP.md).

> **This repository contains no game data, no firmware, no Sony keys and
> nothing translated from them.** Everyone generates all of that locally from
> their own legitimate copy. A fan project, not affiliated with Sony
> Interactive Entertainment or Ninja Theory.

## Status

| | |
| --- | --- |
| Boot through the C runtime (six TOCs), WWS Job Manager, Havok and FMOD on the SPUs | ✅ |
| Logos, the autosave notice, the game data install to the HDD (1.6 GB) and its cache | ✅ |
| Title screen, main menu, the menu's attract video (Bink) | ✅ |
| Prologue: real-time opening cinematic, first battle, the ch0 level load, purgatory | ✅ |
| Back to the menu with CHAPTER SELECT unlocked, chapter 1 and its fort battle | ✅ in probes |
| Sound (FMOD Ex's SPU mixer), audio restarts between levels | ✅ |
| Performance | ✅ Sustained 60 in the heaviest courtyard fight at x1: 59.94 fps over 210 s, the worst frame 21.3 ms ([protocol](docs/performance.md)) |
| Mid-battle freeze | ✅ fixed on 2026-12-02: 2 in 20 fort-battle runs before, 0 in 72 after (42 with the first version, 30 with the checked one, 2026-12-03); costs about 0.45 fps ([ROADMAP](ROADMAP.md)) |
| Keyboard and mouse (a melee layout, mouse camera, remappable) | ✅ |
| Controller (DualSense, DualShock 4 and Xbox through SDL), rumble | 🧪 in the toolkit, a full pad session is still to do |
| In-game menu (F1 / Cmd+, / L3+R3): picture, audio, controls, performance HUD | 🧪 in the toolkit, not yet checked on this game |
| Internal resolution, MetalFX upscaling, FXAA / SMAA, sharpening, frame generation | 🧪 in the toolkit, not yet checked on this game |
| The app: install, rebuild, play, settings, controls, saves, debug mode | 🧪 new (2026-11-30), from the Afro Samurai launcher |
| RecompLauncher (`recomplauncher.json`, headless install and play) | 🧪 new, not listed yet |
| Whole game | ❓ chapter 1 has not been played through yet |
| Windows | 🧪 experimental: built from source ([docs/WINDOWS.md](docs/WINDOWS.md)), played from the app; the prologue battle at 1440p runs at 23–28 fps |
| Android | 🚧 in progress: a native arm64 Vulkan APK built on your Mac from your own disc ([docs/ANDROID.md](docs/ANDROID.md)), touch controls and pads; chapter 1's fight at 720p runs at 21–22 fps on a Snapdragon 8s Gen 4 tablet, the goal is a steady 30 |
| Linux | ⏳ planned |

Details and next steps in [ROADMAP.md](ROADMAP.md).

## Download and play

On every platform you need your own **Heavenly Sword disc** (the US release
`BCUS98132`), as a disc image (`.iso`) or a folder holding `PS3_GAME`.

### On macOS

You need an Apple-silicon Mac.

1. Paste this in Terminal. It installs the latest release's app in
   Applications and opens it, with no "could not verify" warning:

   ```sh
   curl -fsSL https://raw.githubusercontent.com/erikomis/heavenly-sword-recomp/main/launcher/scripts/install-mac.sh | zsh
   ```

   The app isn't notarized by Apple (that takes a paid Developer ID), so
   macOS warns about it when a browser downloaded it. The
   [script](launcher/scripts/install-mac.sh) downloads it with curl, which
   doesn't mark it that way. Before installing, it checks the release's
   SHA-256 and the app's signature. Running it again updates the app, and
   keeps your game and saves.

   Or download `heavenly-sword-recomp_0.1.4_aarch64.dmg` from the
   [v0.1.4 release](https://github.com/erikomis/heavenly-sword-recomp/releases/tag/v0.1.4)
   (the [releases page](https://github.com/erikomis/heavenly-sword-recomp/releases)
   lists any newer one) and drag the app to Applications. It is signed ad hoc
   but not notarized: the first time macOS says it "could not verify" the app
   is free of malware. Right-click > Open (or System Settings > Privacy &
   Security > Open Anyway). To build the app yourself instead:
   `tools/rebuild.sh launcher` (Node 20+ and Rust) puts it in
   `build/launcher/`.
2. **Home > Install the game**: pick your disc image or its folder. The app lists what your
   Mac still needs (Xcode Command Line Tools, a few Homebrew packages), then
   decrypts, translates and compiles the game from your disc: 30 to 60
   minutes and about 6 GB the first time. No keys ship with it: the SELF key
   is read from RPCS3's public source on your Mac, only to decrypt your disc.
3. **Play**.

### On Windows (experimental)

A native x86_64 build drawn with Vulkan (D3D12 selectable). It plays, but
big battles at 1440p run at 23–28 fps, not yet a steady 30. There is no
installer yet: it is built from source, all of it in
[docs/WINDOWS.md](docs/WINDOWS.md). In short, from an *x64 Native Tools
Command Prompt for VS 2022* with LLVM (`clang-cl`), CMake, Ninja, Python
3.10+ and the Vulkan SDK:

```powershell
.\tools\windows\setup_deps.ps1        # checks the prerequisites
python tools\windows\lift_spu.py       # the SPU code, once
.\tools\windows\build.ps1 -AllowFull  # the game
.\tools\windows\run.ps1 -Fullscreen -ResScale 2
```

The app (`launcher/`) also builds on Windows and starts the game from its
Play button; installing and recompiling from its window are macOS only for
now.

### On Android (in progress)

A native arm64 build drawn with Vulkan, tested on a Lenovo Idea Tab Pro
(Snapdragon 8s Gen 4, Adreno 825). It boots, plays the prologue and reaches
chapter 1's fight, with on-screen touch controls or a pad; that fight runs
at 21–22 fps at 720p, and the tablet runs hot. The goal is a steady 30.

The APK is made on your Mac from the game you installed there (above), so
it carries your own copy and is never published:

1. Install the game on the Mac first.
2. In the app, the **Android (experimental)** card has a button for each
   step: build the APK (it first downloads the Android toolchain, pinned
   and checked, no Homebrew, once you accept the SDK licence), install it
   on the tablet connected by USB (USB debugging on), copy your game onto
   it, and copy your saves. From a terminal: `tools/android_apk.sh build`, then `install`,
   then `push-game` (and `push-saves` to take your Mac saves along).

How it works, what was measured and what is next:
[docs/ANDROID.md](docs/ANDROID.md).

### RecompLauncher

From [RecompLauncher](https://recomplauncher.com) the same steps run without
the app's window once the game is listed there: each release carries
`heavenly-sword-recomp-<version>-macos-arm64.zip`, the app with
[`recomplauncher.json`](recomplauncher.json) at its top.

## The app

[`launcher/`](launcher/README.md) is a desktop app (Tauri) that does all of
this without a terminal: Home (your disc's own art, PLAY, quick settings,
last save, status), Graphics, Performance, Game, Controls and Advanced. It is
the Afro Samurai port's launcher adapted to this game.

- **Install / rebuild** with a progress bar: checks and installs the tools,
  mounts your disc image read-only, decrypts, lifts and compiles; continues
  where it stopped after a quit or a failure.
- **Graphics:** windowed, fullscreen or borderless, screen, vsync, internal
  resolution (720p to 4K), **MetalFX** upscaling, **FXAA or SMAA**,
  anisotropic filtering, sharpening, gamma, vibrance, contrast, vignette,
  grain and colour presets, an fps counter, frame generation, and
  ready-made profiles (Performance / Balanced / Quality).
- **Controls:** remap keyboard, mouse and controller, mouse camera, rumble,
  the DualSense's adaptive triggers, light bar and gyro; **audio** volume,
  mute and output device; the game's language.
- **Saves:** list, back up, restore, import/export with RPCS3, `.zip`.
- **Debug mode** (Advanced > Debug mode): play normally while the game logs
  what goes wrong, capture a frame when something looks wrong, then pack the
  session into a `.zip` for an issue. Plus a **game log viewer** that follows
  the log live.
- **Your disc's icon** in the Dock for the app and the game (read from your
  disc, never shipped).
- **Play shortcut** (Home > Status): a "Play Heavenly Sword" icon on the
  Desktop that opens the app and starts the game at once with your settings.
- **Add to Steam** (Home > Status, optional): Heavenly Sword as a non-Steam
  game with cover art made from your disc, to start from Big Picture with
  the controller.

The settings the game does not read in a given build are labelled or hidden:
the app looks for each feature's switch in the game's executable before it
offers it.

**In the game,** F1 (fn+F1), Insert or Cmd+, (L3+R3 on a controller) opens
the **in-game menu**: picture (gamma, sharpening, FXAA/SMAA, vibrance,
contrast, MetalFX, vsync, display mode, internal resolution), audio volume,
controls (live remapping), a performance HUD (fps, frame time, CPU/GPU) and
**Quit game**.

## Known problems

- **Brief hitches** reported in manual fort combat, not yet isolated from
  the automated probe that ran at the same time.
- The first time the game shows a new effect its shaders are translated,
  which stalls a frame; the shader cache makes each one a one-time cost.
- Windows is experimental (built from source, below 30 fps in big battles at 1440p); Linux is not supported yet.
- Android is in progress: 21–22 fps in chapter 1's fight at 720p on the
  test tablet, whose CPU reaches about 102 °C; a rare freeze in the cloth
  solver job is still open.

## Work in progress

What is being worked on now (details in [ROADMAP.md](ROADMAP.md)):

- **Chapter 1 through, then the rest of the story:** checkpoints,
  transitions, audio restarts; new SPU modules lifted as they appear.
- **Faster at x3 and x4:** they are held by the game's main thread and its
  wait on the SPU jobs, not the GPU.
- **The app:** the RecompLauncher listing and a windowed pass over every
  page on this game. From v0.1.1 it updates itself (Updates > Download and
  install).
- **Windows:** a steady 30 fps in big battles at 1440p, then installing from the app. **Linux:** planned.
- **Android:** a steady 30 fps at 720p in chapter 1's fight, and less heat:
  the SPU job modules' speed (the frame waits on them), the GPU clock left
  to the governor, the freeze in the cloth solver job.

## Building from source

The app does all of this for you on macOS; by hand, from a terminal, below.
Windows builds from source as [above](#on-windows-experimental), and the
Android APK starts from this macOS build ([above](#on-android-in-progress)).

### What you need

- An Apple-silicon Mac (tested on an M4 Pro, macOS 27).
- Your own Heavenly Sword disc image (`BCUS98132`).
- Xcode Command Line Tools and Homebrew:

```sh
brew install cmake ninja sdl2 glslang spirv-cross spirv-tools ffmpeg python@3.12
```

### Building

```sh
git clone https://github.com/erikomis/heavenly-sword-recomp.git
cd heavenly-sword-recomp
ln -s "/path/to/folder/with/the/iso" game_iso
tools/install.sh               # setup + stage, decrypt, analyse, lift, spu, build
```

`tools/install.sh` runs `tools/setup.sh` (the toolkit checkout at
`../ps3recomp-hs` with this repository's patch, the Python venv, the SELF
key) and then `tools/rebuild.sh`'s steps; run it again after a failure and it
continues where it stopped. `tools/rebuild.sh [step ...]` runs single steps
(`stage decrypt analyse lift spu build`, and `launcher` for the app).

The lift is about 32 chunks of ~20 MB of C++; `tools/build.sh` compiles them
two or three at a time and stops if memory or disk runs low (uncontrolled
parallel builds of these chunks have brought the machine down).

## Playing from the terminal

```sh
tools/run.sh                   # play
tools/probe.sh <label> <secs>  # a headless test run (see AGENTS.md)
```

`tools/run.sh` mounts the disc image read-only, assembles the game's file
tree and holds a lock so a second game or probe cannot start beside it.

A controller works out of the box: its buttons map by position. The keyboard
and mouse layout is made for a melee game:

| Key | PS3 |
| --- | --- |
| W A S D | left stick (move, menus) |
| Arrow keys or mouse | right stick (camera) |
| J / I / K / L | □ / △ / ✕ / ○ (the pad's own diamond) |
| Space | ✕ |
| Q / E | L1 / R1 (range and power stances) |
| Z / C | L2 / R2 |
| F / R | L3 / R3 |
| 1 2 3 4 | D-pad up, down, left, right |
| Return / Tab | START / SELECT |
| Left / right mouse button | □ / △ |

A click in the game captures the mouse; Esc releases it. Every binding can
be changed in the app's **Controls** page, in the in-game menu, or by hand in
[`port/input.toml`](port/input.toml) (the format is the toolkit's: keyboard,
mouse buttons, mouse and controller sections).

| Shortcut | What it does |
| --- | --- |
| Cmd+F or Option+Return | fullscreen on/off |
| Esc / Cmd | release the mouse |
| F1 (fn+F1), Insert or Cmd+, ; L3+R3 on a controller | the in-game menu |
| Cmd+Q | quit the game |

Environment switches this title wants on are set by default in
`port/main.cpp` (`hs_defaults()`: the console's real user-memory size, the
PPU running one frame ahead, English unless `PS3_LANG` says otherwise...).
`PS3_ASPECT=21:9|32:9` renders a wider picture: the cameras see more to the
sides at the same height and the HUD stays 16:9 in the middle. At 21:9 it
cost no measurable fps in the fort battle (still being checked in a window
and at 32:9, see the [ROADMAP](ROADMAP.md)). Narrower shapes (16:10, 4:3, a
MacBook's 3024:1964) are vert+: the picture fills the height and the cameras
see more above and below. Fullscreen takes the screen's shape by default
(`PS3_ASPECT=auto`); a window stays 16:9.
`PS3_RES_SCALE` (x1 to x4) keeps the game's small reduction targets and its
2560x1440 scene at sizes that hold the picture and the speed
(`PS3_RES_SCALE_SMALL=native` and `PS3_RES_SCALE_BIG=fit`, both default):
fullscreen with SMAA, x1, x2 and the automatic scale hold 60 fps on this
Mac; x3 runs at about 51, held by the game's own main thread.
The picture and input switches (`PS3_RES_SCALE`, `PS3_UPSCALE=metalfx`,
`PS3_AA=fxaa|smaa`, `PS3_SHARPEN`, `PS3_ANISO`, `PS3_WINDOW_MODE`,
`PS3_VSYNC`, `PS3_FRAMEGEN`, `PS3RECOMP_METAL_FPS`...) are the ones the app
sets.

## Fixes made here

Things this title needed that no earlier port did:

- **Six TOCs.** The EBOOT is linked with six TOC areas and 4,888 linker stubs
  that switch between them. One stub, outside every function descriptor,
  carries the call from `.init` into the static constructors; lifted without
  it, `r2` came back as another module's TOC and the C runtime read its
  globals from the null page. `tools/augment_functions.py` makes every
  TOC-switch stub a function before lifting.
- **The WWS Job Manager.** Its SPURS policy module is raw SPU bytes in the
  EBOOT, not an ELF. `tools/lift_pm.py` cuts it out, checks its fingerprint
  and lifts it (from the Resistance 3 port); the twelve job modules it
  streams in and Havok's virtual-method entries are lifted too, so nothing
  in chapter 1 runs in the SPU interpreter.
- **The time base read through `mfspr`.** The 2007 compiler reads the time
  base as `mfspr rX, 268` rather than `mftb`; the lifter dropped it, the
  game's clock never advanced, and the first logo's fade stayed at 0 for
  ever. Fixed in the toolkit's lifter.
- **`sys_spu_thread_receive_event`.** FMOD Ex runs its mixer on a raw SPU
  thread that waits for work with `stop 0x110`; the toolkit did not serve it
  for lifted threads, and the title screen hung behind FMOD's mutex.
- **The console's user-memory size.** `sys_memory_get_user_memory_size`
  answered fixed 256/192 MB constants, so the title sized its heap at
  137 MB instead of 180 MB; the ch0 load ran out of it and the screen went
  black after the prologue's battle. `PS3_MEM_TRUTH` reports the real
  numbers.
- **FMOD's audio restart.** Group terminate left the lifted mixer blocked in
  its receive, the group then refused to destroy, and FMOD rebuilt over a
  half torn-down mixer. `sys_spu_thread_group_terminate` now stops the
  lifted threads.
- **Chapter 1 at 60.** The PPU runs a frame ahead, the present has its own
  thread, the SPUs run in their native float mode, and the SPURS ready count
  and the FIFO poll no longer take the hot locks: chapter 1 went from 5 fps
  to 59.7–59.8 in clean probes.

The toolkit changes are carried as one patch,
[`patches/ps3recomp-d81c393e-hs.patch`](patches/), applied on top of
ps3recomp v0.20.0 by `tools/setup_toolkit.sh`.

## Layout

| Folder | What it is |
| ------ | ---------- |
| `port/` | The port: `main.cpp` (this title's defaults), `stubs.cpp`, `CMakeLists.txt`, the default `input.toml`. |
| [`launcher/`](launcher/README.md) | The desktop app (Tauri): install, rebuild, play, settings, saves. |
| `tools/` | Setup, install, rebuild, run, probe and the measurement scripts. |
| `patches/` | The toolkit patch (ps3recomp v0.20.0 + this port's changes). |
| `docs/` | [The performance protocol](docs/performance.md), the disc manifest, the screenshots above. |
| `recomplauncher.json` | The game's entry for [RecompLauncher](https://recomplauncher.com). |
| [`AGENTS.md`](AGENTS.md) | How to build, probe and debug here without breaking what works. |

`analysis/`, `recompiled/`, `port/spu/`, `game/` and `cache/` are generated
from your disc and never committed.

## License

Code in this repository: MIT ([LICENSE](LICENSE)). The toolkit is MIT by its
authors. Heavenly Sword © Sony Interactive Entertainment, developed by Ninja
Theory; this project is not affiliated with Sony or Ninja Theory.
