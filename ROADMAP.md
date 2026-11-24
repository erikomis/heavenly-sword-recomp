# Roadmap

🌐 **English** · [Português (BR)](ROADMAP.pt-BR.md)

## Now: the boot stalls on a black screen

After the first 18 entries of `global.wad` the game asks FIOS for nothing
more and keeps presenting black frames. The main loop (`func_004F0AD4`)
calls a state's per-frame update (`func_00776080`) every frame; some state
does not advance. Not yet called at that point: `cellAudioInit`,
`cellSysCacheMount`, `cellGameDataCheckCreate2`, the save.

Ruled out, each with a run:

- [x] A lost `sys_cond` wake-up (`PS3_COND_SPURIOUS_MS`, now also off
      Windows: no change).
- [x] A screen waiting for a button (START and CROSS scripted: no change).
- [x] SPU jobs it waits for: the PPU never registers a job list with the
      WWS Job Manager (its control block at `0x10327A00` is written only at
      init).
- [x] The RSX: fences (`SET_REFERENCE`) advance every frame.

Next:

- [ ] Find the condition the stalled state polls (what it reads each frame,
      and who should have written it).
- [ ] WWS job modules (`*_spu_ps3.mod` in `global.wad`): dump and lift them
      with the toolkit's `lift_jobmods.py` once the game queues jobs.
- [ ] Audio (FMOD Ex on SPU, as in Afro Samurai; ATRAC3 through `cellAtrac`).
- [ ] Bink movies.

## Later

- [ ] The launcher (from the Afro Samurai port).
- [ ] What the toolkit patch already carries: in-game menu and HUD,
      DualSense, frame generation, supersampling, picture filters.
