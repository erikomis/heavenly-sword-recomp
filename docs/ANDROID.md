# Android port: plan and state

Experimental. A native arm64 build of the same lift as the Mac port, drawn
with Vulkan. The APK is built on the player's Mac from their own disc; it
carries no game data and is never published.

## Why and what counts as done

- Playable on an Android tablet: the first one is a Lenovo Idea Tab Pro
  (TB390FU, Snapdragon 8s Gen 4, Adreno 825, 12 GB, Android 16).
- **At least 30 fps, steady**, in chapter 1's fight. A frame over 40 ms is a
  hitch, not "near 30".
- Native all the way: the lifted PPU/SPU code compiled for arm64, the
  toolkit's Vulkan renderer, no emulator layer, no translation layer.
- Other players build their own APK with a button in the Mac launcher.

## Where it comes from

Three ps3recomp ports already run on the same tablet. This port follows
their structure:

- **PES 2013** (`pes13-recomp`, toolkit base e85647a, two commits past ours):
  the Android toolkit work (CMake branch, ELF fiber switch, bionic fixes,
  SPIRV-Tools legalization that keeps Adreno's compiler from crashing),
  `android/`, `package_apk.sh` (no Gradle), `push_data.sh` + `tar_stream.py`.
- **Resistance 1** (`resistance-recomp`, launcher 0.5.0): the launcher's
  Android card and `tools/android_apk.sh` (SDK, NDK, JDK, SDL2, glslang and
  FFmpeg downloaded with pinned SHA-256s, no Homebrew).
- **Resistance 2** (`resistance-recomp-2`): ADPF, Adreno clock hold,
  `clock_nanosleep` frame clock, the copy_rect Y fix (87fc6cc).

Their measured state, December 2026: PES near 30 with spikes; Resistance 1 and
2 at 10-28 fps in heavy scenes. The limits they found: one fence wait per
frame, shaders compiled on the device mid-game, Adreno GMEM workarounds that
cost RSX-thread time, SPU work on the CPU. None of them reached a steady 30
in heavy play.

## The draw engine is not shared

HS's `rsx_draw_engine.h` backend table differs from every other port's (R2:
327 changed lines, PES: 144). The Vulkan backend has to implement HS's
operations; the other ports' backends are mined for fixes, not copied.
The backend in use is the Resistance port's (the most worked-on on Adreno),
with the eight operations of its table that HS's engine has no slot for
taken out. It already has the rectangle clears. Operations HS uses with
Metal that it still lacks (2026-12-17), all optional (the engine falls
back): `texture_create_3d`/`texture_upload_3d` (a volume becomes its first
slice), `depth_as_color`, `depth_snapshot_into`, `set_hud`, and
`vbuf_create`/`draw_vbuf`/`vbuf_release` in HS's form (R1's take no
indices). The frame-generation hooks are not needed.

## Performance plan, in order, each measured on the tablet before and after

From the ports above and from other Android recomps (research 2026-12-17):

1. **Frames in flight.** The CPU records frame N+1 while the GPU draws N; it
   waits only when the guest reads GPU results (labels written on the CPU,
   occlusion reports resolved when read, readback only on a real read).
   Xenia (3 in flight, resources retired by submission), Plume/Unleashed (2),
   RPCS3 (heap snapshots per frame). Expected: frame time = max(CPU, GPU)
   instead of the sum.
2. **Shaders compiled on the Mac.** Record each RSX program (ucode + state)
   in Mac runs, translate to SPIR-V on the Mac while the APK is built, ship
   the cache; glslang on the device only for misses, which are logged for
   the next build (XenosRecomp, RPCS3's raw shader cache).
3. **Pipeline prewarm** at boot on all cores, in-game compiles on one or two;
   a VkPipelineCache checked against the driver's UUID (RE4Wii-Android,
   MarathonRecomp-Android).
