# Heavenly Sword — static recompilation for PC (macOS)

🌐 **English** · [Português (BR)](README.pt-BR.md)

A native port of **Heavenly Sword** (PS3, disc `BCUS98132`, v01.00) to
**macOS/arm64**, built with static recompilation: the game's PowerPC and SPU
code is translated to C/C++ and compiled into a native executable, with
graphics on Metal. It is not an emulator.

Built on [ps3recomp](https://github.com/sp00nznet/ps3recomp) v0.20.0, with
the layout, tools and toolkit patch of the author's
[Afro Samurai port](https://github.com/erikomis/afro-samurai-recomp).

| | |
| --- | --- |
| [<img src="docs/screenshots/01-main-menu.png" width="420" alt="Main menu: Start New Game, Subtitles">](docs/screenshots/01-main-menu.png)<br>The main menu | [<img src="docs/screenshots/04-prologue-army.png" width="420" alt="Bohan's army charging in the prologue cinematic">](docs/screenshots/04-prologue-army.png)<br>The prologue's opening, in real time |
| [<img src="docs/screenshots/03-prologue-battle.png" width="420" alt="Nariko on the battlefield of the prologue">](docs/screenshots/03-prologue-battle.png)<br>Nariko in the first battle | [<img src="docs/screenshots/02-attract-video.png" width="420" alt="The menu's attract video">](docs/screenshots/02-attract-video.png)<br>The menu's attract video (Bink) |

> [!WARNING]
> **Early work in progress.** The game boots to its main menu, installs its
> data, and starts the prologue with sound; the first battle renders. It has
> not been played through yet, and the screen goes black after the prologue's
> first battle (see the roadmap). There are no releases: you build it yourself from your own disc.
> Apple-silicon macOS only. What is missing is in [ROADMAP.md](ROADMAP.md).

> **This repository contains no game data, no firmware, no Sony keys and
> nothing translated from them.** Everyone generates all of that locally from
> their own legitimate copy. A fan project, not affiliated with Sony
> Interactive Entertainment or Ninja Theory.

## Status

As of 2026-11-24: boot → logos → the autosave notice → the game data
install to the HDD (1.6 GB) and its cache → the title screen → **the main
menu** → Start New Game → the prologue: its real-time opening cinematic and
Nariko's first battle render, FMOD's SPU mixer plays sound. After that the
screen goes black (a video and a level load still to fix).

Things this title needed that no earlier port did:

- **Six TOCs.** The EBOOT is linked with six TOC areas and 4,888 linker stubs
  that switch between them. One stub, outside every function descriptor,
  carries the call from `.init` into the static constructors; lifted without
  it, `r2` came back as another module's TOC and the C runtime read its
  globals from the null page. `tools/augment_functions.py` now makes every
  TOC-switch stub a function before lifting.
- **The WWS Job Manager.** Its SPURS policy module is raw SPU bytes in the
  EBOOT, not an ELF. `tools/lift_pm.py` cuts it out, checks its fingerprint
  and lifts it (from the Resistance 3 port).

- **The time base read through `mfspr`.** The 2007 compiler reads the time
  base as `mfspr rX, 268` rather than `mftb`; the lifter dropped it as an
  unsupported SPR, the game's clock never advanced, and the first logo's fade
  stayed at 0 for ever. Fixed in the toolkit's lifter.
- **`sys_spu_thread_receive_event`.** FMOD Ex runs its mixer on a raw SPU
  thread that waits for work with `stop 0x110`; the toolkit did not serve it
  for lifted threads, and the title screen hung behind FMOD's mutex.

## Building

You need your own Heavenly Sword disc image (BCUS98132) and an Apple-silicon
Mac with Xcode's command line tools, CMake, Ninja and Python 3.12.

```sh
tools/setup.sh                 # toolkit checkout, Python venv, SELF keys
ln -s "/path/to/folder/with/the/iso" game_iso
tools/rebuild.sh               # stage, decrypt, analyse, lift, spu, build
tools/run.sh                   # play (or tools/probe.sh <label> <secs> headless)
```

The lift is 32 chunks of about 20 MB of C++; `tools/build.sh` compiles them
two or three at a time and stops if memory runs low.

## Credits

See [CREDITS.md](CREDITS.md).
