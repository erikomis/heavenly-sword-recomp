#!/usr/bin/env python3
"""Inject env-gated spin-wait relax calls into WWS Job Manager wait loops.

    python3 tools/ppu_spin_wfe.py <lift_opt_dir>

Heavenly Sword's main PPU thread spends ~12 ms/frame (28% of its samples in
chapter 1 combat) spinning in func_00CAE0E8 and func_00CAE13C
executing PPU_FENCE(seq_cst) while polling the six 16-bit SPU worker progress
counters at (ctx->gpr[8] + 0x14 .. 0x1E).

On mobile ARM64 (Snapdragon 8s Gen 4), spinning the Prime X4 core at 3.2 GHz
heats the SoC to thermal throttling (~104 C) and steals L3 bandwidth from the
five SPURS job workers that are doing the actual work. Adding
`hs_ppu_spin_relax(ea)` on the retry back-edge lets Android arm the ARM64
exclusive monitor (`ldaxr`) on that cache line and sleep in `wfe` (~10 ns wake
when any SPU updates its counter, or <=100 us from the kernel event stream),
and lets Windows x86_64 emit `_mm_pause()`. Controlled at runtime by
HS_JOBWAIT_WFE=1 (default on Android/Windows; HS_JOBWAIT_WFE=0 disables).

Idempotent: only rewrites a chunk when its text actually changes,
so incremental builds compile nothing when already applied.
"""
from __future__ import annotations

import glob
import hashlib
import os
import sys

PATCHES = [
    (
        "func_00CAE0E8",
        "        if (((uint64_t)((uint32_t)ctx->gpr[4]) > (uint64_t)((uint32_t)ctx->gpr[11]))) goto loc_00CAE0E8;",
        "        if (((uint64_t)((uint32_t)ctx->gpr[4]) > (uint64_t)((uint32_t)ctx->gpr[11]))) { extern void hs_ppu_spin_relax(uint32_t ea); hs_ppu_spin_relax((uint32_t)ctx->gpr[8] + 0x14u); goto loc_00CAE0E8; }",
    ),
    (
        "func_00CAE13C",
        "        ctx->gpr[10] = vm_read32(ctx->gpr[3] + 0x4);\n        goto loc_00CAE174;",
        "        ctx->gpr[10] = vm_read32(ctx->gpr[3] + 0x4);\n        { extern void hs_ppu_spin_relax(uint32_t ea); hs_ppu_spin_relax((uint32_t)ctx->gpr[10] + 0x14u); }\n        goto loc_00CAE174;",
    ),
]


def main() -> int:
    if len(sys.argv) < 2:
        print("usage: ppu_spin_wfe.py <lift_opt_dir>", file=sys.stderr)
        return 2
    # The chunk that holds the loops depends on how the lift was split (27 on
    # macOS, 10 on Windows), so look through all of them.
    paths = sorted(glob.glob(os.path.join(sys.argv[1], "ppu_recomp_*.cpp")))
    rc_found = {name: False for name, _, _ in PATCHES}
    for path in paths:
        patch_file(sys.argv[1], path, rc_found)
    for name, found in rc_found.items():
        if not found:
            print(f"[ppu_spin_wfe] {name}: pattern not found, skipped", file=sys.stderr)
    return 0


def patch_file(out_dir: str, path: str, found: dict) -> None:
    with open(path, encoding="utf-8", errors="surrogateescape", newline="") as f:
        text = f.read()
    changed = False
    for name, old, new in PATCHES:
        if new in text:
            found[name] = True
            continue
        if text.count(old) == 1:
            text = text.replace(old, new, 1)
            changed = found[name] = True
            print(f"[ppu_spin_wfe] {name}: applied in {os.path.basename(path)}")
        elif text.count(old) > 1:
            print(f"[ppu_spin_wfe] {name}: pattern count={text.count(old)}, skipped", file=sys.stderr)
    if changed:
        raw = text.encode("utf-8", "surrogateescape")
        digest = hashlib.sha256(raw).hexdigest()
        stamp = os.path.join(out_dir, ".ppu_spin_wfe.stamp")
        prev_digest, prev_mtime = "", None
        if os.path.exists(stamp):
            parts = open(stamp, encoding="utf-8").read().strip().split()
            if len(parts) == 2:
                prev_digest, prev_mtime = parts[0], float(parts[1])
        with open(path, "wb") as f:
            f.write(raw)
        if prev_digest == digest and prev_mtime is not None:
            os.utime(path, (prev_mtime, prev_mtime))
        else:
            st = os.stat(path)
            with open(stamp, "w", encoding="utf-8") as f:
                f.write(f"{digest} {st.st_mtime}\n")


if __name__ == "__main__":
    raise SystemExit(main())
