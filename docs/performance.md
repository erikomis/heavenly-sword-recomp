# Chapter 1 performance measurements

These measurements concern the fort courtyard with an active battle. They do
not validate a complete chapter playthrough or sustained 60 FPS.

## Clean experimental runs, 2026-11-25

| Run | Executable SHA-256 | Mean FPS | p50 ms | p95 ms | p99 ms | Worst ms | Intervals >50 ms |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| B2 | `5dff728a06b2517dd0330c8ab816e5a059581cc68bde72c775ff1871ceca1302` | 49.84 | 17.81 | 26.82 | 71.73 | 461.52 | 105 |
| C1 | `1e7894baaec16f71f5b27266242fe7d764408383782577fca7fbcc7a25a37c0b` | 55.37 | 17.52 | 20.64 | 28.70 | 159.92 | 8 |
| C2 (worker QoS 2) | `d67b8d03adf38bbe0abfcac7a2855dee7305a9201dcdd505a1d1ff43f2ecdbcc` | 59.63 | 16.53 | 19.09 | 20.33 | 24.93 | 0 |
| C2 repeat | `d67b8d03adf38bbe0abfcac7a2855dee7305a9201dcdd505a1d1ff43f2ecdbcc` | 58.54 | 16.99 | 18.49 | 19.66 | 26.50 | 0 |

B2 adds exact native ARM VMX/SPU floating-point helpers. C1 also snapshots the
mapping for raw 16-byte vector loads/stores and enables
`HS_PPU_SEPARATE_CONTEXT_MEMORY`. This compiler option assumes every live PPU
context occupies a different allocation from the live guest RAM mapping. It
is enabled by default for this port; other ports must establish that allocation
invariant before enabling it.
It does not prohibit aliases of the context through global/thread-local
pointers. The generated-code test covers such an alias through an opaque call.

The B2/C1/C2 measurements use presentation endpoints in the full 300–420 s window,
without discarding stalls. There were no samplers, debugger attachments or
frame readbacks before the end of that window. Later captures confirm an
active courtyard with bodies and NPCs. The 10-second C1 windows range from
53.14 to 57.95 FPS. B2 and C1 do not achieve sustained 60 FPS. C2 is close to the console's
nominal 59.94 Hz rate, and its exact-binary repeat reached 58.54 FPS without >50 ms stalls.
Neither establishes locked 60 FPS.

The save seed and wall-clock pad script were identical, but the battle is not
a deterministic replay: enemy counts and combat state can differ. These runs do not fully isolate the change's causal benefit. Older A1/B1
runs were disturbed before measurement and are unsuitable paired controls.

## Longer clean captures

C5 and C6 used the exact C2 executable and QoS mode 2. Only the FIFO idle
poll interval changed; the guest vblank stayed at 16683 us. These runs used
the full 300–510 s window, without sampler/debugger/readback during it.
Post-window images confirm the courtyard. No competing compiler or game was
recorded by the process monitor in either measurement.

| Run | FIFO poll us | Mean FPS | p50 ms | p95 ms | p99 ms | Worst ms | Intervals >=25 ms |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| C5 | 250 | 58.65 | 16.81 | 19.32 | 22.76 | 177.71 | 62 |
| C6 | 100 | 59.47 | 16.75 | 18.64 | 20.64 | 64.05 | 41 |

C5 logged two GcKernel timeouts during loading, before the measurement.
C6 logged none. The comparable 300–420 s means were 57.92 FPS (C5) and
59.62 FPS (C6). Combat-state variation still limits causal attribution.
C6 is close to the nominal rate but has not established locked 60 FPS.
This port defaults to QoS 2 and a 100 us FIFO poll; setting
`PS3_FRAMECLOCK_US=1000` restores the previous idle interval.

## Current defaults, 2026-12-08

The same protocol (benchmark save, pad script, 540 s, `PS3_FTRACE` over
300–510 s, headless, x1) on executable `42087913b1e4`: every default of
2026-12-08, including the present thread, the RSX-thread work of 2026-12-07
and `PS3RECOMP_SPURS_WORKER_WAKE=1`.

| Run | Frame dumps | Mean FPS | p50 ms | p95 ms | p99 ms | Worst ms | Intervals >=25 ms |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| P60b | none | 59.94 | 16.73 | 18.14 | 18.76 | 21.30 | 0 |
| P60c | every 1000 presents | 59.89 | 16.75 | 18.11 | 18.77 | 44.22 | 14 |

