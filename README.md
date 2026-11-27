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
| [<img src="docs/screenshots/01-main-menu.png" width="420" alt="Main menu: Start New Game, Subtitles">](docs/screenshots/01-main-menu.png)<br>The main menu | [<img src="docs/screenshots/02-attract-video.png" width="420" alt="The menu's attract video">](docs/screenshots/02-attract-video.png)<br>The menu's attract video (Bink) |
| [<img src="docs/screenshots/04-prologue-army.png" width="420" alt="Bohan's army charging in the prologue cinematic">](docs/screenshots/04-prologue-army.png)<br>The prologue's opening, in real time | [<img src="docs/screenshots/03-prologue-battle.png" width="420" alt="Nariko on the battlefield of the prologue">](docs/screenshots/03-prologue-battle.png)<br>Nariko in the first battle |
| [<img src="docs/screenshots/05-past-the-load.png" width="420" alt="The game running on into the prologue's chapter">](docs/screenshots/05-past-the-load.png)<br>Past the level load that used to black out | [<img src="docs/screenshots/06-chapter-select.png" width="420" alt="The menu the prologue returns to">](docs/screenshots/06-chapter-select.png)<br>The menu it returns to, CHAPTER SELECT unlocked |
| [<img src="docs/screenshots/07-fort-battle.png" width="420" alt="Chapter 1's fort battle">](docs/screenshots/07-fort-battle.png)<br>Chapter 1: the fort battle | |

> [!WARNING]
> **Early work in progress.** The game boots to its main menu, installs its
> data, and plays the prologue through — its opening cinematic, the first
> battle, the level load behind it and purgatory, with sound — then returns
> to the menu with CHAPTER SELECT unlocked, and chapter 1's fort battle runs
> in probes at 29-45 fps. The full chapter, and the rest of the game, have
> not been played through yet (see the roadmap). There are no releases: you
> build it yourself from your own disc.
> Apple-silicon macOS only. What is missing is in [ROADMAP.md](ROADMAP.md).

> **This repository contains no game data, no firmware, no Sony keys and
> nothing translated from them.** Everyone generates all of that locally from
> their own legitimate copy. A fan project, not affiliated with Sony
> Interactive Entertainment or Ninja Theory.

## Status

As of 2026-11-25: boot → logos → the autosave notice → the game data
install to the HDD (1.6 GB) and its cache → the title screen → **the main
menu** → Start New Game → the prologue: its real-time opening cinematic and
Nariko's first battle render, FMOD's SPU mixer plays sound → **the ch0 level
load and its battle, then purgatory and the menu with CHAPTER SELECT
unlocked → chapter 1 and its fort battle** (logos at 60, menus and FMV
at 30). Playing the chapter through, and the rest of the game, is the
frontier (see the roadmap).

Clean courtyard probes reached **59.73–59.78 mean rendered FPS** over
210 seconds, with no interval over 33 ms. Sustained 60 FPS remains unverified,
and a mid-battle freeze can still invalidate a run. See
[the measurement protocol and limitations](docs/performance.md).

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
- **The console's user-memory size.** `sys_memory_get_user_memory_size`
  answered fixed 256/192 MB constants, so the title read a 64 MB "ELF
  usage" out of the total-avail gap and sized its heap at 137 MB; the
  console's numbers give 20.7 MB and a 180 MB heap. The ch0 load exhausted
  the heap it was short, a 40 KB allocation returned NULL and the screen
  went black after the prologue's battle. `PS3_MEM_TRUTH` reports the real
  numbers — total less containers, available less the ELF's PT_LOAD
  footprint — and the game takes its full heap.
- **FMOD's audio restart.** The second FMOD restart deadlocked: group
  terminate left the lifted mixer blocked in its `stop 0x110` receive, the
  group then refused to destroy, and FMOD rebuilt over a half torn-down
  mixer and walked a DSP connection with a NULL input. `sys_spu_thread_group_terminate`
  now stops the lifted threads.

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
