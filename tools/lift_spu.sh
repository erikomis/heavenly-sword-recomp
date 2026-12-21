#!/bin/zsh
# Lift the SPU images embedded in the Heavenly Sword EBOOT and register them for
# the SPURS/workload dispatch (port/spu/spu_workloads.c).
#
#   tools/lift_spu.sh
#
# The images are the SPU ELFs extract_spu_images.py writes to
# analysis/BCUS98132/spu/ (rebuild.sh spu). Their file bytes are what the
# runtime fingerprints at dispatch time, so the content fingerprints match.
#
#   spu_0000  Havok physics, collide (hkspurs, physics_collide_spu_ps3)
#   spu_0001  FMOD Ex SPU mixer (fmodex_spu.elf)
#   spu_0002  Havok physics, integrate (hkspursintegrate_spu_gcc_release)
#
# The title's other SPU code is the WWS Job Manager's: its policy module
# (tools/lift_pm.py) and the job modules it streams into LS 0x4000, twelve of
# them linked into the EBOOT with 0xC0DEC0DE headers (tools/lift_jobmods.sh).
#
# Images whose executable segment carries a data tail get --code-end (end of
# the last real function), set in SPU_CODE_END below when one is found.
#
# Output: port/spu/<image>/spu_recomp.{c,h} + port/spu/spu_workloads.c. Never
# commit these: they are derived from game code.
set -e
here=${0:A:h}
source "$here/env.sh"

SPU="$HS_ROOT/port/spu"
IMG="$HS_ANALYSIS/spu"
KIT="$PS3RECOMP_DIR/tools"

typeset -A SPU_CODE_END
# SPU_CODE_END[spu_00NN]=0x....

# Extra lifter options per image.
#   spu_0001  FMOD Ex's mixer is lifted plainly. The Afro Samurai port (also
#             FMOD Ex) needed --return-entries --merge-chunks for its plugin
#             overlays; here they made the mixer recurse on itself at 0x1C440
#             (return to 0x1C458) until the lifted-call depth guard halted the
#             SPU at boot, and FMOD then held its mutex for good -- the main
#             thread blocked in sys_mutex_lock on the game-data restore
#             screen. HS_SPU1_EXTRA="--return-entries --merge-chunks" brings
#             the Afro options back for comparison.
typeset -A SPU_EXTRA
SPU_EXTRA[spu_0001]="${HS_SPU1_EXTRA:-}"

mkdir -p "$SPU"
for elf in "$IMG"/spu_*.elf; do
    stem=${elf:t:r}
    [[ -n "${ONLY_SPU:-}" && "${stem%%_at_*}" != "$ONLY_SPU" ]] && continue
    ce=${SPU_CODE_END[${stem%%_at_*}]}
    cmd=("$PY" "$KIT/spu_lifter.py" "$elf" --auto-functions "$elf"
         --symbol-prefix "${stem}_" -o "$SPU/$stem"
         --source-name spu_recomp.c --header-name spu_recomp.h)
    [[ -n "$ce" ]] && cmd+=(--code-end "$ce")
    extra=${SPU_EXTRA[${stem%%_at_*}]}
    [[ -n "$extra" ]] && cmd+=(${=extra})
    # Routines named only in tables of function pointers (Havok's virtual
    # methods): without an entry each call ran in the interpreter, and so did
    # the caller after it returned (tools/spu_pointer_entries.py).
    # HS_SPU_POINTER_ENTRIES=0 lifts without them.
    if [ "${HS_SPU_POINTER_ENTRIES:-1}" != 0 ]; then
        ptr=$("$PY" -I "$here/spu_pointer_entries.py" "$elf")
        [[ -n "$ptr" ]] && cmd+=(--extra-funcs "$ptr")
    fi
    echo "[lift_spu] ${stem}${ce:+ (code-end $ce)}"
    # Keep guest SPU registers in C locals and defer float range checks on
    # spu_0001 (FMOD Ex mixer, ~13% of all CPU on Android) and spu_0002 (Havok
    # integrate). spu_0000 stays plain so tools/spu_patches.py's slot_rereq
    # pattern matches verbatim. HS_SPU_IMG_PROMOTE=0 lifts plainly.
    local_env=()
    if [ "${HS_SPU_IMG_PROMOTE:-1}" != 0 ] && [[ "${stem%%_at_*}" != "spu_0000" ]]; then
        local_env=(SPU_LIFT_PROMOTE_REGS=1 SPU_LIFT_DEFER_FLOAT=1)
    fi
    env "${local_env[@]}" "${cmd[@]}" > "$HS_ROOT/cache/lift_spu_${stem}.log" 2>&1 || {
        echo "  FAILED, see cache/lift_spu_${stem}.log" >&2; exit 1; }
done

# Fixes to the lifted code (tools/spu_patches.py): each one checks that the
# block it replaces is there exactly once, so a lifter change stops here
# instead of building without it.
"$PY" -I "$here/spu_patches.py" "$SPU" ||
    { echo "  tools/spu_patches.py failed (see above)" >&2; exit 1; }

"$PY" "$KIT/build_spu_workloads.py" --images "$IMG" \
    --lifted "$SPU" --out "$SPU/spu_workloads.c" --constructor --skip-lift
