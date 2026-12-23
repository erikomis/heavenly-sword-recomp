# Roadmap

🌐 **English** · [Português (BR)](ROADMAP.pt-BR.md)

Status of the native Heavenly Sword (`BCUS98132`, disc v01.00) port to
macOS/arm64 (with experimental Windows and Android builds) and what comes
next. `[x]` = done and verified; `[ ]` = to do.

## Status at a glance (2026-12-23)

- **Runs:** boot, logos, the game data install, the title screen, the main
  menu and its attract video, the whole prologue (opening cinematic, first
  battle, the ch0 level load, purgatory), back to the menu with CHAPTER
  SELECT unlocked, and chapter 1's fort battle. Sound throughout. Screenshots
  in the [README](README.md).
- **Speed:** 59.73–59.78 fps mean over 210 s in clean courtyard probes, no
  frame over 33 ms (menus and FMV at the game's 30). Sustained 60 in the
  heaviest fight is still to confirm ([protocol](docs/performance.md)).
- **The mid-battle freeze:** found and fixed on 2026-12-02 (below): 2 in 20
  fort-battle runs before, none in 42 since.
- **App:** the launcher (from the Afro Samurai port) and a RecompLauncher
  entry landed on 2026-11-30; the first release, v0.1.0, on 2026-12-01.
- **Other platforms:** Windows builds from source and plays (experimental,
  23–28 fps at 1440p in the prologue battle); Android is in progress on a
  Snapdragon 8s Gen 4 tablet (21–22 fps in chapter 1's fight at 720p, goal a
  steady 30). Details under [Other platforms](#other-platforms).
- **Not yet:** chapter 1 played through, the rest of the story, a full
  controller session, a steady 30 on Windows and Android, Linux.

---

## What is missing to be 100% playable

### Blockers

- [x] **The mid-battle freeze** (2026-12-02). The frame stopped while the
      sound went on: the main PPU thread slept on the job manager's "PPU
      idle" semaphore for a completion that never came, because one Havok
      task (`spu_0000`) waited for good for a free job-buffer slot.
  - The cause: the slot allocator (`0x1A2DC`) sends the PPU refill thread
    one request when the slot bitmap is empty, then only waits for the
    bitmap to change. When other tasks took that refill first, the requester
    woke to an empty bitmap with its one request spent. Two freezes caught
    with counters only (`PS3_EVTQ_RING=watch`) showed it: every SPU wake-up
    sent had been received, the refill thread slept with nothing pending,
    and the task waited on a bitmap with no free slot and no refill under
    way. The bitmap does not leak: in normal play its free count swings
    from 0 to 13.
  - The fix (`tools/spu_patches.py`, applied to the lifted code after the
    SPU lift) asks again when the task wakes to that empty bitmap and its
    request is really gone: nothing pending on the refill queue, the refill
    thread asleep on it, and the slot word still zero
    (`spurs_port_request_lost` in the toolkit). `HS_SLOT_REREQ=0` turns it
    off. Besides these requests, the queue carries only the PPU's stop
    message to the refill thread at a level change.
  - The first version (2026-12-02) asked again at most every 2 ms on any
    empty wake, without checking. It cost about 0.7 fps in the fort battle
    and the extra requests found the queue full 142 times in 30 runs. The
    checked version (2026-12-03) asks again 2 to 19 times per 540 s run and
    costs about 0.45 fps (59.23/59.24/59.47 against 59.69/59.94/59.78 in
    three pairs, 300–510 s). Its BUSY wait totals 113 ms per run, so the gap
    is not the check itself; part of it may be that the runs without the fix
    that reach the end are those where the race did not happen.
  - Without the fix, a stranded task does not sleep: it wakes on every
    write to the line and spun some 420,000 times a second after the
    picture stopped (an observe-only build, 2026-12-03).
  - Seven-minute fort-battle probes: 2 freezes in 20 runs before, 0 in 42
    with the first version and 0 in 30 with the checked one. That rules out
    the old rate, not a much rarer one; a long played session is the next
    check.
- [ ] **Play chapter 1 through** and validate its checkpoints, transitions
      and audio restarts beyond the fort battle probes.
- [ ] **The rest of the story:** the chapters bring no SPU module of their
      own. All 465 WADs of the disc (57,492 entries, 11.5 GB inflated,
      2026-12-02) hold no SPU ELF, no `0xC0DEC0DE` job module and no PPU ELF
      or SELF; the same search on the EBOOT finds the 3 images and 12 modules
      already lifted. In those modules, every code address an `ila` loads or a
      pointer table holds has a lifted entry; some 200 routine heads that
      nothing found names (about 160 of them in two job modules) have none.
      Left: whether a later chapter reaches one of those, which needs the
      chapters played (`SPU_INTERP_STATS` shows it); lift them as they appear.

### Stability

- [x] Two memory leaks in battle (2026-12-02): the lock and condition
      variable of every short-lived SPU task, and Metal texture descriptors
      with no autorelease pool to drain. Heap growth over 380 s of the fort
      battle: 68.6 MB before, none after.
- [x] Brief hitches reported in manual fort combat. Run the same scene alone,
      without frame dumps, and inspect the worst present intervals with
      `tools/frametimes.py --worst 10 --stall-ms 50`; the original report
      overlapped an automated probe and used GPU readback, so it cannot
      isolate the cause. Headless (2026-12-03): runs without the freeze fix
      have no present over 33 ms in 300–510 s, and the shader cache was
      ruled out; with the fix each run shows one burst of about a second of
      60–490 ms frames that lines up with no re-request. In fullscreen
      (2026-12-08), the player's settings (auto 2.25, SMAA, anisotropic 16,
      sharpening 0.6) over 300–510 s: no present interval at or over 50 ms,
      the worst 47 ms in vert+ and 41 ms at 16:9. The heavy end of the
      battle runs at ~53 fps there either way (53.66 vert+, 53.13 16:9),
      so vert+ costs nothing measurable; x1 holds 60.
- [x] A New Game probe that reaches chapter 1 by itself (2026-12-04):
      `PAD_SCRIPT="$(tools/ch1_pad_script.py)"`. New Game plays the opening
      movie and the prologue battle before the menu with CHAPTER SELECT
      shows, and that menu arrived around 270 s in one run and after 295 s in
      the next, so the old presses at fixed times (62–116 s) landed in the
      prologue and the old `ch1fps` probe sat on the menu from 300 s on. The
      script pulses CROSS every 5 s from 250 to 400 s, which takes the
      default at every step (menu, chapter wheel on CHAPTER ONE) and skips the
      cutscenes. In `ch1nav2` the dumps show chapter 1's opening fight ("The
      Art of Battle", HUD up) from 410 s to the end at 600 s.

### Graphics

- [ ] Check the toolkit's picture features on this game in a window:
      internal resolution, MetalFX upscaling, FXAA and SMAA, sharpening,
      anisotropic filtering, the colour filters and frame generation.
      Done in fullscreen in the fort battle (2026-12-07): internal
      resolution x1 to x4 and auto, SMAA, sharpening and anisotropic 16,
      picture and fps (see Graphics and resolution, below). 2026-12-08,
      fullscreen with a real screen capture: FXAA clean; the colour filters
      (`PS3_LUT_PRESET=film`, vibrance, contrast, vignette) graded as asked
      at 59.92 fps; MetalFX upscales (1280x804 -> 3022x1898) but both
      captures were covered by another window, so its picture is still to
      see. Frame generation does not run on this game yet:
  - It only exists on the old present path; this port's default present
    thread (`PS3RECOMP_RSX_PRESENT_THREAD=1`) skips it without a word.
  - The toolkit's vote for the camera found no shared view-projection:
    Heavenly Sword uploads a premultiplied matrix per object (the position
    comes from `c[268..271]` in 74 programs and `c[280..283]` in 26, and
    neither gives one camera a frame: 166 and 1 degree fields of view). Its
    viewports map depth the OpenGL way (scale and translate 0.5), which the
    vote now accepts, and `PS3_FRAMEGEN_VOTE_MIN_W` keeps the 1024x3072
    shadow atlas, which outvoted the scene, out of it.
  - Next: the camera from the game itself (the projection is built in
    `func_00A426E0`, see vert+) handed over with
    `rsx_draw_engine_framegen_camera`, and the interpolation moved onto the
    present thread.
- [ ] Compare a few scenes against a reference capture (RPCS3 or the
      console) for missing effects.

### Saves

- [x] The game writes and loads its autosave (`BCUS98132-GAMEAUTOSAVE`),
      which the probes use to start from the same point.
- [ ] Check save and load at every chapter's checkpoints.

### Controls

- [x] Keyboard and mouse: a melee layout (WASD, mouse camera, J/I/K/L for
      the face buttons, Q/E for the stances), remappable.
- [ ] A full session with a controller (DualSense, DualShock 4, Xbox):
      buttons, rumble, the stances, the Sixaxis moments.

### Rebuild

- [x] One command from the disc (`tools/install.sh`), resumable after a
      failure; the steps one by one with `tools/rebuild.sh`.
- [ ] A clean rebuild on a second Mac, from a fresh clone, to prove the
      pipeline does not lean on this machine's state.

## After it is playable (improvements)

### Graphics and resolution

- [x] Internal resolution x1 to x4 that keeps its picture (2026-12-07).
  - At `PS3_RES_SCALE=1.5` the fort battle went near black: the title's
    luminance chain (64x64 halved down to the 1x1 the PPU reads its
    exposure from) stops halving at a scale that is not an integer, and the
    exposure came out ~10x too dark (mean luminance 5-10 against 76-80 at 1
    and 2). `PS3_RES_SCALE_SMALL=native`, on by default, keeps targets up
    to half the display at the guest's size; 1.5 now matches 1.
  - `PS3_RES_SCALE_BIG=fit`, on by default: the title's 2560x1440 scene
    (its own 2x2 supersample of 720p) is scaled only as far as the scaled
    display, not by the whole scale. At 3 the scene's GPU time per frame
    fell from 24.3 to ~12 ms; the supersample beyond the display is what
    goes.
  - With SMAA or FXAA and a picture larger than its place on screen, the
    anti-aliasing now runs after the Lanczos reduction, at the screen's
    size: x3 fullscreen with SMAA went from 42 to 50 fps.
  - Fullscreen fort battle, SMAA, aniso 16, sharpen 0.6: x1 59.9 fps, x2
    59.9, auto (2.25 on a 3024x1964 panel) 59.9, x3 about 51 (200-300 s;
    37-40 over the heavier 300-510 s), x4 48.7. x3 and x4 are held by the
    game's main thread, not the GPU (see Performance). On a screen smaller
    than 4K, auto already uses every pixel of it.
- [x] Taller screens (16:10 and the MacBook panels), vert+ (2026-12-08).
  - Fullscreen and borderless take the screen's shape by default
    (`PS3_ASPECT=auto`, also when unset, resolved in `hs_defaults()`); a
    window and a headless run keep 16:9. On a 3024x1964 panel the black
    bars above and below are gone. macOS fullscreen puts the window below
    the notch, so auto takes the screen's safe area (3024x1900 here, a
    1280x804 picture); borderless takes the whole frame.
  - Below 16:9 every engine target is `(16/9) / aspect` times taller
    (1280x831 at 3024:1964) and the HUD keeps 16:9 in the middle, its
    rectangle starting on a whole pixel (a fractional start, 55.66, left a
    black row across the picture). Frames of overlay alone get bars above
    and below.
  - The game half: the aspect at `ctx+0xD0` alone would squeeze the 16:9
    width into the narrower screen, so the projection (`func_00A426E0`) and
    the culling frustum (`func_00A5948C`) also get the tangent of their
    vertical half-angle divided by k (two more hooks in
    `tools/hs_aspect_hook.py`, after each one's `tanf`, for the main view's
    aspect only): the 16:9 width seen, more height.
  - Fort battle headless at 3024:1964: the picture fills the height,
    nothing stretched, the HUD where it is at 16:9; 21:9 rechecked, the
    same as before. Not yet measured: the fps cost of the ~15% more
    pixels, a whole session in a window.
  - Left: the on-screen tests keep the 16:9 height, so something at the
    very top or bottom edge may count as off screen (nothing seen in the
    fort); the pause menu's veil stays 16:9. The launcher's Native now
    means the screen's shape in fullscreen.