P60b is the clean measurement: the console's 59.94 Hz with no interval over
21.3 ms in 210 s. It wrote no image, so P60c repeated it with a frame dump
every 1000 presents to show the scene: the fort battle from 160 s to the end
(enemies, bodies, the HUD), at the same luminance throughout the window.
Twelve of P60c's fourteen long intervals fall exactly 16.70 s apart, on the
dumps' readbacks; the other two are 26.5 and 29.8 ms. P60a is void: the Mac
slept mid-run (three hours of wall clock for 540 s of probe).

## Rejected trials

The native byte-permutation C4 trial passed 3,160,626 independent vector
comparisons and 1,533 lifter checks, but failed the runtime performance gate:
52.12 FPS over 300–510 s, without a confirming screenshot. Its correctness
review does not establish a speedup. The helper and changed lifter emission
were removed; its sources/tests and binary remain local archives.

### FIFO wake trial

C3 connected the toolkit's FIFO wake notifications to the port's condition
variable, with PPU/SPU put kicks enabled and QoS mode 2 unchanged. It reached
55.82 FPS in the comparable 300–420 s window and 54.31 FPS over 300–510 s
(p95 21.10 ms, p99 23.73 ms, worst 48.89 ms). The scene was confirmed after
the window. This trial was removed; its sources and binary remain local
artifacts. It is not enabled in the port defaults. Battle-state differences
still limit causal attribution, but these results do not justify keeping it.

## Metal stage-reuse trial

`PS3RECOMP_METAL_STAGE_REUSE=1` kept a bounded pool of staging arenas and
re-acquired the smallest one that fits, instead of growing through
intermediate capacities each submission. The C7r walker profile showed the
FIFO walker spending ~19% of its samples in the Metal driver's
`_platform_memmove`, which this trial aimed at. All runs below used the same
executable (`12096c563518`) and the same save seed, script and window
(300–510 s, battle confirmed from ~92 s to ~496 s).

| Run | Stage reuse | Mean FPS | p50 ms | p95 ms | p99 ms | Worst ms | Intervals >=25 ms |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| C8 | on | — | — | — | — | — | froze at ~183 s |
| C9 | off | 59.73 | 16.59 | 18.59 | 19.76 | 44.09 | 5 |
| C10 | on | 59.78 | 16.63 | 18.85 | 20.01 | 28.19 | 4 |

The two valid runs measure equal: the 0.05 FPS means sit inside the run-to-run
combat variation, and the p95/p99 tails are marginally worse with reuse on.
The walker's `_platform_memmove` share never was on the frame-time critical
path, so the change bought nothing measurable — like the FIFO-wake and
byte-permutation trials, it was removed from the toolkit and the patch; the
plain keep-8 arena pool (and its autorelease fix) stays. C9, whose option-off
paths are exactly what the removal restores, is the cleanest run recorded so
far: higher mean than C6 (59.73 vs 59.47 over the same window) with five
intervals >=25 ms against C6's forty-one.

C8 froze mid-battle (see the freeze table below — the same signature three
other binaries produced, so it does not convict this change); its pre-freeze
guest flip-request rate over 120–183 s matched C6 (50.97 vs 50.88 requests/s),
so the reuse path did not visibly change the battle up to the freeze.

Two earlier C10 attempts were invalid before they produced anything: the Mac
slept mid-run both times (540 s requested, then ~105 and ~184 minutes of
wall). Darwin's `CLOCK_MONOTONIC` counts sleep, so the guest's pad schedule
fired on the attract screen, the ftrace window opened and closed in seconds,
and the runs never entered the chapter. A run whose wall stretched past its
requested seconds slept; discard it. `tools/probe.sh` now stamps
`[probe] ended <UTC>` into every log so this is visible without the file
mtimes.

## The mid-battle freeze confound

A chapter 1 probe can freeze mid-battle: presents stop, a WWS job module
(`img=1`, `spu_0000_at_00FB6900`) spins on a `GETLLAR` line that reads all
zeros (`ea=0x1BC02F80`, the wait at LS `0x1C490` — a count the PPU must raise
— or `ea=0x1038ED80` at `0x1A2DC`), and the policy module's repeat watchdog
halts it (`[spu-dma] img=980001 ... 256 identical transfers`). A frozen run
is not a measurement.

Three probe logs carry the signature, from three different binaries spanning
this port's recent changes (before worker QoS, before stage reuse):

| Run | Binary (SHA-256 prefix) | Froze at | Log |
| --- | --- | ---: | --- |
| `ch1rs2` | `8b63f1da159b` | ~207 s | `cache/probe/ch1rs2.log` |
| `codex_vmx60_b1` | `a76c814d5410` | ~784 s, after a `global_base.wad` audio load | `cache/probe/codex_vmx60_b1.log` |
| `codex_vmx60_c8` | `12096c563518` | ~183 s | `cache/probe/codex_vmx60_c8.log` |

