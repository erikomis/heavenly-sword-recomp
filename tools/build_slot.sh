#!/bin/zsh
# Sourced by tools/build.sh and tools/android/build.sh: the build slot that
# the ports sharing this Mac take around their compiles (one build at a time
# across ports; several parallel builds of ~20 MB lifted chunks have run the
# machine out of memory). A directory taken with an atomic mkdir, owner line
# "<project> <what> <date> pid <pid>" in slot.lock/owner, released on exit.
# Only this script's own lock is ever removed.
#
# A machine where /Users/Shared/r1sweep does not exist (a player's Mac, one
# port on it) has no slot: the step is skipped, never created there.
#
#   HS_BUILD_SLOT=0   skip it here too
HS_SLOT=/Users/Shared/r1sweep/slot.lock
hs_take_build_slot() {   # <what>; returns 1 (refuse) while another port holds it
    [ "${HS_BUILD_SLOT:-1}" = 0 ] && return 0
    # Only a real directory this account owns, writable by nobody else.
    local sd=${HS_SLOT:h} sdo sdp
    [[ -d $sd && ! -L $sd ]] || return 0
    sdo=$(stat -f %Su "$sd") && sdp=$(stat -f %Lp "$sd") &&
        [ "$sdo" = "$(id -un)" ] && (( (8#$sdp & 8#022) == 0 )) || return 0
    # A slot this port left behind (its build was killed): its pid is gone.
    local o; o=$(cat "$HS_SLOT/owner" 2>/dev/null)
    if [[ $o == HeavenlySword* && $o == *" pid "* ]] && ! kill -0 "${o##* pid }" 2>/dev/null; then
        rm -f "$HS_SLOT/owner"; rmdir "$HS_SLOT" 2>/dev/null
    fi
    if ! mkdir "$HS_SLOT" 2>/dev/null; then
        print -u2 "build slot held by: $(cat "$HS_SLOT/owner" 2>/dev/null)"
        return 1
    fi
    print -r -- "HeavenlySword $1 $(date) pid $$" > "$HS_SLOT/owner"
    HS_SLOT_MINE=1
}
hs_release_build_slot() {
    [ -n "$HS_SLOT_MINE" ] || return 0
    grep -qF "pid $$" "$HS_SLOT/owner" 2>/dev/null && { rm -f "$HS_SLOT/owner"; rmdir "$HS_SLOT" 2>/dev/null; }
    HS_SLOT_MINE=
}
