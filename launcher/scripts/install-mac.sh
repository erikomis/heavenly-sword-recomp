#!/bin/zsh
# Install (or update) Heavenly Sword Launcher from the latest GitHub release,
# from a terminal:
#
#   curl -fsSL https://raw.githubusercontent.com/erikomis/heavenly-sword-recomp/main/launcher/scripts/install-mac.sh | zsh
#
# The app is signed ad hoc, not notarized by Apple (that needs a paid Apple
# Developer ID). A browser download marks the .dmg as "from the internet", and
# macOS then warns that it "could not verify" the app. A download made here
# with curl carries no such mark, so the app opens like any app built on the
# Mac itself. What makes it safe to trust is checked here instead:
#
#   - everything comes over HTTPS from this repository's GitHub release;
#   - the archive's SHA-256 must match the release's SHA256SUMS file;
#   - the app must pass codesign --verify --deep --strict and be arm64.
#
#   HS_APPS_DIR   where the app goes (default /Applications, or
#                 ~/Applications when /Applications is not writable)
#   HS_NO_OPEN=1  don't open it afterwards
set -eu
setopt pipefail
repo=erikomis/heavenly-sword-recomp
name="Heavenly Sword Launcher.app"
base=https://github.com/$repo/releases
fail() { print -u2 -r -- "ERROR: $*"; exit 1; }
say() { print -r -- "==> $*"; }

[ "$(uname -s)" = Darwin ] || fail "this installer is for macOS"
[ "$(uname -m)" = arm64 ] || fail "the app needs an Apple-silicon Mac (arm64)"

dest=${HS_APPS_DIR:-/Applications}
if [ -z "${HS_APPS_DIR:-}" ] && [ ! -w /Applications ]; then
    dest=$HOME/Applications
fi
mkdir -p "$dest" || fail "can't create $dest"

tmp=$(/usr/bin/mktemp -d "${TMPDIR:-/tmp}/hs-install.XXXXXX")
trap 'rm -rf "$tmp"' EXIT

# latest.json is what the app's own updater reads: the newest release's
# version and its .app.tar.gz.
say "finding the latest release"
/usr/bin/curl -fsSL --proto '=https' "$base/latest/download/latest.json" -o "$tmp/latest.json" ||
    fail "couldn't reach GitHub (check the internet connection)"
read -r version url < <(/usr/bin/python3 -I -c '
import json, sys
j = json.load(open(sys.argv[1]))
print(j["version"], j["platforms"]["darwin-aarch64"]["url"])' "$tmp/latest.json") ||
    fail "the release's latest.json is unreadable"
# The address is built here from a version of digits and dots, never taken
# from the file: latest.json's own url must be exactly that one.
[[ $version =~ '^[0-9]+\.[0-9]+\.[0-9]+$' ]] || fail "unexpected version in latest.json: $version"
tgz=heavenly-sword-recomp_${version}_aarch64.app.tar.gz
[ "$url" = "$base/download/v$version/$tgz" ] || fail "unexpected download address in latest.json: $url"
url=$base/download/v$version/$tgz

say "downloading v$version"
/usr/bin/curl -fL --proto '=https' --progress-bar "$url" -o "$tmp/$tgz" || fail "download failed: $url"
/usr/bin/curl -fsSL --proto '=https' "$base/download/v$version/SHA256SUMS-macos-arm64.txt" -o "$tmp/sums" ||
    fail "couldn't download the release's SHA256SUMS"
want=$(/usr/bin/awk -v f="$tgz" '$2 == f { print $1 }' "$tmp/sums")
have=$(/usr/bin/shasum -a 256 "$tmp/$tgz" | /usr/bin/awk '{ print $1 }')
[ -n "$want" ] || fail "$tgz is not listed in SHA256SUMS"
[ "$want" = "$have" ] || fail "$tgz: SHA-256 mismatch (got $have, the release says $want)"
say "checksum ok"

/usr/bin/tar -xzf "$tmp/$tgz" -C "$tmp" || fail "couldn't unpack $tgz"
app=$tmp/$name
[ -d "$app" ] || fail "$tgz has no $name"
/usr/bin/codesign --verify --deep --strict "$app" || fail "$name: its signature doesn't verify"
/usr/bin/lipo -archs "$app/Contents/MacOS/heavenly-sword-launcher" | grep -qw arm64 ||
    fail "$name is not built for Apple silicon"

if /usr/bin/pgrep -x heavenly-sword-launcher >/dev/null; then
    say "quitting the running Heavenly Sword Launcher"
    /usr/bin/osascript -e 'quit app "Heavenly Sword Launcher"' >/dev/null 2>&1 || true
    sleep 2
fi
if [ -e "$dest/$name" ]; then
    rm -rf "$dest/$name" || fail "can't replace $dest/$name (quit the app and try again)"
fi
/usr/bin/ditto "$app" "$dest/$name" || fail "couldn't copy the app to $dest"
say "installed: $dest/$name (v$version)"
say "your game, saves and settings are kept (they live in ~/Library/Application Support/heavenly-sword-recomp)"

[ "${HS_NO_OPEN:-0}" = 1 ] || /usr/bin/open "$dest/$name"