4. **Tiler-friendly passes**: a clear before the first draw becomes
   LOAD_OP_CLEAR, discards become DONT_CARE, barriers from the layouts
   instead of ALL_COMMANDS (Marathon: GPU time -10 to -15%).
5. **Present**: direct present, swapchain pre-rotation, a 30 fps frame-rate
   vote for even pacing.
6. **Compiler flags** for the lifted code: `-fno-stack-protector`,
   `-fomit-frame-pointer`, `-fno-semantic-interposition`, the device's CPU
   (the player builds for their own device).
7. **Threads**: one ADPF session for the PPU main, RSX and present threads
   (R2 measured core pinning as worse: 8.5 vs 12.5 fps); spin-waits replaced
   by sleeping waits; per-call-site wait accounting to see what the main
   thread waits on.
8. **PGO** (`tools/android/pgo.sh generate`, play through the fight with the
   instrumented APK, `pgo.sh pull`, `pgo.sh use`): +20% on the fight. The
   profile is made from a run of the owner's own game and stays in
   `cache/pgo`, like every other generated file.
9. **SPU registers in host registers** (done for the job modules, see State).
   Next: the same for FMOD's mixer (13% of all CPU, on the slow cores) once
   its output can be compared, and the policy module.

## State

- 2026-12-17: toolkit builds for Android (CMake branch, ELF fiber, bionic
  affinity, cellPad's menu flag off the Mac); `android/`, `port/hs_android.cpp`,
  `tools/android/{build,package_apk,push_data,device}.sh`.
- 2026-12-17: ADPF session (19 threads join through host_worker_qos.h),
  Adreno turbo, 1 us timer slack; FFmpeg in the APK for the PAMF movies.
  The launcher has an Android (experimental) card (`tools/android_apk.sh`).
- 2026-12-17: **boots on the tablet** (TB390FU, Adreno 825, Vulkan 1.3):
  swapchain 3504x2190 mailbox, the present thread on, and the autosave
  notice drawn correctly at about 60 presents a second. PSS 420 MB,
  graphics 127 MB.
- 2026-12-17: the game-data install check passes (cellGame free space,
  ff2c929): logos 60, intro Bink 30, prologue cutscenes 30, the prologue
  load about 7, **the chapter 1 fight about 11-12 fps** (pace log, 430-550 s
  of a New Game through `tools/ch1_pad_script.py`). PSS 930 MB.
  A 20 s simpleperf of the fight:
  - main PPU thread about 76% busy, a third of it spinning on SPU job
    completion (func_00CAE0E8/13C: the minimum of six u16 counters against
    a target); a quarter of it on the two 2.0 GHz cores, 5% on the X4;
  - the 5 SPURS job threads 30-46% each: physics solver jobs
    (jobmod_56273c8e9287 alone 7.7% of all samples);
  - FMOD's lifted SPU mixer three quarters of a core;
  - the RSX FIFO thread about half a core, mostly on the X4;
  - the global SPU lock-line mutex (trylock, its CAS, clock_gettime) about
    6% of all CPU; dynamic TLS (tlsdesc_resolver_dynamic) 2.8% of the main
    thread, because libmain.so is dlopen'd.
- A draw read past the end of a vertex-cache entry (non-indexed, more
  source references than stored vertices): harmless on macOS, a crash on
  Android where Scudo has guard pages. Now dropped and logged.
- 2026-12-18, the chapter 1 fight, 430-500 s, flips per second:

  | build | fps |
  |---|---|
  | -O3, no thread placement (ch1g) | 12.5 |
  | -O3, thread placement (ch1h) | 12.0 |
  | PGO (`tools/android/pgo.sh`), placement (ch1l) | 14.8 |
  | PGO, the X4 for the main thread alone (ch1k) | 15.1 |

  PGO is worth about a fifth. Thread placement is neutral, and so is giving
  the main thread the X4 to itself (it then ran there 100% of the time):
  the frame is serial, about 30 ms of main-thread work and then about
  30 ms of waiting while the five SPURS threads run the frame's jobs. The
  jobs split evenly over the five (jobmod_56273c8e9287's func_4268, a
  solver loop, is a quarter of their time), so the job phase is the lifted
  SPU code's speed: every SPU register lives in `ctx->gpr` in memory, and
  the lifter keeps none of them in host registers.
  One PGO run of four (ch1i) corrupted guest state at 390 s (null-page
  stores from func_0078DD30, then an indirect call to 0x00D00014) and
  crashed; the other three, and every -O3 run since the vertex-cache fix,
  did not. Until that is understood PGO stays opt-in.
- 2026-12-18: the job modules are lifted with the guest registers in C
  locals (`spu_lifter.py --promote-regs`), loaded on entry and written back
  before every exit and call out, and with the float range checks made once
  per run of statements instead of once per instruction
  (`--defer-float-checks`: the run is redone with the exact helpers when a
  lane fails, so the results are the exact ones). fceq/fcgt/fcmeq/fcmgt and
  frest/frsqest got NEON forms (they were scalar loops on ARM64). The
  cloth solver loop alone, on its own data: 73 ns a constraint, 53 with
  the registers in locals and the NEON helpers, 34 with the deferred checks,
  same registers and local store at the end. On the tablet (PGO build):

  | build | fps |
  |---|---|
  | PGO, placement (ch1l) | 14.8 |
  | PGO, placement, the job lift above (ch1m) | 16.8 |

  The fight's frames show the same scene, hair and cloth included. Now the
  RSX FIFO thread (78% of a core) and the main thread (70%) are the busiest.
- 2026-12-18: the engine's vertex cache now keeps its geometry on the GPU
  on Vulkan too (Metal had it, Vulkan's functions were never wired): one
  256 MB host-visible pool, first fit, a released range reused only after a
  GPU-idle point. A cache hit binds the pool instead of copying vertices and
  indices into the batch rings. The engine's draws also skip a pipeline,
  viewport, scissor or dynamic-state bind that repeats the previous draw's
  in the same command buffer (descriptor sets never repeat here: the UBO
  ring offsets change every draw). `VK_VBUF=0` and `VK_STATE_CACHE=0` turn
  them off. RSX thread 17.1% -> 15.7% of all samples; the chapter 1 fight
  (430-500 s) at 17.7 (ch1p, vertex cache) and 17.6 (ch1q, both) against
  17.4 (ch1o); 18.6 in ch1v, the same build an hour later, so the noise
  between runs is close to a frame. Frames and a video of the fight
  (flicker_scan) show no change.

  Where the main thread's frame goes, from an off-CPU profile
  (`PROBE_PERF_OFFCPU=1`, ch1s): 36 ms running the game's own code, 12 ms
  spinning on SPU job completion (func_00CAE0E8), 14 ms blocked:
  sys_event_queue_receive, the lock-line mutex (cellSpursReadyCountStore
  and stwcx. against the five job threads) and a guest `usleep(1)` retry
  loop on a lock another thread holds. The 36 ms alone cap the fight at
  about 27 fps, so the lifted PPU code itself is the next target.

  Measured and dropped:
  - `g_trampoline_fn` read through the context instead of a TLS descriptor
    call (libmain.so is dlopen'd, so every thread-local access calls the
    linker's resolver, ~3% of the main thread): the inlined check changes
    every lifted function's control flow, which voids the IR PGO profile;
    rebuilt with a fresh profile it ran 17.5 against 18.6 for the old build
    in back-to-back runs (ch1w, ch1v).
  - `PS3RECOMP_USLEEP_SPIN_US=20`: the usleep turns into sched_yield, the
    wait stays (17.25 vs 17.0).
  - Spinning 200 us instead of 20 before parking on the lock-line mutex:
    16.5, worse.
- 2026-12-18: the Android build compiles the PPU lift from an optimised
  copy written by `tools/lift_opt.py` (vendored from the Demon's Souls
  recomp, MIT) into `cache/lift_opt/<title>`; `HS_LIFT_OPT=0` builds the
  plain lift. Passes drain, so, cr, noalias, nan and tail: a tail transfer
  to another fragment becomes a `[[clang::musttail]]` call, and as no chunk
  writes `g_trampoline_fn` after that, the thread-local test after every
  call is compiled out; a compare that only feeds a branch is tested
  directly instead of through `ctx->cr`; XER.SO is dropped (every XER write
  here touches CA only, checked over the 1466 writes); `ctx` is
  `__restrict`; the float NaN rules are tested only on a NaN result. The
  runtime's only write of `g_trampoline_fn` restores the value a callback
  found, so nothing is left pending. Same v1 PGO profile, back-to-back
  pairs in both orders:

  | run | build | fps |
  |---|---|---|
  | ch1x | lift_opt | 19.03 |
  | ch1v2 | plain | 18.10 |
  | ch1v3 | plain | 17.83 |
  | ch1x2 | lift_opt | 18.61 |

  About +0.8 fps. The linker's TLS resolver fell from 2.7% to 1.7% of the
  main thread; what is left there comes from two thread-local counters of
  the hot-read detector in the out-of-line `vm_read*`, and in the job
  threads from the SPU lifter's own trampoline pointer. Frames and a video
  of the fight (flicker_scan: no whole-view blinks) are unchanged. The
  main thread still spends about 28% of its samples in the job-wait spin
  while the five job threads are each busy 35-40%: the jobs wait on the
  order the frame issues them in, not on SPU throughput.

  A PGO profile retrained on the lift_opt tree (no hash mismatch left)
  ran faster (19.7 fps in ch1y2 against 18.5 and 17.6 for the v1 profile
  in ch1x3/ch1x4) but failed 3 runs of 5: ch1y froze at 489 s and ch1y5
  at 425 s, both right after the job lanes were halted by the DMA repeat
  watchdog on line 0x10327A80 (the routine idle halts are on 0x10327A00,
  every ~32 s outside the fight), and ch1y4 corrupted guest state at
  496 s: null-page stores from func_0078DD30, then out-of-range reads --
  the same signature as the PGO crash in ch1i. No v1-profile run of
  lift_opt (four) and no plain run failed. The profile stays v1 and the
  v3 profile is kept in cache/pgo/old; the corruption is a latent bug the
  profile's timing or code layout exposes, still to be found.

  The default build (no PGO) with lift_opt: three runs (ch1z, ch1z2,
  ch1z3) reached the end, 16.7, 16.3 and 16.0 fps in the fight.

- 2026-12-20: Vulkan performance, stability and consistency pass (branch
  `feat/vulkan-android-windows`, shared with the separate Windows Vulkan port
  in `windows/`, `docs/WINDOWS.md`):
  - **Batched texture creation layout transitions** (`vk_eng_texture_create`):
    `UNDEFINED -> GENERAL` now joins the open draw batch (`VK_INIT_BATCH=1`,
    matching color/depth targets) instead of flushing and stalling on a GPU
    fence every time a new texture streams in or recreates after cache eviction.
  - **In-place dynamic 2D texture uploads** (`texture_upload_ordered = 1`),
    **`set_blend_color`**, and **`depth_as_color`** wired into
    `s_vk_engine_backend`: stops destroying/reallocating `VkImage`s on dynamic
    texture changes and avoids CPU depth readbacks through guest memory.
  - **O(1) sampler hash table** (`vk_eng_sampler`), **VS constant dedup**
    (`vk_eng_bind_vs_constants`), and **narrower render-pass external
    dependencies** (`VK_NARROW_BARRIERS=1`, fragment/attachment/transfer stages
    instead of `ALL_COMMANDS_BIT`) to cut RSX-thread CPU and Adreno GPU stalls.
  - **Direct present-thread swapchain blit** (`vk_pt_show`): blits the staged
    frame directly into the swapchain image instead of blitting through
    `s_vk.color` first, removing a full-screen GPU bandwidth pass per frame
    and preserving `PS3_RES_SCALE` + post-processing (`vk_post_frame`).
  - **1:1 720p swapchain & 250 µs frame clock** (`port/hs_android.cpp`): sets
    `PS3RECOMP_VK_SWAPCHAIN_MAX_H=720` (lets Android's Hardware Composer scale
    720p to the 3504×2190 panel in display hardware at ~8.3× fewer present
    pixels; override in `env.txt`) and `PS3_FRAMECLOCK_US=250` (fewer idle
    wakeups on mobile cores while keeping `g_gcm_put_doorbell` instant wakes).
  - **2-slot async batching + `VK_DESC_CACHE`** (`VK_DRAW_BATCH_ASYNC=1`):
    split 64 MB UBO ring + age-2 deferred destruction now lets `VK_DESC_CACHE`
    stay active with async batching (default on Windows; opt-in via `env.txt`
    on Android for testing).
  - **Adreno TBDR scratch-depth discard (`VK_SCRATCH_DEPTH_DISCARD=1`)**,
    **MRU framebuffer cache**, **`PPU_HOTREAD=0`** (removes `__tlsdesc_dynamic`
    from out-of-line `vm_read*`), **failed pipeline variant caching**
    (`variant_failed` bitmask, stopping 53+ mid-battle recompile retries),
    and **audio fixes** (`AUDIO_ELASTIC=16` honored in `cellAudio.c`,
    `PS3_AUDIO_DOWNMIX=itu` soft-limited downmix, 1 µs timer slack on the
    audio mix thread).
  - Measured on the tablet (TB390FU, `vkopt1` & `vkopt_play`, default no-PGO
    build with `lift_opt`, 720p):
    - 3D main menu: **43.4 fps**, `blit_ms avg=0.81 ms`, `descriptor set kept`
      **33%** (was 0%), clean audio (`AUDIO_ELASTIC=16` active).
    - Chapter 1 courtyard fight ("The Art of Battle"): **20.1–20.3 fps**
      against **16.0–16.7 fps** before (+22%, surpassing the earlier 18.6–19.0
      PGO build without PGO), PSS **749 MB** (was 930 MB), zero visual glitches.
- 2026-12-21: CPU, SPU, and audio stability pass (branch
  `feat/vulkan-android-windows`, same tablet TB390FU, 720p):
  - **SPU promoted registers + deferred float checks across all SPU images &
    policy module** (`tools/lift_spu.sh`, `tools/lift_pm.py`): `spu_0000`
    (Havok collide, 1,505/1,680 funcs, `slot_rereq` matches verbatim),
    `spu_0001` (FMOD Ex mixer), `spu_0002` (Havok integrate), and `hs_job_pm`.
  - **Studio-clean audio** (`cellAudio.c`, `host_nice.h`, `port/hs_android.cpp`):
    fixed `AUDIO_ELASTIC=16` burst-draining FMOD's 8-block ring (pre-queues
    silence in SDL2 + 512-sample AAudio buffer), moved `spu FMOD` off the two
    2.0 GHz slow cores onto the six fast cores (`HS_FMOD_SLOW=1` reverts),
    and boosted `audio mix` + `spu FMOD` to `nice -16` (`PS3_BOOST_NICE`).
    `AUDIO_RATE=1` dropped from **40–59 holes/s (50% silent)** to **187.5
    blocks/s, 0.0% silent, 0 skips, 0 underruns, 0+0 holes**.
  - **Ranged VS constant uploads & FIFO fast-path** (`rsx_vp_decompiler.c`,
    `rsx_draw_engine.c`, `rsx_vulkan_backend.c`, ported from `pes13-recomp`):
    copies only the `vp_c[]` rows each vertex shader reads + viewport tail
    (`PS3RECOMP_VK_VPC_FULL=1` reverts) and skips texture-decode invalidation
    on VP/constant FIFO uploads. Benefits both Android and Windows Vulkan.
  - **Compiler flags, async batching, TLS & WFE job-wait relax**:
    `-O3 -fno-semantic-interposition -fomit-frame-pointer` on runtime + SPU
    and `-fno-semantic-interposition -fomit-frame-pointer` on PPU chunks;
    `VK_DRAW_BATCH_ASYNC=1` enabled by default on Android (RSX CPU 11.6% →
    7.05%, `blit_ms` 0.67–1.25 ms, `descriptor set kept` 20–26%, zero visual
    glitches); `SPU_SPIN_WATCH=0`, `SPU_DMA_REPEAT_LIMIT=0`, `SPU_RECENT_PC=0`;
    `SPU_LOCKLINE_SPIN=512`; `tools/ppu_spin_wfe.py` + `HS_JOBWAIT_WFE=1`
    (`ldaxr`+`wfe` on `func_00CAE0E8`/`func_00CAE13C`).
  - Measured on TB390FU (`audio_spu_prof`, `wfe_ranged_audio`, `pgo_v1_o3_ch1`,
    `spu0_promote_ch1`): Chapter 1 courtyard rose to **25.4–27.0 fps**
    (no-PGO) and **26–30.0 fps** (`29.8 fps` on fort climb, `30.03 fps`
    window, `0` audio holes, `0` visual glitches) with PGO v1.
  - **Per-context SPU caches (`undecuple/loom` patches `1017` & `1124`)**
    (`spu_context.h`, `spu_channels.c`): moved `mfc_cache` (enabled by
    default, `SPU_MFC_LOOKUP_CACHE=0` disables) and `dcache[512]` out of
    TLS/locks into `spu_context`. Measured in `loom_ctx_cache` (180 s,
    Chapter 1 courtyard `t150`/`t180`): `mfc_for` vanished from simpleperf,
    `spu_lifted_lookup` fell `1.21% -> 0.53%`, `spu_drain_call` fell
    `1.16% -> 0.75%`, `FMOD spu_wrch` fell `0.95% -> 0.47%`, total CPU
    samples dropped 38% (`65,956 -> 40,717`), and the run measured
    **27.8 fps steady** (`dropped=0`, `0` audio holes, `descriptor set
    kept 28%`, `viewport+scissor kept 77%`).
  - Correction (2026-12-22): that 27.8 fps, and the 25.4-30 fps above, are
    not the chapter 1 fight. `loom_ctx_cache` was a 180 s run whose pad
    script only starts a new game: its `t120` frame is the opening cutscene
    (Nariko and Shen), on a tablet that had not heated up yet. The chapter 1
    fight, measured the documented way (`tools/ch1_pad_script.py`, fliprate
    430-500 s, CPU ~102 C, prime core held near 2.25 GHz), was 18.1 fps on
    that build and 19.8-20.6 fps on the 2026-12-22 builds.
- 2026-12-22/23, heat and the job wait. The chapter 1 fight, 430-500 s,
  1152x720, a hot tablet (every arm ran at about 102 C mean, 104-106 C peak
  on the CPU), one run each unless noted:

  | build, setting | fps | worst 5 s | CPU |
  |---|---|---|---|
  | morning base (base2) | 18.2 | | 4.3 cores |
  | native6, `VK_SUB_BATCH_MAX=0` (n6sub) | 21.3 | 18.9 | |
  | native6, GPU clock not held, `HS_ADRENO_TURBO=0` (n6tb) | 26.0 | 23.3 | 3.7 cores |
  | native7 (n7base) | 21.2 | 17.8 | 4.2 cores |
  | native7, `HS_JOBWAIT_PARK=1` (n7park) | 21.2 | 18.8 | -3% |
  | native7, `HS_ADPF_CRIT=1` (n7crit) | 20.7 | 17.5 | |
  | native7, `HS_TIMERSLACK_ALL=0` (n7slack) | 20.8 | 18.3 | |
  | native7, `HS_SUSTAINED=1` (n7sus; not supported on TB390FU) | 21.5 | 19.4 | |

  - The job wait was decoded in Ghidra (`analysis/ghidra`, generated):
    `func_00CAE0E8` waits until the smallest of seven u16 progress counters
    at base+0x12..0x1E reaches a target, `func_00CAE13C` does it for every
    queued job, `func_00CADCC8` is the same test without the wait (called
    from `func_00B45264`, "is this job busy"). `HS_JOBWAIT_PARK=1`
    (`port/main.cpp`) sleeps on a coherence watch of the counters' line
    after 20 us: the three functions (5.3% of all samples) left the profile
    at the same frame rate, so the main thread's wait is not the cost; the
    jobs are.
  - Both are defaults from native8: the job wait parks, and the GPU clock is
    left to the governor. The 26 fps without the clock hold is one run,
    with Nariko in another corner of the yard; two repeats against the old
    default are still to run. Other ports on the same tablet measured the
    same switch as neutral (inFAMOUS) or -10% (inFAMOUS 2).
  - n6b froze at 418 s with the DMA ring on (`SPU_DMARING`): the policy
    module lane had run job 207 (the cloth solver, `jobmod_56273c8e9287`),
    fetched its next descriptor (0x1025FA00), issued a garbage transfer and
    halted past the job's code. No stray DMA had touched its local store.
    Open; with the PGO crash above, the reason PGO stays opt-in.
  - 2026-12-23: `tools/lift_jobmods.sh` had lost the pointer-table entries
    since 2026-12-22 10:19 (a comment between a line continuation and the
    command dropped `LBP_JOBMOD_EXTRA_FUNCS`), so native6 to native8 ran the
    routines the job modules reach through their function tables in the
    SPU interpreter. Fixed; the numbers above are to be measured again on a
    regenerated lift.

- A probe that starts with the display asleep measures nothing: the
  activity gets no surface, the renderer never opens its window, and the
  game only times out in `GcKernel::Present()` every 4 s (ch1e/ch1f, a
  black run that looked like a 0.2 fps regression). `probe.sh` now keeps
  the screen on for the run and warns when the renderer's window is
  missing at 30 s.

## Controls

A controller (Bluetooth or USB) works as on the Mac. Without one, the app
draws a pad over the game (`HSActivity` + `TouchControls`, an Android view
above SDL's surface): a floating left stick that starts where the thumb
lands in the lower left, the face buttons in a diamond on the right, L1/L2
and R1/R2 in the top corners, the d-pad above the stick, a small right
stick beside the face buttons, Select and Start at the top, and MENU, which
presses L3+R3 (the in-game menu). The round button at the top hides the
pad and shows it again (remembered). Using a controller hides it until the
screen is touched.

The state goes through JNI to `ps3_pad_touch_set` in the toolkit's cellPad,
which adds it to port 0 the way the Mac's keyboard is added: buttons
OR-ed, a stick wins while it is moved, so a controller and the touch pad
work together. A press is kept until the game has polled it once, so a
tap shorter than a frame (55 ms at 18 fps) is not lost. In `env.txt`:
`HS_TOUCH=0` (no pad), `HS_TOUCH_SCALE=1.2` (size, 0.5-2),
`HS_TOUCH_OPACITY=0.6` (0.1-1).
## Sharing the tablet

Several ports test on one tablet. Every script that uses it takes
`/Users/Shared/r1android/device-<serial>.lock` (the GTA2 port's convention,
`tools/android/device.sh`) and gives it back when done. The lock is set
up at each script's top level: in zsh an EXIT trap set inside a function
fires when the function returns, and an early version gave the tablet back
a second after taking it.
