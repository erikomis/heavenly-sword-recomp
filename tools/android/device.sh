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
        return 0
    fi
    local serial=$(hs_adb_serial)
    [ -n "$serial" ] || { print -u2 "device: no single device on adb (USB debugging on, this Mac allowed; HS_ANDROID_SERIAL=... for several)"; return 1; }
    export HS_ANDROID_SERIAL=$serial ANDROID_SERIAL=$serial
    HS_DEVICE_LOCK=/Users/Shared/r1android/device-$serial.lock
    mkdir -p /Users/Shared/r1android 2>/dev/null
    while ! mkdir "$HS_DEVICE_LOCK" 2>/dev/null; do
        owner=$(cat "$HS_DEVICE_LOCK/owner" 2>/dev/null)
        pid=${owner##* pid }
        if [[ $pid == <-> ]] && ! kill -0 $pid 2>/dev/null; then
            print -u2 "device: $HS_DEVICE_LOCK ($owner) is stale: taken over"
            rm -rf "$HS_DEVICE_LOCK"; continue
        fi
        (( waited >= max )) && { print -u2 "device: held for ${max} s by: $owner"; return 1; }
        (( waited == 0 )) && print -u2 "device: waiting for the tablet, in use by: $owner"
        sleep 5; (( waited += 5 ))
    done
    print -r -- "heavenly-sword $what $(date '+%Y-%m-%d %H:%M:%S') pid $$" > "$HS_DEVICE_LOCK/owner"
    export HS_DEVICE_LOCK_HELD=1
    trap 'rm -rf "$HS_DEVICE_LOCK"' EXIT INT TERM
}
