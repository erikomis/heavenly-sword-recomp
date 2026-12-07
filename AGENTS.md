# AGENTS.md — working rules for AI agents (and people) in this repository

A native macOS/arm64 port of **Heavenly Sword** (PS3, `BCUS98132`) built by
static recompilation on [ps3recomp](https://github.com/sp00nznet/ps3recomp)
v0.20.0. Not an emulator: the game's PowerPC and SPU code is translated to
C/C++ and compiled natively; graphics on Metal.

Read [README.md](README.md) for the full picture and
[ROADMAP.md](ROADMAP.md) for what is done and what is next. This file is
the operating manual: how to build, run, measure and debug here without
breaking the things that are already working.

## Ground rules

- **Nothing from the game, the firmware or Sony's keys is committed.** The
  disc, its decrypted EBOOT, the firmware tree and the SELF keys are all
  generated locally from the owner's own copy (`game_iso` link, `game/`,
  `analysis/`, `fw/`). Generated trees are gitignored on purpose.
- **`recompiled/`, `analysis/`, `port/spu/` and `cache/` are generated.**
  They are rebuilt by `tools/rebuild.sh` and `tools/rebuild.sh spu`;
  hand edits there (debug instrumentation included) are wiped by the next
  regeneration. Instrument them freely to answer a question, but never
  rely on those edits surviving, and never commit them. Debug hooks that
  must survive belong in the toolkit (env-gated) or in `port/`.
- **Commit style:** conventional messages (`fix(mem): ...`, `feat(port):
  ...`, `docs: ...`), hard-wrapped bodies that say WHY, and **no
  AI/Co-Authored-By lines**.
- The toolkit checkout is `../ps3recomp-hs` (a worktree on branch
  `hs/v0.20`, based on upstream `d81c393e`). Its whole diff against that
  base is carried as one file: `patches/ps3recomp-d81c393e-hs.patch`.
  After any toolkit change, re-run `tools/export_toolkit_patch.sh` and
  commit the patch together with the port-side change that needs it.
- Env-gated toolkit behaviours this title wants ON are defaulted in
  `port/main.cpp` `hs_defaults()` (e.g. `PS3_MEM_TRUTH`, `PS3_LANG=en`).
  Keep new switches env-gated in the toolkit and default them per-port
  there — other ports share upstream.

## Building

`tools/build.sh` is the one way to compile. It serialises builds behind a
lock and stops when disk or memory runs low: the lifted PPU chunks are
~20 MB of C++ each and uncontrolled parallel builds have kernel-panicked
this machine. Never call ninja/cmake directly. One build at a time; probe
runs hold no build lock but rebuilding under a running probe replaces the
binary under it (the old inode keeps running — fine, but the probe no
longer tests what you think it does).

From scratch: `tools/setup.sh`, link `game_iso` to the folder with the
ISO, `tools/rebuild.sh` (stage → decrypt → analyse → lift → spu → build),
`tools/run.sh` to play.

## Probing (headless test runs)

```
tools/probe.sh <label> <seconds> [VAR=value ...]
```

- Writes `cache/probe/<label>.log` and frame dumps to
  `cache/probe/<label>.ppm` (a frame every
  `PS3RECOMP_METAL_FRAME_DUMP_EVERY` presents). `PROBE_SNAP=<n>` **as an
  exported env var** (not an argument) copies a snapshot every n s to
  `<label>_t<n>.ppm`.
- Pad scripts: `PAD_SCRIPT="<sec>:<mask>,..."`.
  **Masks are hex and need the `0x` prefix** — `34:0x4000` is CROSS;
  `34:4000` is parsed decimal (0x0FA0) and the run never leaves the menu.
  CROSS 0x4000, START 0x0008, UP 0x0010, DOWN 0x0040. A working
  Start-New-Game script:
  `PAD_SCRIPT="34:0x4000,35:0x0,38:0x4000,39:0x0,46:0x4000,47:0x0"`;
  to go on into chapter 1, use `PAD_SCRIPT="$(tools/ch1_pad_script.py)"`
  (it pulses CROSS through the prologue's end, the menu and the chapter
  wheel; chapter 1 play is on screen by ~410 s, so measure after ~450 s).
