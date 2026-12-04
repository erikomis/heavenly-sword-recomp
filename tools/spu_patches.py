#!/usr/bin/env python3
"""Fixes applied to the lifted SPU sources after tools/lift_spu.sh writes them.

    python3 tools/spu_patches.py <port/spu dir>          apply (idempotent)
    python3 tools/spu_patches.py <port/spu dir> --check  report, change nothing

Each patch names the image directory, a block of the lifter's output that
must occur exactly once, and what replaces it. A block that is missing or
repeated stops the rebuild instead of shipping a binary without the fix (a
lifter change moved the code; look at it again). A patch already in place is
left alone, so running this twice is harmless.

The generated sources are never committed (they are derived from game code);
this file only carries the lifter's own text around the fix: addresses,
register numbers and the lifter's call shapes.
"""
from __future__ import annotations

import os
import sys

# ---------------------------------------------------------------------------
# spu_0000 (Havok collide): the job-buffer slot allocator at 0x1A2DC.
#
# It reserves a line whose word 0 holds the free slots (bits 0-14) and a
# refill lock (bit 31). With no free bit it sends ONE refill request to the
# PPU thread that tops the bitmap up (0x1A658: send_event through 0x24A50,
# code 10, then r18 = 1) and from then on only waits for the line to change
# (0x1A3B0). When that refill is taken by other tasks first, the requester
# wakes to an empty word with r18 already set and waits for good: the PPU
# refill thread sleeps on its queue with nothing pending, the main thread
# sleeps on the job manager's idle semaphore, and the battle freezes (two
# caught 2026-12-01, docs/performance.md). The fix asks again when the task
# wakes to a word that is exactly 0 -- no free slot and no refill under way
# -- and the toolkit's spurs_port_request_lost() says the request cannot
# still arrive: the refill queue (SPURS port 10) is empty, its thread sleeps
# in its receive, and the word in main memory still reads 0.
# HS_SLOT_REREQ=0 turns it off.
#
# The first version asked again on any such wake, at most every 2 ms per
# host thread. Most of those wakes come while the request is still queued or
# being served, so it sent many needless requests and cost the fort battle
# about 0.7 fps (2026-12-03: 59.75-59.92 off, 58.88-59.81 on) and some
# frames over 33 ms. The stuck task wakes only once after its refill is
# taken, so a timeout cannot replace the check: it has to decide on that
# wake.
# ---------------------------------------------------------------------------
SLOT_REREQ_OLD = """        ctx->gpr[2] = spu_shli(ctx->gpr[86], 2);
        if (ctx->gpr[18]._u32[0] == 0) { SPU_DIRECT(ctx, 0x1A658, spu_0000_at_00FB6900_spu_func_0001A658); }
        { SPU_DIRECT(ctx, 0x1A3B0, spu_0000_at_00FB6900_spu_func_0001A3B0); }
}"""

SLOT_REREQ_NEW = """        ctx->gpr[2] = spu_shli(ctx->gpr[86], 2);
        /* tools/spu_patches.py slot_rereq: a refill request whose slots other
         * tasks took is asked for again (HS_SLOT_REREQ=0: the lifted code as is). */
        { static int s_rr = -1;
          if (s_rr < 0) { const char* e = getenv("HS_SLOT_REREQ"); s_rr = !(e && e[0] == '0'); }
          if (s_rr && ctx->gpr[18]._u32[0] != 0 && spu_ls_read32(ctx, ctx->gpr[80]._u32[0]) == 0) {
              extern int spurs_port_request_lost(uint32_t port, uint32_t ea, uint32_t expect);
              if (spurs_port_request_lost(10u, ctx->gpr[81]._u32[0], 0u)) {   /* 0x1A658 sends on port 10 */
                  ctx->gpr[18]._u32[0] = 0;
                  static unsigned long s_n;
                  if (getenv("HS_SLOT_REREQ_LOG") && ++s_n <= 40)
                      fprintf(stderr, "[slot-rereq] #%lu line 0x%08X r86=0x%X\\n", s_n,
                              ctx->gpr[81]._u32[0], ctx->gpr[86]._u32[0]);
              } } }
        if (ctx->gpr[18]._u32[0] == 0) { SPU_DIRECT(ctx, 0x1A658, spu_0000_at_00FB6900_spu_func_0001A658); }
        { SPU_DIRECT(ctx, 0x1A3B0, spu_0000_at_00FB6900_spu_func_0001A3B0); }
}"""