- [ ] Ultrawide (21:9 / 32:9), `PS3_ASPECT` (2026-12-04, headless so far).
  - The toolkit half came from the inFAMOUS 1 fork: every engine target is
    `aspect / (16/9)` times wider (1680x720 at 21:9), viewports, scissors,
    WPOS and the readback samplers scale x and y apart, and the present
    shows the wide image. The draws after the game's final composite into
    the display buffer (FP `ac2a6b7cf0fa8b68`, found with
    `PS3RECOMP_ENG_HUDLOG`; the port sets `PS3_ASPECT_HUD_AFTER`) are its
    HUD and keep 16:9 in the middle.
  - The game half is hor+ (the vertical field of view kept). The main
    view's projection takes its aspect from the render target, width over
    height, in `func_00732378` (`0x0073241C`); a lift hook
    (`tools/hs_aspect_hook.py`, pinned with the toolkit's `lift_hooks.py`)
    widens that quotient when it is 16:9. Its culling frustum and shader
    constants follow from the same value. The on-screen tests compute
    `x * 16 / 9 * y` with a 16.0 each from its own TOC slot;
    `port/aspect.cpp` writes `9 * aspect` into five of them and the aspect
    into the one place it is folded, after checking every slot's bytes. The
    three camera-framing slots stay at 16.0.
  - Fort battle at 21:9, headless: more to both sides at the same height,
    no stretching, the HUD round and where it is at 16:9. In the pause menu
    the 3D background widens and the menu stays 16:9, but so does its dark
    veil, so the sides look brighter than the middle.
  - Cost in fps: none measurable on this Mac. Fort battle, the benchmark
    save, ftrace over 300-510 s, the two alternating: 16:9 at 57.76 and
    58.87 fps (63 and 65 frames over 25 ms), 21:9 at 58.91 and 59.79
    (22 and 8). Every run was faster than the one before it, so take
    21:9 as level with 16:9 here, not faster. The battle runs close to
    the 59.94 Hz cap, so the 31% more pixels did not show; a slower GPU
    may see them.
  - The launcher has the setting (Native, 21:9, 32:9; experimental).
  - Left: a windowed session and 32:9.
- [ ] Button prompts that follow the controller (Xbox, keyboard), as the
      Afro Samurai and inFAMOUS 2 ports do; needs this game's prompt
      textures found.
- [ ] HDR (EDR) and temporal upscaling: not started; the temporal ones need
      motion vectors.

### App to install and play (launcher)

- [x] The desktop app, from the Afro Samurai port's launcher: install from
      the disc, rebuild, play, graphics / performance / game / controls
      settings, saves manager, debug mode and log viewer, the disc's icon,
      Play shortcut, Add to Steam (2026-11-30).
- [x] RecompLauncher: `recomplauncher.json`, the headless `--prepare` /
      `--play`, a zip for the listing (2026-11-30).
- [x] The first release, v0.1.0 (`.dmg` and the RecompLauncher zip): the
      whole bundle signed ad hoc and checked with `codesign --verify --deep
      --strict`, no home paths in any file, and a quarantined copy opened as
      a download would: macOS asks once to allow an unnotarized app, it does
      not call it damaged (2026-12-01).
- [ ] Notarization (needs a Developer ID), so the first open asks nothing.
- [x] Self-update, as the inFAMOUS 2 app does (v0.1.1, 2026-12-01): each
      release carries a `.app.tar.gz` signed with the project's minisign key
      and `latest.json`; the app checks the signature and its version before
      it swaps itself in place. The first update to install this way is the
      one after v0.1.1.
- [ ] A windowed test of every page of the app on this game. Done in a
      browser so far (2026-12-01): every page and Advanced tab, EN and
      pt-BR, rendered from the built frontend with `scripts/ui-mock.js` in
      headless Chrome; it fixed a "rebuild" note that repeated under option
      rows on every status refresh and three texts carried over from the
      Afro Samurai app (the controls layout, frame generation at 30, the
      skinning fps). Still to do: the real app clicked through in a window.

### Performance

- [x] Sustained 60 rendered fps in the heaviest courtyard fight
      (2026-12-08, x1): 59.94 fps over 300–510 s, the worst interval
      21.3 ms and none ≥25 ms, on the same-save protocol with every current
      default; a repeat with sparse frame dumps showed the battle on screen
      through the window ([docs/performance.md](docs/performance.md)).
      Earlier clean runs had reached 59.73–59.78 with four to five
      intervals ≥25 ms.
- [ ] The main thread's busy-waits on the WWS lane counters
      (`func_00CAE0E8` / `func_00CADCC8`, about 10% of its time): wake the
      job lanes sooner instead of spinning. A first step is on by default
      (2026-12-07): `PS3RECOMP_SPURS_WORKER_WAKE=1` wakes only the worker a
      dispatch filled, x3 fullscreen +3.5 to +7.6% and far fewer frames over
      33 ms. A sample at x2 and x3 put the frame at ~14 ms of the main
      thread's own work plus ~3-4 ms waiting on the job chain; the spin
      fell from ~2.8 to ~1.8 ms a frame, partly turned into an event-queue
      wait. 2026-12-08, x3 headless, fort battle 200–300 s: the defaults
      58.98 fps; `PS3RECOMP_SPURS_STORE_WAKE=1` 54.09, `SPURS_IDLE_MAX=0`
      51.84, both 54.83 -- rejected. Headless x3 is that close to 60, so
      the job wake is not what holds x3 in fullscreen; there the RSX
      thread's drain varied from 5 to 17 ms a frame between runs of the
      same settings (the battle's own load), not with the filter switched
      on.
- [x] The RSX thread lighter (2026-12-07): the fragment program's analysis
      kept per program instead of redone each draw, the staging arena
      sized from the last commit instead of doubled from 4 MB, unchanged
      constants not staged again, and the vertex cache's hits drawn from
      buffers that stay on the GPU. The drain at x3 went from ~18 to
      ~11-12 ms a frame; windowed x2 with vsync is back to 59.5-59.7 fps.
- [x] The NEON VMX/SPU helpers and native byte permutation, measured with
      the [same-save protocol](docs/performance.md). The exact NEON
      floating-point helpers are in (run B2), and lifted SPU code runs in
      the SPU's own round-toward-zero mode on the native instructions
      (`SPU_FLOAT_RZ=1`, default). Native byte permutation was correct
      (3,160,626 vector comparisons, 1,533 lifter checks) but bought no
      speed (52.12 fps over 300–510 s), so it was removed: tried and
      rejected.

### Other platforms

- [ ] Windows (experimental, 2026-12-21): built from source with
      [docs/WINDOWS.md](docs/WINDOWS.md) (clang-cl, Vulkan) and played
      through the app's Play button; installing from the app stays macOS
      only. The characters' ambient light is right, and the crash at a
      level's start is fixed (0 in 10 runs since). At x2 (1440p) the
      prologue battle runs at 23-28 fps (26-27 with PGO): not yet a steady
      30. Half of the main thread's frame is spent waiting for the SPU jobs
      while the five job lanes are about half idle.
- [ ] Android (in progress since 2026-12-17, [docs/ANDROID.md](docs/ANDROID.md)):
      a native arm64 build of the same lift, drawn with Vulkan, packed into
      an APK on the player's Mac from their own disc (the app's Android
      card) and never published. On the test tablet (Lenovo TB390FU,
      Snapdragon 8s Gen 4, Adreno 825) it boots, plays the prologue and
      reaches chapter 1's fight, with touch controls and pads. That fight at
      1152x720 runs at 21–22 fps (18 on 2026-12-22 morning, 11–12 on
      2026-12-17), with the CPU at about 102 °C. Next: the SPU job modules'
      speed (the main thread waits on them), the GPU clock left to the
      governor (26 fps in one run, repeats pending), the freeze in the cloth
      solver job (one run of about ten), then PGO by default.
- [ ] Linux: the toolkit builds there; the port needs the work Windows got.

### Out of scope for now

- Other regions and versions of the disc (only `BCUS98132` v01.00 is
  supported; the EBOOT and its SPU modules would differ).

## Done and finished

### Boot and pipeline

- [x] Port layout, runner and tools from the Afro Samurai port; the toolkit
      at upstream v0.20.0 with its patch carried over.
- [x] Boot through the C runtime: every TOC-switch stub is a function (six
      TOCs, 4,888 stubs).
- [x] The time base read through `mfspr` TBL/TBU (logos, every timed
      transition).
- [x] English unless `PS3_LANG` says otherwise.

### From the menu to gameplay

- [x] Game data install to the HDD (1.6 GB) and the system cache.
- [x] Title screen, **main menu**, the menu's attract video, the prologue's
      opening cinematic and first battle.
- [x] The console's user-memory size: `PS3_MEM_TRUTH` reports the real
      numbers, the game takes its full 180 MB heap and the ch0 load no
      longer blacks out.
- [x] The prologue plays through: the ch0 level load, its battle,
      purgatory, and the menu with CHAPTER SELECT unlocked.
- [x] Chapter 1 entered, its fort battle running in probes.

### Sound

- [x] FMOD Ex's SPU mixer lifted plainly, `sys_spu_thread_receive_event`
      served for lifted threads: sound.
- [x] FMOD's audio restart: `sys_spu_thread_group_terminate` stops the lifted
      threads, the groups terminate and destroy cleanly.

### Performance

- [x] The WWS Job Manager's policy module lifted (raw SPU bytes in the
      EBOOT), then its twelve job modules and Havok's virtual-method
      entries: nothing in chapter 1 runs in the SPU interpreter (5 → 15–18 →
      41–48 fps).
