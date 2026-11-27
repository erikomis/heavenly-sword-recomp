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
- [x] Enter chapter 1 and run its fort battle in probes.
- [x] Lift the twelve WWS job modules embedded in the EBOOT and Havok's
      indirect virtual-method entries, removing the interpreter bottleneck
      observed in the chapter 1 probes.
- [x] Let the PPU run one frame ahead (`GCM_WAITFLIP_PPU=2`) and cache each
      SPU thread's MFC engine (`SPU_MFC_LOOKUP_CACHE=1`). Commit `cc79708`
      reports 38–45 fps at the start of the chapter 1 fight and 29–35 in
      its heaviest stretch; those figures still need a fresh captured trace.

## Now

- [ ] Investigate brief hitches reported during manual fort combat. Run the
      same scene alone, without frame dumps, and inspect the worst present
      intervals with `tools/frametimes.py --worst 10 --stall-ms 50`. The
      original manual run overlapped an automated probe and used GPU readback;
      it cannot isolate the cause. The launcher now excludes simultaneous
      sessions, and quiet mode suppresses the frequent SPU task messages.
- [ ] Correct the automated chapter-navigation script and visually confirm
      gameplay before measuring it. In the local `ch1fps` probe, the 300 s
      and final frame dumps show the CHAPTER SELECT menu; its 59.28 guest
      flip requests/s over 300–1500 s do not validate chapter 1 combat.
- [ ] Play chapter 1 through and validate its checkpoints, transitions and
      audio restarts beyond the fort battle probes.
- [ ] Capture a repeatable chapter 1 performance baseline with the current
      defaults: record the build, input script and scene, then compare frame
      times with `tools/frametimes.py`, including p95/p99.
- [ ] Check later chapters for new SPU modules or indirect entries that
      fall back to the interpreter, and lift them as observed.
- [ ] A pad session: the keyboard layout is in; play a chapter with a
      controller.

- [ ] Diagnose the mid-battle freeze that invalidates chapter 1 runs. Three
      probes on three different binaries froze with the same signature: the
      WWS job module `spu_0000` spinning on an all-zero queue line
      (`ea=0x1BC02F80`, `0x1038ED80`), the SPURS policy module halted by its
      repeat watchdog, presents stopped — whatever PPU thread feeds the job
      system stopped first. It predates the QoS, FIFO-poll and stage-reuse
      changes (roughly three probes in fifteen), and it is the disturbance
      that disqualified the A1/B1 controls. See
      [the freeze table](docs/performance.md).
- [ ] Verify sustained 60 rendered FPS in the heavy courtyard; the clean
      paired runs reached 59.73–59.78 mean FPS with four to five intervals
      >=25 ms and none >=33 ms over 210 s. Measure native byte permutation
      with the [same-save protocol](docs/performance.md).

## Later

- [ ] The launcher (from the Afro Samurai port).
- [ ] What the toolkit patch already carries: in-game menu and HUD,
      DualSense, frame generation, supersampling, picture filters.