# What the first version of the fix wrote (2026-12-02): a tree patched by it
# is moved to the current one instead of failing for a missing block.
SLOT_REREQ_V1 = """        ctx->gpr[2] = spu_shli(ctx->gpr[86], 2);
        /* tools/spu_patches.py slot_rereq: a refill request taken by other
         * tasks is asked for again (HS_SLOT_REREQ=0: the lifted code as is). */
        { static int s_rr = -1;
          if (s_rr < 0) { const char* e = getenv("HS_SLOT_REREQ"); s_rr = !(e && e[0] == '0'); }
          if (s_rr && ctx->gpr[18]._u32[0] != 0 && spu_ls_read32(ctx, ctx->gpr[80]._u32[0]) == 0) {
              static __thread uint64_t s_last; uint64_t now;
              __asm__ volatile("mrs %0, cntvct_el0" : "=r"(now));   /* 24 MHz */
              if (now - s_last > 48000u) {                           /* 2 ms */
                  s_last = now; ctx->gpr[18]._u32[0] = 0;
                  static unsigned long s_n;
                  if (getenv("HS_SLOT_REREQ_LOG") && ++s_n <= 40)
                      fprintf(stderr, "[slot-rereq] #%lu line 0x%08X r86=0x%X\\n", s_n,
                              ctx->gpr[81]._u32[0], ctx->gpr[86]._u32[0]);
              } } }
        if (ctx->gpr[18]._u32[0] == 0) { SPU_DIRECT(ctx, 0x1A658, spu_0000_at_00FB6900_spu_func_0001A658); }
        { SPU_DIRECT(ctx, 0x1A3B0, spu_0000_at_00FB6900_spu_func_0001A3B0); }
}"""

PATCHES = [
    # (name, image directory, file, old block, new block, earlier new blocks)
    ("slot_rereq", "spu_0000_at_00FB6900", "spu_recomp.c", SLOT_REREQ_OLD, SLOT_REREQ_NEW,
     (SLOT_REREQ_V1,)),
]


def apply(root: str, check: bool) -> int:
    bad = 0
    for name, image, fname, old, new, earlier in PATCHES:
        path = os.path.join(root, image, fname)
        if not os.path.exists(path):
            print(f"[spu_patches] {name}: {path} missing (lift that image first)", file=sys.stderr)
            bad += 1
            continue
        with open(path, encoding="utf-8") as f:
            text = f.read()
        if text.count(new) == 1:
            print(f"[spu_patches] {name}: already applied")
            continue
        n = text.count(old)
        if n == 0:                       # patched by an earlier version of the fix
            for prev in earlier:
                if text.count(prev) == 1:
                    old, n = prev, 1
                    break
        if n != 1:
            print(f"[spu_patches] {name}: the lifted block occurs {n} times in {path}, expected once;"
                  " the lifter's output changed, so look at the fix again", file=sys.stderr)
            bad += 1
            continue
        if check:
            print(f"[spu_patches] {name}: would apply")
            continue
        with open(path, "w", encoding="utf-8") as f:
            f.write(text.replace(old, new))
        print(f"[spu_patches] {name}: applied")
    return 1 if bad else 0


def main(argv: list[str]) -> int:
    args = [a for a in argv if not a.startswith("--")]
    if len(args) != 1:
        print(__doc__.strip().splitlines()[2].strip(), file=sys.stderr)
        return 2
    return apply(args[0], "--check" in argv)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
