#!/bin/zsh
# Mount the Heavenly Sword disc image read-only at $HS_MOUNT if it is not
# mounted yet. The ISO is never written to.
set -e
source "${0:A:h}/env.sh"
if [ -d "$HS_MOUNT/PS3_GAME" ]; then exit 0; fi
iso=("$HS_ISO_DIR"/*.iso(N))
[ -f "$iso[1]" ] || { echo "ISO not found under $HS_ISO_DIR (check the game_iso symlink)" >&2; exit 1; }
hdiutil attach -readonly -nobrowse -noverify -mountpoint "$HS_MOUNT" "$iso[1]" >/dev/null
[ -d "$HS_MOUNT/PS3_GAME" ] || { echo "mount failed: $HS_MOUNT" >&2; exit 1; }
