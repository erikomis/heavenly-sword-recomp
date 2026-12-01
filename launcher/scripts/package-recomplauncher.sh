#!/bin/zsh
# The release zip RecompLauncher installs from: "Heavenly Sword Launcher.app"
# and recomplauncher.json (the repository's) at the top, named
# heavenly-sword-recomp-<launcher version>-macos-arm64.zip. Local only: it
# builds and writes a file, it never uploads or publishes anything
# (attaching the zip to a GitHub release is a separate, manual step).
#
#   scripts/package-recomplauncher.sh [--app <Heavenly Sword Launcher.app>] [--out <folder>]
#
#   --app  an .app built already (it must not hold this machine's home
#          folder: the check refuses it); without it the release .app is built
#          here from a copy under /Users/Shared with $HOME remapped
#          (npx tauri build --bundles app)
#   --out  where the zip goes (default: launcher/release/, git-ignored)
#
# Before zipping it checks the .app: it is signed as a whole bundle
# (codesign --verify --deep --strict), its program is where
# recomplauncher.json's start and prepare say, it runs on Apple silicon,
# scripts/check_bundle.py finds nothing from the game in it, and no file in
# it holds this machine's home folder.
set -e
setopt pipefail
here=${0:A:h}; launcher=${here:h}; repo=${launcher:h}
app=; out=$launcher/release
while (( $# )); do
    case $1 in
        --app) app=${2:A}; shift 2 ;;
        --out) out=${2:A}; shift 2 ;;
        -h|--help) sed -n '2,20p' $0 | sed 's/^# \{0,1\}//'; exit 0 ;;
        *) print -u2 "unknown argument: $1 (see --help)"; exit 2 ;;
    esac
done
fail() { print -u2 -r -- "ERROR: $*"; exit 1; }
user=${USER:-$(id -un)}

profile=$repo/recomplauncher.json
[ -f "$profile" ] || fail "no $profile"
# the version and the program the profile starts, read with Python's json
version=$(/usr/bin/python3 -I -c 'import json,sys; print(json.load(open(sys.argv[1]))["version"])' "$launcher/src-tauri/tauri.conf.json") ||
    fail "no version in src-tauri/tauri.conf.json"
program=$(/usr/bin/python3 -I -c '
import json, sys
p = json.load(open(sys.argv[1]))
starts = {p["start"]["program"][0], p["prepare"]["program"][0]}
assert len(starts) == 1, "start and prepare name different programs"
print(starts.pop())' "$profile") || fail "$profile: unreadable, or start and prepare differ"
name=${program%%/*}   # Heavenly Sword Launcher.app

build=; stage=
trap '[ -n "$build" ] && rm -rf "$build"; [ -n "$stage" ] && rm -rf "$stage"' EXIT
if [ -z "$app" ]; then
    # A local build writes where it was built into the binary: the
    # checkout's path (env!("CARGO_MANIFEST_DIR") in lib.rs own_repo, which
    # --remap-path-prefix does not reach) and, in panic messages,
    # ~/.cargo/registry -- the account's name in a public zip. So it builds
    # from a copy under /Users/Shared, with $HOME remapped, and the check
    # below refuses any file that still has it. The copy's folder is
    # private and new (mktemp, 0700, ours): /Users/Shared is writable by
    # every account, and a folder of a fixed name there could be someone
    # else's.
    build=$(/usr/bin/mktemp -d /Users/Shared/heavenly-sword-recomp-build.XXXXXXXX) || fail "mktemp in /Users/Shared failed"
    chmod 700 "$build"
    [ -O "$build" ] && [ ! -L "$build" ] || fail "$build is not this account's own folder"
    print -r -- "==> copying the launcher to $build (a path without the account's name)"
    /usr/bin/rsync -a --delete --exclude 'src-tauri/target/' --exclude 'release/' "$launcher/" "$build/launcher/"
    print -r -- "==> building $name (release)"
    # The toolchain's linker corrupts stripped release binaries and
    # proc-macro dylibs on this Mac ("mis-aligned LINKEDIT"): nothing is
    # stripped by cargo.
    (cd "$build/launcher" && \
        RUSTFLAGS="--remap-path-prefix=$HOME=/home/build --remap-path-prefix=$build=/build" \
        CARGO_PROFILE_RELEASE_STRIP=false CARGO_PROFILE_RELEASE_BUILD_OVERRIDE_STRIP=false \
        npx tauri build --bundles app)
    app=$build/launcher/src-tauri/target/release/bundle/macos/$name
    [ -d "$app" ] || fail "$app: the build made no .app"
    # The debug map still names the object files the link used, among them
    # C ones compiled in ~/.cargo/registry: the debug symbols go (strip -S,
    # after the link: not the step the linker bug hits), and the bundle is
    # signed again, ad hoc as tauri left it (bundle.macOS.signingIdentity
    # "-"): --deep, the whole bundle with its resources, not only the
    # executable.
    for bin in "$app"/Contents/MacOS/*(N.); do /usr/bin/strip -S "$bin" || fail "strip -S $bin failed"; done
    /usr/bin/codesign --force --deep --sign - "$app" >/dev/null 2>&1 || fail "codesign $app failed"
fi
[ -d "$app" ] || fail "$app: no such .app"
# macOS 27 refuses as "damaged" an app whose only signature is the linker's
# on the executable ("code has no resources but signature indicates they
# must be present"). Every zip this script makes passes the strict check
# first, a given --app as well.
/usr/bin/codesign --verify --deep --strict "$app" || fail "$app: codesign --verify --deep --strict failed (sign it with codesign --force --deep -s -)"
[ "${app:t}" = "$name" ] || fail "$app: the .app must be called $name (recomplauncher.json starts $program)"
exe=$app/${program#*/}
[ -x "$exe" ] || fail "$exe: missing or not executable"
/usr/bin/lipo -archs "$exe" | grep -qw arm64 || fail "$exe: not built for Apple silicon (arm64)"
/usr/bin/python3 -I "$here/check_bundle.py" "$app" || fail "$app carries something from the game, or is not signed as a whole"
# Nothing of the machine it was built on: no file in the .app may hold the
# home folder or the account's name in a path.
leaks=$(/usr/bin/find "$app" -type f -exec /usr/bin/grep -l -a -e "$HOME" -e "/Users/$user/" {} + 2>/dev/null || true)   # grep: 1 = none found
[ -z "$leaks" ] || fail "$app has this machine's home folder in: ${leaks//$'\n'/, } (build it with this script, not from the checkout)"

mkdir -p "$out"
zip=$out/heavenly-sword-recomp-$version-macos-arm64.zip
stage=$(mktemp -d "${TMPDIR:-/tmp}/hs-package.XXXXXX")
# ditto keeps the bundle as it is (symlinks, permissions, its signature)
/usr/bin/ditto "$app" "$stage/$name"
cp "$profile" "$stage/recomplauncher.json"
rm -f "$zip"
/usr/bin/ditto -c -k --norsrc --noextattr "$stage" "$zip"

print -r -- "==> $zip"
/usr/bin/zipinfo -1 "$zip" | grep -E '^[^/]+/?$|^[^/]+\.app/Contents/MacOS/[^/]+$'
/usr/bin/shasum -a 256 "$zip"
# the names inside the zip only (zipinfo's header names the zip itself)
names=$(/usr/bin/zipinfo -1 "$zip")
[[ $names != *$user* ]] || fail "$zip: a file name holds the account's name"
print -r -- "Not uploaded: attach it to a GitHub release (tag v$version) by hand when you publish one."
