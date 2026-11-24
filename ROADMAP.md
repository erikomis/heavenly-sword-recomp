# Roadmap

🌐 **English** · [Português (BR)](ROADMAP.pt-BR.md)

## Done

- [x] Boot through the CRT (six TOCs: every TOC-switch stub is a function).
- [x] The WWS Job Manager's policy module lifted and running.
- [x] The time base read through `mfspr` (logos, every timed transition).
- [x] FMOD Ex's SPU mixer: lifted plainly, `receive_event` served; sound.
- [x] Game data install to the HDD and the system cache.
- [x] Title screen, **main menu**, the menu's attract video, the prologue's
      opening cinematic and first battle.

## Now

- [ ] Black screen after the prologue's first battle: a Bink video and the
      next level load (null-page writes in `func_00A2003C` during the load of
      `levels/ch0`).
- [ ] FMOD's mixer exit at an audio restart trips the lifted-call depth guard
      (`0x1C5A8`); harmless so far, but noisy.
- [ ] WWS job modules (`*_spu_ps3.mod`): lift them when the game queues jobs.
- [ ] Controls: the keyboard layout for a melee game, and a pad session.

## Later

- [ ] The launcher (from the Afro Samurai port).
- [ ] What the toolkit patch already carries: in-game menu and HUD,
      DualSense, frame generation, supersampling, picture filters.