- **Move the autosave aside before a New Game probe** — runs leave one in
  `rpcs3/dev_hdd0/home/00000001/savedata/BCUS98132-GAMEAUTOSAVE` and a
  present save skips part of the flow:
  `mv rpcs3/dev_hdd0/home/00000001/savedata/BCUS98132-GAMEAUTOSAVE cache/save_backup/`.
- Probes are muted (`PS3_AUDIO_MUTE=1`) and headless. Audio still runs.
- A probe writes `<label>.meta.json` beside its log: executable SHA-256,
  size and modification time, checkout revisions at launch, and a fixed list
  of diagnostic/input settings. Compare binary hashes before comparing runs;
  the checkout revision alone does not establish which sources built it.
  The metadata is prepared before launch and does not prove the run succeeded.
  `tools/probe.sh` now returns an early runner failure (including lock refusal)
  to the caller; stopping at the requested time limit still returns success.
- One probe at a time; they fight over the VFS and the saves tree.
  This includes windowed manual play: `tools/run.sh` keeps an OS lock in
  `cache/game.lock` across exec and refuses a second run. Leave the lock file
  in place; the OS releases the lock on exit, even after a crash. Launch
  through `tools/run.sh` so manual play and probes share this protection.
- For hitch measurements, disable frame dumps and use `PS3_FTRACE` plus
  `tools/frametimes.py <trace> --worst 10 --stall-ms 50`. Windowed frame
  dumps wait for the GPU; frequent readback can affect the timing measured.
  When images are needed, `PS3RECOMP_METAL_FRAME_DUMP_EVERY` sets the number
  of presents between dumps (default 120; positive values up to 1000000).
  Snapshot-copy intervals alone do not reduce GPU readback frequency.

## Reading a probe log

The logs are the evidence trail; nearly everything below prints by
default or behind a named env: boot memory (`[sys_memory]`), guest flip
counters with timestamps (`GCM_FLIPCOUNT=1`), SPURS
job-manager traces (`SPURS_PM_CLAIMLOG`, `SPURS_PM_PIPE`, and
`HS_PM_HDR=1` for the lifted policy module's joblist view), the
lifted-code null-page guard (`[null-write]`/`[null-read]` by guest
function), and the heap instrumentation (`HSALLOC`) that lives in the
generated PPU chunks (see below). A frame dump can be checked blind: mean
luminance and variance distinguish a black screen from a rendered scene.

`GCM_FLIPCOUNT` logs every request through flip 400, then only every tenth.
Use counter differences, not log-line counts (`tools/fliprate.py <log>
--start <seconds> --end <seconds>`). This measures guest flip requests;
`tools/frametimes.py` on a `PS3_FTRACE` capture measures present intervals.
Inspect the frame dumps for the measured window before calling it gameplay:
a loaded chapter WAD or intro FMV does not prove the battle is running, and
an animated menu can keep requesting flips at 60 Hz. Luminance alone cannot
identify the scene. In `ch1fps`, the 300 s and final dumps show the CHAPTER
SELECT menu, so the 300–1500 s rate is not a chapter 1 gameplay baseline
(its fixed-time presses fell in the prologue; see `tools/ch1_pad_script.py`).

## The established debugging pattern

Instrument the generated code with an env-gated, capped fprintf (look
for `HSDBG`, `HS_PM_HDR` blocks in `port/spu/hs_job_pm/` for the style),
rebuild, probe, read the evidence, then move anything load-bearing into the
toolkit behind an env knob — and regenerate the chunk you edited when you
are done (`tools/rebuild.sh lift`; `recompiled/` is not in git, so a
forgotten edit survives silently). The `[HSALLOC]` heap meter left in
`ppu_recomp_020/022.cpp` after the heap hunt ran on every allocation and
free, grew with the live blocks, and alone sank the chapter 1 fight from
~45 to ~5 fps after four minutes. A fresh lift reproduces every other chunk
byte for byte, so `diff` against one shows any leftover edit. The
previous sessions' findings are written as comments next to the code
they concern — read them before re-deriving anything; this toolkit has
already fought several of these battles for other ports (LBP, Resistance,
Afro Samurai) and the comments say what was tried and disproven.

## Where things stand

`ROADMAP.md` is the source of truth for done/now/later; keep it and both
READMEs (EN, pt-BR) in sync at each milestone. Fixes land with the
verification story in the commit message — what the probe showed before
and after.
