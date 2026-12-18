# Credits

🌐 **English** · [Português (BR)](CREDITS.pt-BR.md)

This port only exists because of the work below. Thank you all.

## Toolkit

- **[ps3recomp](https://github.com/sp00nznet/ps3recomp)** — Ned Heller
  ([@sp00nznet](https://github.com/sp00nznet)) and
  [contributors](https://github.com/sp00nznet/ps3recomp/blob/master/CONTRIBUTORS.md).
  The runtime, the HLE libraries, the PPU and SPU lifters, the Metal backend
  and the project template this port's `main.cpp`, `stubs.cpp` and
  `CMakeLists.txt` start from. MIT. Built on v0.20.0 (`d81c393e`); this
  port's changes are in [`patches/`](patches/).

## Other ports of the author

- [Afro Samurai](https://github.com/erikomis/afro-samurai-recomp) — this
  repository's layout and tools, the runner, and its toolkit patch, carried
  onto v0.20.0 here: the SPURS JOBLIST command, FMOD Ex's SPU mixer lifted
  with return entries, the in-game menu and HUD, DualSense, frame
  generation, supersampling and the picture filters.
- [inFAMOUS 2](https://github.com/erikomis/infamous2-recomp),
  [Resistance: Fall of Man](https://github.com/erikomis/resistance-recomp),
  [Resistance 2](https://github.com/erikomis/resistance2-recomp),
  Deadpool and PES 2013 — the code those ports brought to the toolkit, and
  `tools/build.sh` with its memory and disk guards.

## Tools

- [RPCS3](https://github.com/RPCS3/rpcs3) — the visual reference, and the
  SELF keys: `tools/fetch_keys.py` reads them from its public
  `key_vault.cpp` at a pinned commit, only to decrypt your own disc; no key
  is stored in this repository.
- [sp00nznet/twistedmetal](https://github.com/sp00nznet/twistedmetal) —
  `tools/decrypt_self.py` (MIT), the base of this port's decryptor.
- [timboat/demons-souls-recomp](https://github.com/timboat/demons-souls-recomp) —
  `tools/lift_opt.py` (MIT), the post-lift passes the Android build compiles
  the PPU code through.
- [Dear ImGui](https://github.com/ocornut/imgui) — Omar Cornut and
  contributors, MIT (the in-game menu, part of the toolkit patch).
- [PS3 Developer Wiki](https://www.psdevwiki.com/ps3/) — the SELF, GCM and
  SPURS documentation.
- [SDL2](https://www.libsdl.org/), [glslang](https://github.com/KhronosGroup/glslang),
  [SPIRV-Cross](https://github.com/KhronosGroup/SPIRV-Cross),
  [Capstone](https://www.capstone-engine.org/),
  [pycryptodome](https://www.pycryptodome.org/), CMake, Ninja.

## Game

Heavenly Sword © Sony Interactive Entertainment, developed by Ninja Theory
and published in 2007 by Sony Computer Entertainment. This fan project is
not affiliated with or endorsed by Sony Interactive Entertainment or Ninja
Theory, and contains no game or firmware data. To use it you need your own
copy of the game.