- [x] The PPU runs one frame ahead (`GCM_WAITFLIP_PPU=2`); SPU threads cache
      their MFC engine (`SPU_MFC_LOOKUP_CACHE=1`).
- [x] Present on its own thread; native SPU float mode; the SPURS ready count
      without the instance lock; worker QoS and a 100 µs FIFO poll: chapter 1
      at 59.7–59.8 fps mean in clean probes.

### Controls

- [x] A keyboard and mouse layout for a melee game (`port/input.toml`).

### Tools and infrastructure

- [x] `tools/build.sh`: one build at a time, stops on low memory or disk.
- [x] `tools/probe.sh`: headless runs with a run lock shared with manual
      play, metadata beside every log (binary hash, revisions, settings),
      pad scripts, frame dumps and snapshots.
- [x] `tools/fliprate.py` and `tools/frametimes.py` for honest fps numbers;
      [the chapter 1 measurement protocol](docs/performance.md).
- [x] `PS3_EVTQ_RING`: a per-queue ring of the last event pushes, receives
      and SPU sends, dumped when a receive blocks for more than 4 s; `watch`
      keeps counters only and also lists every SPU reservation holder. With
      `PS3_WATCH_WORD` (one guest word sampled over a run), the tools that
      found the freeze.
- [x] [`AGENTS.md`](AGENTS.md): the operating manual for anyone (or any
      agent) working here.

## Giving back

The toolkit changes live in one patch
([`patches/ps3recomp-d81c393e-hs.patch`](patches/)); the ones that help every
port go upstream to [ps3recomp](https://github.com/sp00nznet/ps3recomp) as
pull requests. Open now: #854 and #859.
