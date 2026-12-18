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

## Sharing the tablet

Several ports test on one tablet. Every script that uses it takes
`/Users/Shared/r1android/device-<serial>.lock` (the GTA2 port's convention,
`tools/android/device.sh`) and gives it back when done. The lock is set
up at each script's top level: in zsh an EXIT trap set inside a function
fires when the function returns, and an early version gave the tablet back
a second after taking it.
