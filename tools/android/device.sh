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
# Tablet priority tiers (/Users/Shared/r1android/device-priority.txt, set by
# the owner): lines "<tier> <tag regex>...", the tag being the first word of a
# port's want/owner line; lower tier goes first, unlisted is 9.
prio_tier() {   # <tag> -> its tier
    awk -v t="$1" '$1 ~ /^[0-9]+$/ { for (i = 2; i <= NF; i++) if (t ~ ("^" $i "$")) { print $1; found = 1; exit } }
                   END { if (!found) print 9 }' /Users/Shared/r1android/device-priority.txt 2>/dev/null || print 9
}
prio_better_waiting() {   # <tag>: true while a want under 6 min old has a better tier
    local my=$(prio_tier "$1") f tag mt now=$(date +%s)
    for f in /Users/Shared/r1android/device-${HS_ANDROID_SERIAL:-*}*want*(N.); do
        mt=$(stat -f %m "$f" 2>/dev/null) || continue
        (( now - mt < 360 )) || continue
        tag=$(awk '{ print $1; exit }' "$f")
        [ -n "$tag" ] && (( $(prio_tier "$tag") < my )) && return 0
    done
    return 1
}

# Replace a want file by rename (never writing through an existing name, so a
# symlink or a file put there is replaced, not followed).
hs_write_want() {   # <file> <line>
    [ -d "$1" ] && return 1
    local t; t=$(mktemp "${1:h}/.want.XXXXXX") || return 1
    print -r -- "$2" > "$t" && chmod 644 "$t" && mv -f "$t" "$1" || rm -f "$t"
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
    # Battery gate (2026-12-22: back-to-back runs from several ports drained
    # the tablet on its charger until it shut down, and every run queued
    # meanwhile failed). Below HS_BATTERY_MIN % (default 25) wait for it to
    # charge before queueing for the tablet at all.
    local lvl
    while lvl=$(adb -s $serial shell dumpsys battery 2>/dev/null | awk '/^ *level:/ {print $2; exit}' | tr -d '\r') &&
          [[ $lvl == <-> ]] && (( lvl < ${HS_BATTERY_MIN:-25} )); do
        (( waited >= max )) && { print -u2 "device: battery at ${lvl}% for ${max} s"; return 1; }
        (( waited % 300 == 0 )) && print -u2 "device: battery at ${lvl}%, waiting for ${HS_BATTERY_MIN:-25}%"
        sleep 60; (( waited += 60 ))
    done
    # Thermal gate before a measured run (2026-12-24, R1's findings): warm
    # after back-to-back holds (battery 39-42 C, charging), the tablet caps
    # its big cores, cpu2-4 at 2.61 or 2.32 of 3.01 GHz, with ThermalStatus
    # still 0 and cpu7 often uncapped; R1's frame rate followed the cap
    # (28-29 fps at 3.0 GHz, 24-27 capped), so runs under different caps are
    # not comparable. Wait, without the lock, until no cpu is capped
    # (scaling_max_freq == cpuinfo_max_freq on all of them), the battery is
    # under 37.0 C and the hottest CPU sensor under 55 C; give up after
    # 40 min and run anyway (logged). HS_THERMAL_GATE=0 skips it.
    if [[ $what == probe* ]] && [ "${HS_THERMAL_GATE:-1}" != 0 ]; then
        local tg0=$SECONDS bt caps ct
        while :; do
            bt=$(adb -s $serial shell dumpsys battery 2>/dev/null | awk '/^ *temperature:/ {print $2; exit}' | tr -d '\r')
            caps=$(adb -s $serial shell 'for c in /sys/devices/system/cpu/cpu[0-9]*; do m=$(cat $c/cpufreq/scaling_max_freq); x=$(cat $c/cpufreq/cpuinfo_max_freq); [ "$m" = "$x" ] || echo -n "${c##*/}:$m "; done; echo ok' 2>/dev/null | tr -d '\r')
            ct=$(adb -s $serial shell dumpsys thermalservice 2>/dev/null | sed -n '/Current temperatures from HAL/,/Current cooling devices/p' |
                 awk '/mName=CPU/ { v=$0; sub(/.*mValue=/, "", v); sub(/,.*/, "", v); if (m == "" || v+0 > m) m = v+0 } END { print int(m) }')
            if [[ $bt == <-> ]] && (( bt < 370 )) && [ "$caps" = ok ] && [[ $ct == <-> ]] && (( ct < 55 )); then
                print -u2 "device: thermal ok (battery ${bt}, cpu ${ct} C, no cpu capped)"; break
            fi
            (( SECONDS - tg0 >= 2400 )) && { print -u2 "device: thermal gate gave up after 40 min (battery ${bt:-?}, cpu ${ct:-?} C, caps ${caps:-?})"; break; }
            (( (SECONDS - tg0) % 300 < 60 )) && print -u2 "device: thermal wait (battery ${bt:-?}, cpu ${ct:-?} C, caps ${caps:-?})"
            sleep 60
        done
    fi
    HS_DEVICE_LOCK=/Users/Shared/r1android/device-$serial.lock
    mkdir -p /Users/Shared/r1android 2>/dev/null
    # The lock, queue and tier files live there: use it only as a real
    # directory this account owns and nobody else can write to.
    local sd=/Users/Shared/r1android sdo sdp
    [[ -d $sd && ! -L $sd ]] && sdo=$(stat -f %Su $sd) && sdp=$(stat -f %Lp $sd) &&
        [ "$sdo" = "$(id -un)" ] && (( (8#$sdp & 8#022) == 0 )) ||
        { print -u2 "device: $sd is not a private directory of $(id -un); not using it"; return 1; }
    # The queue between ports: a waiting port keeps <lock>.want fresh with its
    # owner line, and a port about to take the lock first waits while another
    # port's .want is under 6 min old (and its pid alive). Back-to-back runs
    # from one port then leave the tablet to the port queued behind them.
    # The shared queue file is <lock>.want (device-<serial>.lock.want, what
    # the other ports write and read). This script used to write and read
    # device-<serial>.want instead, so it never saw another port waiting and
    # took the tablet back-to-back over them. Both are honoured; ours is
    # written to the shared name.
    local want=$HS_DEVICE_LOCK.want old_want=${HS_DEVICE_LOCK%.lock}.want me_tag="heavenly-sword $what pid $$ "
    # declared once, outside the loop: zsh prints a variable that "local"
    # meets again with a value, which flooded the waiters' logs
    local free_for=0 wf wline wpid wage queued age my_tier=9 prio=0
    # Tiers set by the owner (/Users/Shared/r1android/device-priority.txt,
    # 2026-12-23): the games closest to a steady 30 fps get the tablet first.
    # Never take it while a fresh want of a better tier exists, even with the
    # lock free; a want of a worse tier is not deferred to.
    # The tier list is read as data only: /Users/Shared is writable by every
    # account on the Mac, so nothing from it is ever sourced or run here.
    [ -f /Users/Shared/r1android/device-priority.txt ] && prio=1 && my_tier=$(prio_tier heavenly-sword)
    while true; do
        if (( prio )) && prio_better_waiting heavenly-sword; then
            hs_write_want "$want" "$me_tag$(date '+%Y-%m-%d %H:%M:%S')"
            (( waited >= max )) && { print -u2 "device: a better-tier port waited for ${max} s"; return 1; }
            (( waited % 300 == 0 )) && print -u2 "device: a better-tier port is waiting for the tablet; deferring"
            sleep 10; (( waited += 10 )); free_for=0; continue
        fi
        queued=""
        for wf in "$want" "$old_want"; do
            wline=$(cat "$wf" 2>/dev/null)
            [ -n "$wline" ] && [[ $wline != *"pid $$ "* ]] || continue
            wpid=$(print -r -- "$wline" | grep -o 'pid [0-9]*' | tail -1 | cut -d' ' -f2)
            wage=$(( $(date +%s) - $(stat -f %m "$wf" 2>/dev/null || echo 0) ))
            (( prio )) && (( $(prio_tier "${wline%% *}") > my_tier )) && continue   # a worse tier
            if (( wage < 360 )) && [[ $wpid == <-> ]] && kill -0 $wpid 2>/dev/null; then
                queued=$wline; break
            fi
        done
        # Livelock guard (the rule the ports agreed on 2026-12-22, after ~3 h
        # with the lock free and every port deferring to another's fresh
        # .want): if the lock has been absent for 120 s in a row while this
        # script defers, everyone is deferring, so stop deferring and take it
        # (mkdir is atomic; a real next waiter takes a free lock in seconds).
        if [ -n "$queued" ]; then
            if [ -d "$HS_DEVICE_LOCK" ]; then free_for=0; else (( free_for += 5 )); fi
            if (( free_for < 120 )); then
                (( waited >= max )) && { print -u2 "device: queued behind ${max} s: $queued"; return 1; }
                (( waited == 0 )) && print -u2 "device: another port is queued first: $queued"
                sleep 5; (( waited += 5 )); continue
            fi
            print -u2 "device: the lock has been free for ${free_for} s with everyone deferring; taking it"
        fi
        mkdir "$HS_DEVICE_LOCK" 2>/dev/null && break
        hs_write_want "$want" "$me_tag$(date '+%Y-%m-%d %H:%M:%S')"
        owner=$(cat "$HS_DEVICE_LOCK/owner" 2>/dev/null)
        pid=$(print -r -- "$owner" | grep -o 'pid [0-9]*' | tail -1 | cut -d' ' -f2)
        # Stale only when its pid is gone AND the owner file is over 15 min
        # old, the rule the ports sharing this tablet agreed on: a holder that
        # is releasing, or has just taken it, is never broken.
        age=$(( $(date +%s) - $(stat -f %m "$HS_DEVICE_LOCK/owner" 2>/dev/null || date +%s) ))
        if [[ $pid == <-> ]] && ! kill -0 $pid 2>/dev/null && (( age > 900 )); then
            print -u2 "device: $HS_DEVICE_LOCK ($owner) is stale: taken over"
            rm -f "$HS_DEVICE_LOCK/owner"; rmdir "$HS_DEVICE_LOCK" 2>/dev/null; continue
        fi
        (( waited >= max )) && { print -u2 "device: held for ${max} s by: $owner"; return 1; }
        (( waited == 0 )) && print -u2 "device: waiting for the tablet, in use by: $owner"
        sleep 5; (( waited += 5 ))
    done
    grep -qF "pid $$ " "$want" 2>/dev/null && rm -f "$want"
    grep -qF "pid $$ " "$old_want" 2>/dev/null && rm -f "$old_want"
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
