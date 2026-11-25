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
- [x] The console's user-memory size. `sys_memory_get_user_memory_size`
      answered fixed 256/192 MB constants, the title read a 64 MB "ELF
      usage" out of the total-avail gap and sized its heap at 137 MB instead
      of the console's 180 MB; the ch0 load exhausted it and the screen
      went black. `PS3_MEM_TRUTH` reports the real numbers and the game
      takes its full heap.
- [x] FMOD's audio restart. `sys_spu_thread_group_terminate` left the
      lifted mixer blocked in its `stop 0x110` receive; the group then
      refused to destroy and FMOD rebuilt over a half torn-down mixer,
      walking a DSP connection with a NULL input. Terminate now stops the
      threads, and the groups terminate and destroy cleanly — and the
      mixer's exit no longer trips the lifted-call depth guard.
- [x] The prologue plays through: the ch0 level load, its battle, then
      purgatory and the menu with CHAPTER SELECT unlocked. A keyboard and
      mouse layout for a melee game.

## Now

- [ ] Into chapter 1: pick it on the chapter-select menu the prologue
      returns to, and play it.
- [ ] WWS job modules (`*_spu_ps3.mod`): jobs queue and run today through
      the interpreter; lift the modules a chapter queues.
- [ ] A pad session: the keyboard layout is in; play a chapter with a
      controller.
- [ ] FMOD's mixer exit at an audio restart trips the lifted-call depth
      guard (`0x1C5A8`); harmless so far, but noisy.

## Later

- [ ] The launcher (from the Afro Samurai port).
- [ ] What the toolkit patch already carries: in-game menu and HUD,
      DualSense, frame generation, supersampling, picture filters.