The freeze predates the QoS, FIFO-poll and stage-reuse changes; roughly three
of the chapter 1 probes froze. A hung run must be discarded and repeated, and
A/B comparisons must say which runs froze. The `codex_vmx60_b1` freeze is the
"disturbance" that disqualified the older A1/B1 runs above.

Found and fixed on 2026-12-02. The line at `0x1038ED80` is the Havok task's
job-buffer slot bitmap; at `0x1A2DC` a task with no free slot sends the PPU
refill thread one request and then only waits. When other tasks took that
refill first, it waited on an empty bitmap for good, the completion the main
thread waited for was never posted, and every other task went idle (the
all-zero work semaphore at `0x1BC02F80`). `tools/spu_patches.py` makes the
task ask again; [ROADMAP.md](../ROADMAP.md) has the evidence. Fort-battle
probes froze in 2 of 20 runs before it and in none of 72 after (42 with the
first version, 30 with the checked one), so runs from before the fix still
need the check above; runs after it may still be checked the same way, since
a much rarer freeze is not ruled out.

The fix is not free. In 300–510 s of the fort battle the checked version
(2026-12-03) measured 59.23, 59.24 and 59.47 fps against 59.69, 59.94 and
59.78 with `HS_SLOT_REREQ=0`, and each run with it showed one burst of about
a second of 60–490 ms frames; the first, unchecked version cost about 0.7 fps.
Compare runs only with the same `HS_SLOT_REREQ` setting, and count a run
without the fix only if it did not freeze.

## Repeating the protocol

Build only with `tools/build.sh`, with two build jobs. Keep one game, probe or
build active at a time. Restore a copy of the same benchmark save while
holding `cache/game.lock`; preserve the player's save separately. Never
unlink the lock file. Launch through `tools/probe.sh`.

Use a 540 s run, `PROBE_SNAP=0`, `PS3_VERBOSE=0`, `GCM_FLIPCOUNT=1`,
`PS3_FRAMEGEN=off`, `PS3RECOMP_METAL_FRAME_DUMP_EVERY=28000`,
`PS3_FTRACE=300:120:<absolute trace path>` and `PS3_FTRACE_CAP=4000000`.
The dump interval places the first automatic readback after the measurement
window even at 60 FPS. For the longer 300–510 s window, use
`PS3_FTRACE=300:210:<path>` and a dump interval of 32000. Request one
post-window image explicitly; if no image was captured, scene validation is
missing (as in C4). Confirm the actual scene with a capture after the
window; never attach a debugger during measurement.

```text
PAD_SCRIPT=34:0x4000,35:0x0,38:0x4000,39:0x0,46:0x4000,47:0x0,62:0x4000,63:0x0,80:0x4000,81:0x0,98:0x4000,99:0x0,116:0x4000,117:0x0
```

Record the executable SHA-256, explicit settings, preserved save seed and
screenshot. Parse the complete trace with `tools/frametimes.py <trace>
--target-fps 59.94 --worst 10 --stall-ms 25`. Guest flip request rates alone do not establish
rendered FPS. Overlapping CPU/GPU wait spans alone do not establish why a
stall occurred. Saves, binaries, logs and frame dumps remain local ignored
artifacts; no game data belongs in git.

## macOS scheduling experiment

`PS3RECOMP_WORKER_QOS=0` preserves the existing policy. This port now
defaults to mode 2; the toolkit remains opt-in.
`1` requests user-initiated QoS and `2` requests user-interactive QoS on the
main guest PPU, guest PPU threads, async SPU tasks/pool workers and compatible
Win32 worker entries. Low-priority compatible workers retain utility or
background QoS. No real-time scheduling or core affinity is requested.

Darwin permanently opts a thread out of QoS after `pthread_setschedparam`,
even when setting its existing scheduling parameters. The experimental
compatibility path avoids that call; requested QoS was verified on real
POSIX and suspended/resumed compatibility threads. This establishes policy
application, not an FPS improvement. Compare enabled and disabled modes with
the same executable and protocol when evaluating further scheduling changes.

## Diagnostic runs

`PS3_SHADER_TIMING=1` records new shader/function/pipeline creation costs.
`RSX_WALKER_PROF` enables the existing in-process SIGPROF sampler. C7r uses
its trigger after 430 s for 75 s; late FPS from that run is diagnostic only.
A clean run without this profiler is required after a proposed fix. C7 was
stopped after 218 s when an external compilation appeared; it supplied no
valid measurement or walker profile.
