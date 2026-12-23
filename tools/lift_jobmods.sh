#!/bin/zsh
# Lift the WWS Job Manager job modules linked into the Heavenly Sword EBOOT.
#
#   tools/lift_jobmods.sh
#
# The WWS job manager's policy module (tools/lift_pm.py) streams each job's code
# into its job code buffer at LS 0x4000 and enters it there. The code is in the
# EBOOT: twelve modules with the 0xC0DEC0DE header (four `ila` words, entry
# offset at +0x10, image size at +0x14, load base 0x4000 at +0x28). With no lift
# they ran in the SPU interpreter on all five policy-module lanes, and chapter 1
# ran at about 5 frames a second.
#
# The toolkit's tools/lift_jobmods.py --engine-elf finds them in the EBOOT's
# loaded segments, lifts each once (bounded at its last reachable instruction)
# and registers every EA it sits at as a verified streamed region: a GET from
# that EA into the code buffer makes the lift resident once the bytes match.
# Routines a module reaches only through a table of function pointers in its
# data get an entry too (pointer_table_entries below, from the Resistance 3
# port's tools/extract_jobmods_elf.py, itself from the inFAMOUS 2 port);
# without one each call starts in the interpreter. HS_JOBMOD_POINTER_ENTRIES=0
# lifts without them.
#
# Output: port/spu/jobmods/jobmod_*/spu_recomp.{c,h}, jobmods_manifest.json and
# jobmods_register.c. Translated game code: regenerate it, never commit it.
# Re-run cmake afterwards (tools/build.sh does).
set -e
here=${0:A:h}
source "$here/env.sh"

dest="$HS_ROOT/port/spu/jobmods"
kit="$PS3RECOMP_DIR/tools"
[ -f "$kit/lift_jobmods.py" ] || { echo "no $kit/lift_jobmods.py" >&2; exit 1; }
[ -f "$HS_EBOOT" ] || { echo "no $HS_EBOOT: decrypt the EBOOT first (tools/rebuild.sh decrypt)" >&2; exit 1; }

# Guest registers in C locals inside each lifted function (spu_lifter.py
# promote_registers), stored back before every exit and call out, and the float
# results' range checks made once per run of statements, the run redone with
# the exact helpers when a lane fails (defer_float_checks). The chapter 1 cloth
# solver loop (jobmod_56273c8e9287 0x4268, a quarter of the job workers' time
# on the tablet), benchmarked alone on its own data with the same results:
# 73 ns a constraint, 53 with the registers in locals (and the NEON fcgt/frest),
# 34 with the checks deferred. HS_SPU_PROMOTE_REGS=0 / HS_SPU_DEFER_FLOAT=0
# lift without them.
export SPU_LIFT_PROMOTE_REGS="${HS_SPU_PROMOTE_REGS:-1}"
export SPU_LIFT_DEFER_FLOAT="${HS_SPU_DEFER_FLOAT:-1}"

extra=""
if [ "${HS_JOBMOD_POINTER_ENTRIES:-1}" != 0 ]; then
    extra=$("$PY" -I - "$HS_EBOOT" <<'PYEOF'
import struct, sys
MAGIC = b"\xC0\xDE\xC0\xDE"
d = open(sys.argv[1], "rb").read()

def pointer_table_entries(raw):
    # LS addresses of routines a module names only in a table of absolute
    # function pointers: a 4-aligned address inside the module whose previous
    # word ends or pads a routine (bi $r0, nop, lnop) and whose own word does
    # not. No instruction looks like such a word (it would be `stop`), and a
    # false hit only splits a lifted function in two.
    base = struct.unpack_from(">I", raw, 0x28)[0] or 0x4000
    words = struct.unpack_from(f">{len(raw) // 4}I", raw)
    filler = lambda w: w == 0x00200000 or (w >> 21) == 0x201
    out = set()
    for w in words[0x30 // 4:]:
        i = (w - base) // 4
        if (w % 4 == 0 and base + 0x34 <= w < base + len(words) * 4
                and (words[i - 1] == 0x35000000 or filler(words[i - 1]))
                and words[i] and not filler(words[i])):
            out.add(w)
    return out

entries, at = set(), d.find(MAGIC)
while at != -1:
    h = at - 0x20
    if h >= 0 and h % 16 == 0:
        ilas = struct.unpack_from(">4I", d, h)
        if all((w >> 24) in (0x42, 0x43) for w in ilas):
            size = struct.unpack_from(">I", d, h + 0x14)[0] - 32
            entries |= pointer_table_entries(d[h:h + size])
    at = d.find(MAGIC, at + 4)
print(",".join(f"0x{a:X}" for a in sorted(entries)))
PYEOF
)
fi

# Entries for one module only (the toolkit's LBP_JOBMOD_EXTRA_FUNCS_<sha12>).
#   b2bca4270516 (EBOOT 0x10065600)  a second code section, LS 0x10EE8 to
#       0x13C1C, called only from routines the job reaches indirectly
#       (0xC560, 0xC5D0): the computed code end stopped at 0xEDA4 and the
#       section ran in the interpreter, about 13 M instructions a second in the
#       chapter 1 fight (SPU_INTERP_STATS: entries 0x10EEC, 0x13C20).
export LBP_JOBMOD_EXTRA_FUNCS_b2bca4270516="${LBP_JOBMOD_EXTRA_FUNCS_b2bca4270516:-0x10EE8,0x10EEC,0x13C00,0x13C20}"

# --merge-chunks: each run of chunks from one call target to the next is one C
# function, its branches gotos. Without it every branch target was a function
# of its own, so a loop whose back edge crosses one (a `for` compiled as a jump
# to its test) stored its promoted registers to the context and tail-called on
# every turn. Every chunk is still registered for indirect entry.
# HS_JOBMOD_MERGE=0 lifts one function per chunk.
merge=()
[ "${HS_JOBMOD_MERGE:-1}" != 0 ] && merge=(--merge-chunks)
rm -rf "$dest"; mkdir -p "$dest"
LBP_JOBMOD_EXTRA_FUNCS="${LBP_JOBMOD_EXTRA_FUNCS:+$LBP_JOBMOD_EXTRA_FUNCS,}$extra" \
"$PY" "$kit/lift_jobmods.py" --engine-elf "$HS_EBOOT" --out "$dest" \
      --register "$dest/jobmods_register.c" --symbol-prefix hs "${merge[@]}"
echo "lifted job modules -> $dest (re-run cmake so they are picked up)"
