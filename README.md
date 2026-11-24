# Heavenly Sword — static recompilation for PC (macOS)

🌐 **English** · [Português (BR)](README.pt-BR.md)

A native port of **Heavenly Sword** (PS3, disc `BCUS98132`, v01.00) to
**macOS/arm64**, built with static recompilation: the game's PowerPC and SPU
code is translated to C/C++ and compiled into a native executable, with
graphics on Metal. It is not an emulator.

Built on [ps3recomp](https://github.com/sp00nznet/ps3recomp) v0.20.0, with
the layout, tools and toolkit patch of the author's
[Afro Samurai port](https://github.com/erikomis/afro-samurai-recomp).

> [!WARNING]
> **Very early work in progress. The game does not reach a menu yet.** It
> boots, runs its frame loop and starts loading, then stays on a black
> screen. There are no releases: you build it yourself from your own disc.
> Apple-silicon macOS only. What is missing is in [ROADMAP.md](ROADMAP.md).

> **This repository contains no game data, no firmware, no Sony keys and
> nothing translated from them.** Everyone generates all of that locally from
> their own legitimate copy. A fan project, not affiliated with Sony
> Interactive Entertainment or Ninja Theory.

## Status

As of 2026-11-24: boot → CRT and static constructors → FIOS (Sony's file
I/O) → SPURS on five SPUs with the WWS Job Manager's policy module running →
GCM at 1280×720 → the game's threads → `game.config`, `territory.config` and
the first 18 entries of `global.wad` → the main loop presents frames, black.

Two things this title needed that no earlier port did:

- **Six TOCs.** The EBOOT is linked with six TOC areas and 4,888 linker stubs
  that switch between them. One stub, outside every function descriptor,
  carries the call from `.init` into the static constructors; lifted without
  it, `r2` came back as another module's TOC and the C runtime read its
  globals from the null page. `tools/augment_functions.py` now makes every
  TOC-switch stub a function before lifting.
- **The WWS Job Manager.** Its SPURS policy module is raw SPU bytes in the
  EBOOT, not an ELF. `tools/lift_pm.py` cuts it out, checks its fingerprint
  and lifts it (from the Resistance 3 port).

What is known about the stall is in [ROADMAP.md](ROADMAP.md).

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
