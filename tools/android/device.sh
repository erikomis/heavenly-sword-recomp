#!/bin/zsh
# Sourced by the Android scripts: which device, and the lock the ports that
# share one tablet take before using it (the GTA2 port's device_lock, same
# directory and owner format). A test run, an install or a copy holds it; a
# stale lock (its pid gone) is taken over.
#
#   HS_ANDROID_SERIAL   the device (default: the only one adb lists)
#   HS_DEVICE_LOCK_WAIT seconds to wait for another port's lock (default 600)
hs_adb_serial() {
    [ -n "$HS_ANDROID_SERIAL" ] && { print -r -- $HS_ANDROID_SERIAL; return; }
    local s=(${(f)"$(adb devices 2>/dev/null | awk 'NR>1 && $2=="device" {print $1}')"})
    (( ${#s} == 1 )) && print -r -- $s[1]
}
hs_device_lock() {   # <what>
    local what=$1 max=${HS_DEVICE_LOCK_WAIT:-600} waited=0 owner pid
    # A script started by one that holds the lock (HS_DEVICE_LOCK_HELD) runs
    # under it: no second wait for itself.
    if [ -n "$HS_DEVICE_LOCK_HELD" ]; then
        export HS_ANDROID_SERIAL=${HS_ANDROID_SERIAL:-$(hs_adb_serial)} ANDROID_SERIAL=${HS_ANDROID_SERIAL:-$(hs_adb_serial)}
        # Reached through exec (install.sh -> push_data.sh) it is the same pid:
        # the caller's own hs_device_unlock trap releases it at the end.
        return 0
    fi
    local serial=$(hs_adb_serial)
    [ -n "$serial" ] || { print -u2 "device: no single device on adb (USB debugging on, this Mac allowed; HS_ANDROID_SERIAL=... for several)"; return 1; }
    export HS_ANDROID_SERIAL=$serial ANDROID_SERIAL=$serial
    HS_DEVICE_LOCK=/Users/Shared/r1android/device-$serial.lock
    mkdir -p /Users/Shared/r1android 2>/dev/null
    # The queue between ports: a waiting port keeps <lock>.want fresh with its
    # owner line, and a port about to take the lock first waits while another
    # port's .want is under 6 min old (and its pid alive). Back-to-back runs
    # from one port then leave the tablet to the port queued behind them.
    local want=${HS_DEVICE_LOCK%.lock}.want me_tag="heavenly-sword $what pid $$ "
    while true; do
        local wline=$(cat "$want" 2>/dev/null) wpid wage
        if [ -n "$wline" ] && [[ $wline != *"pid $$ "* ]]; then
            wpid=$(print -r -- "$wline" | grep -o 'pid [0-9]*' | tail -1 | cut -d' ' -f2)
            wage=$(( $(date +%s) - $(stat -f %m "$want" 2>/dev/null || echo 0) ))
            if (( wage < 360 )) && [[ $wpid == <-> ]] && kill -0 $wpid 2>/dev/null; then
                (( waited >= max )) && { print -u2 "device: queued behind ${max} s: $wline"; return 1; }
                (( waited == 0 )) && print -u2 "device: another port is queued first: $wline"
                sleep 5; (( waited += 5 )); continue
            fi
        fi
        mkdir "$HS_DEVICE_LOCK" 2>/dev/null && break
        [[ -L $want ]] || print -r -- "$me_tag$(date '+%Y-%m-%d %H:%M:%S')" > "$want"
        owner=$(cat "$HS_DEVICE_LOCK/owner" 2>/dev/null)
        pid=$(print -r -- "$owner" | grep -o 'pid [0-9]*' | tail -1 | cut -d' ' -f2)
        # Stale only when its pid is gone AND the owner file is over 15 min
        # old, the rule the ports sharing this tablet agreed on: a holder that
        # is releasing, or has just taken it, is never broken.
        local age=$(( $(date +%s) - $(stat -f %m "$HS_DEVICE_LOCK/owner" 2>/dev/null || date +%s) ))
        if [[ $pid == <-> ]] && ! kill -0 $pid 2>/dev/null && (( age > 900 )); then
            print -u2 "device: $HS_DEVICE_LOCK ($owner) is stale: taken over"
            rm -f "$HS_DEVICE_LOCK/owner"; rmdir "$HS_DEVICE_LOCK" 2>/dev/null; continue
        fi
        (( waited >= max )) && { print -u2 "device: held for ${max} s by: $owner"; return 1; }
        (( waited == 0 )) && print -u2 "device: waiting for the tablet, in use by: $owner"
        sleep 5; (( waited += 5 ))
    done
    grep -qF "pid $$ " "$want" 2>/dev/null && rm -f "$want"
    HS_DEVICE_LOCK_OWNER="heavenly-sword $what pid $$"
    print -r -- "$HS_DEVICE_LOCK_OWNER $(date '+%Y-%m-%d %H:%M:%S')" > "$HS_DEVICE_LOCK/owner"
    # Twice a take was undone seconds later: the port that had just let go
    # was still releasing (rm owner; rmdir) and removed this fresh lock, and a
    # third port then launched over the run. Settle, then check it is ours.
    sleep 10
    if ! grep -qF "pid $$ " "$HS_DEVICE_LOCK/owner" 2>/dev/null; then
        print -u2 "device: the lock was taken from under this take; waiting again"
        (( waited += 10 ))
        hs_device_lock "$what"; return
    fi
    export HS_DEVICE_LOCK_HELD=1 HS_DEVICE_LOCK
    # Keep the owner file fresh, and say so loudly if the lock is gone while
    # held (another port's release racing this take removed it once, and a
    # second port then ran over a probe).
    local me=$$ L=$HS_DEVICE_LOCK O=$HS_DEVICE_LOCK_OWNER
    ( while kill -0 $me 2>/dev/null; do
          sleep 20
          kill -0 $me 2>/dev/null || break
          if [ -d "$L" ]; then
              grep -qF "pid $me " "$L/owner" 2>/dev/null && print -r -- "$O $(date '+%Y-%m-%d %H:%M:%S')" > "$L/owner"
          elif mkdir "$L" 2>/dev/null; then
              print -r -- "$O $(date '+%Y-%m-%d %H:%M:%S')" > "$L/owner"
              print -u2 "device: WARNING: the tablet lock vanished while held; taken back"
          else
              print -u2 "device: WARNING: the tablet lock was lost to: $(cat "$L/owner" 2>/dev/null)"
          fi
      done ) &!
    HS_DEVICE_LOCK_KEEPER=$!
    # No trap here: in zsh an EXIT trap set inside a function fires when the
    # function returns, which released the lock the moment it was taken and
    # let the other ports run over this one's tests. Each script sets
    #     trap hs_device_unlock EXIT; trap 'hs_device_unlock; exit 130' INT TERM
    # at its top level right after this call.
}
# Release: only a lock whose owner file still names this process.
hs_device_unlock() {
    [ -n "$HS_DEVICE_LOCK_KEEPER" ] && kill $HS_DEVICE_LOCK_KEEPER 2>/dev/null
    if [ -n "$HS_DEVICE_LOCK" ] && grep -qF "pid $$ " "$HS_DEVICE_LOCK/owner" 2>/dev/null; then
        rm -f "$HS_DEVICE_LOCK/owner"; rmdir "$HS_DEVICE_LOCK" 2>/dev/null
    fi
}
