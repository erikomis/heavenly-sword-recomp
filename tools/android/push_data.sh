#!/bin/zsh
# Copies the owner's own game into the Android app's internal storage over
# adb, streamed as tar straight from the mounted disc image (nothing is staged
# on the Mac's disk). Needs the debug APK installed (run-as). The PES 2013
# port's recipe.
#
#   tools/android/push_data.sh            everything
#   tools/android/push_data.sh disc       only the disc (PS3_GAME, ~19 GB)
#   parts: disc elf input saves flash     (any of them, in any order)
#
# Layout on the device: see port/hs_android.cpp.
export PATH=/opt/homebrew/bin:$PATH
here=${0:A:h}; source "$here/../env.sh"; source "$here/device.sh"
PKG=io.github.heavenlyswordrecomp
FLASH=${PS3_DEV_FLASH:-$HOME/Library/Application Support/rpcs3/dev_flash}
SAVES=${HS_SAVES:-$HS_ROOT/rpcs3/dev_hdd0/home/00000001/savedata}
DISC=${PS3_VFS_DISC:-$HS_MOUNT}
if (( $# )); then parts=("$@"); else parts=(disc elf input saves flash); fi

die() { print -u2 "push: $*"; exit 1; }
hs_device_lock "copy ${parts[*]}" || exit 2
trap hs_device_unlock EXIT; trap 'hs_device_unlock; exit 130' INT TERM
adb shell run-as $PKG true 2>/dev/null || die "$PKG is not installed as a debug APK (tools/android/package_apk.sh --install)"

on_dev() { adb shell run-as $PKG sh -c "'$1'"; }
# tar from a host directory into files/<dest> on the device
send() {
    local from=$1 dest=$2; shift 2
    echo "push: $from -> files/$dest"
    on_dev "mkdir -p files/$dest"
    python3 -I "$here/tar_stream.py" "$from" "$@" \
        | adb exec-in run-as $PKG sh -c "tar -xf - -C files/$dest" || die "copy of $from failed"
}

free_kb=$(adb shell df -k /data | awk 'NR==2{print $4}')
echo "push: device has $((free_kb / 1024 / 1024)) GB free in /data"

for p in $parts; do
    case $p in
    disc)
        if [ ! -d "$DISC/PS3_GAME" ]; then
            iso=("$HS_ISO_DIR"/*.iso(N) "$HS_ISO_DIR"/*/*.iso(N))
            [ -f "$iso[1]" ] || die "no disc: mount your Heavenly Sword image, or put it at game_iso/"
            mkdir -p "$HS_MOUNT"
            hdiutil attach -readonly -nobrowse -mountpoint "$HS_MOUNT" "$iso[1]" >/dev/null || die "mount failed"
            DISC=$HS_MOUNT
        fi
        need=$(du -sk "$DISC/PS3_GAME" | cut -f1)
        [ "$free_kb" -gt $((need + 2*1024*1024)) ] || \
            die "not enough space on the device: the disc needs $((need / 1024 / 1024 + 2)) GB, $((free_kb / 1024 / 1024)) GB free"
        send "$DISC" disc PS3_DISC.SFB PS3_GAME ;;
    elf)
        [ -f "$HS_EBOOT" ] || die "no decrypted EBOOT at $HS_EBOOT: install the game on the Mac first"
        send "${HS_EBOOT:h}" elf "${HS_EBOOT:t}"
        [ "${HS_EBOOT:t}" = EBOOT.elf ] || on_dev "mv files/elf/${HS_EBOOT:t} files/elf/EBOOT.elf" ;;
    input)
        send "$HS_ROOT/port" . input.toml ;;
    saves)
        [ -d "$SAVES" ] && send "$SAVES" rpcs3/dev_hdd0/home/00000001/savedata . \
            || echo "push: no saves at $SAVES, skipped" ;;
    flash)
        [ -d "$FLASH/sys" ] && send "$FLASH" dev_flash sys || echo "push: no dev_flash, skipped" ;;
    *) die "unknown part $p (disc elf input saves flash)" ;;
    esac
done
on_dev "du -sh files/* 2>/dev/null"
