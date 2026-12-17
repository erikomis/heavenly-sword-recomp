#!/bin/zsh
# Rebuild the Heavenly Sword port: decrypt, analyse, lift, spu, build.
#
#   tools/rebuild.sh [step ...]
#
# Steps, in order (default: all of them): stage decrypt analyse lift spu build
#
#   stage    mounts the ISO read-only and copies PS3_GAME/USRDIR/EBOOT.BIN and
#            PARAM.SFO into game/ (skipped when they are already there)
#   decrypt  decrypts game/EBOOT.BIN (disc SELF, key_rev 0x0001, APP) into
#            game/EBOOT.elf with tools/decrypt_self.py and $HS_KEYS
#   analyse  toolkit tools/ppu_loader.py -> analysis/BCUS98132
#   lift     toolkit tools/ppu_lifter.py -> recompiled/BCUS98132
#   spu      extract the EBOOT's embedded SPU ELFs and lift them (tools/lift_spu.sh),
#            the WWS Job Manager policy module (tools/lift_pm.py) and the job
#            modules it streams in (tools/lift_jobmods.sh)
#   build    configure once if needed, then tools/build.sh (resource guards)
#   launcher only when named (tools/rebuild.sh launcher): the desktop app in
#            launcher/ (Tauri; needs Node 20+ and Rust) -> build/launcher/
#            Heavenly Sword Launcher.app. CARGO_TARGET_DIR is honoured.
#
# Environment: see tools/env.sh. JOBS controls lifting; BUILD_JOBS controls build;
# CHUNKS the number of lifted translation units (default 12).
set -e
here=${0:A:h}; source "$here/env.sh"
E=$HS_EBOOT
if (( $# )); then steps=("$@"); else steps=(stage decrypt analyse lift spu build); fi
jobs=(); [ -n "$JOBS" ] && jobs=(-j "$JOBS")
: ${CHUNKS:=12}

say() { print -P "%B==> $*%b"; }

for s in $steps; do
    case $s in
    stage)
        say "stage"
        mkdir -p "$HS_GAME"
        if [ ! -f "$HS_EBOOT_BIN" ] || [ ! -f "$HS_GAME/PARAM.SFO" ]; then
            "$here/mount.sh"
            cp "$HS_MOUNT/PS3_GAME/USRDIR/EBOOT.BIN" "$HS_MOUNT/PS3_GAME/PARAM.SFO" "$HS_GAME/"
            chmod 644 "$HS_GAME/EBOOT.BIN" "$HS_GAME/PARAM.SFO"
        fi
        echo "  $HS_EBOOT_BIN: $(shasum -a 256 "$HS_EBOOT_BIN" | cut -d' ' -f1)" ;;
    decrypt)
        say "decrypt"
        if [ ! -f "$E" ]; then
            [ -f "$HS_EBOOT_BIN" ] || { echo "EBOOT.BIN not found: $HS_EBOOT_BIN (run the stage step)" >&2; exit 1; }
            [ -f "$HS_KEYS" ] || { echo "no key file: $HS_KEYS (run tools/setup.sh)" >&2; exit 1; }
            "$PY" "$here/decrypt_self.py" "$HS_EBOOT_BIN" -o "$E.partial" --keys "$HS_KEYS" \
                || { rm -f "$E.partial"; exit 1; }
            mv "$E.partial" "$E"
        fi
        [ "$(head -c 4 "$E")" = $'\x7fELF' ] || { echo "$E is not an ELF" >&2; exit 1; }
        echo "  $E: $(shasum -a 256 "$E" | cut -d' ' -f1)" ;;
    analyse)
        say "analyse"
        "$PY" "$PS3RECOMP_DIR/tools/ppu_loader.py" "$E" -o "$HS_ANALYSIS" ;;
    lift)
        say "lift"
        # Jump-table case targets as extra function entries (tools/jumptables.txt).
        "$PY" "$here/augment_functions.py" "$E" "$HS_ANALYSIS/EBOOT.functions.json" \
            "$here/jumptables.txt" "$HS_ANALYSIS/EBOOT.functions.aug.json"
        "$PY" "$PS3RECOMP_DIR/tools/ppu_lifter.py" "$E" "${jobs[@]}" --chunks "$CHUNKS" \
            --functions "$HS_ANALYSIS/EBOOT.functions.aug.json" \
            --hle-stubs "$HS_ANALYSIS/EBOOT.imports.json" \
            --output "$HS_RECOMP"
        # Port hooks in the lifted PPU code, each pinned to the body it edits
        # (the toolkit's tools/lift_hooks.py); tools/hs_aspect_hook.py: PS3_ASPECT.
        PYTHONPATH="$here" "$PY" "$PS3RECOMP_DIR/tools/lift_hooks.py" apply "$HS_RECOMP" \
            --hook hs_aspect_hook ;;
    spu)
        say "spu"
        "$PY" "$PS3RECOMP_DIR/tools/extract_spu_images.py" "$E" -o "$HS_ANALYSIS/spu"
        "$here/lift_spu.sh"
        # The WWS Job Manager policy module: raw bytes in the EBOOT, not an ELF.
        "$PY" "$here/lift_pm.py" "$PS3RECOMP_DIR" "$E" "$HS_ROOT/port/spu"
        # Its job modules (0xC0DEC0DE headers in the EBOOT), interpreted otherwise.
        "$here/lift_jobmods.sh" ;;
    build)
        say "build"
        # On Apple Silicon nothing comes from /usr/local. Homebrew there is the
        # Intel one, often left over from migrating an Intel Mac. A player's
        # configure found an x86_64 SDL2 there, and the build stopped at
        # immintrin.h: "This header is only meant to be used on x86". A
        # configure that took anything from /usr/local is run again. The
        # install prefix is not a dependency and does not count.
        cfg=()
        if [[ $OSTYPE == darwin* ]] && [ "$(sysctl -n hw.optional.arm64 2>/dev/null)" = 1 ]; then
            cfg=(-DCMAKE_IGNORE_PREFIX_PATH=/usr/local -DCMAKE_PREFIX_PATH=/opt/homebrew)
            if grep -v '^CMAKE_INSTALL_PREFIX:' "$HS_BUILD/CMakeCache.txt" 2>/dev/null | grep -q '=/usr/local/'; then
                echo "build: the last configure took libraries from /usr/local (Homebrew for Intel Macs); configuring again"
                rm -f "$HS_BUILD/CMakeCache.txt" "$HS_BUILD/build.ninja"
            fi
        fi
        if [ ! -f "$HS_BUILD/build.ninja" ]; then
            cmake -S "$HS_ROOT/port" -B "$HS_BUILD" -G Ninja \
                  -DPS3RECOMP_DIR="$PS3RECOMP_DIR" -DRECOMP_DIR="$HS_RECOMP" \
                  -DPython3_EXECUTABLE="$PY" "${cfg[@]}"
        fi
        "$here/build.sh" --check
        "$here/build.sh"
        echo ""
        echo "run it:"
        echo "  tools/run.sh" ;;
    launcher)
        say "launcher (the desktop app)"
        command -v npm >/dev/null || { echo "npm not found: install Node 20+ (brew install node)" >&2; exit 1; }
        command -v cargo >/dev/null || PATH=$HOME/.cargo/bin:$PATH
        command -v cargo >/dev/null || { echo "cargo not found: install Rust (https://rustup.rs)" >&2; exit 1; }
        # Release builds keep their symbols: with Cargo's default stripping
        # (debuginfo) rustc cannot load some of the stripped proc-macro
        # libraries on macOS 27 ("can't find crate for tauri_macros" /
        # "phf_macros"), as the Resistance port found with its build scripts.
        # Set either to override.
        ( cd "$HS_ROOT/launcher" && npm ci --no-audit --no-fund &&
          CARGO_PROFILE_RELEASE_STRIP=${CARGO_PROFILE_RELEASE_STRIP:-false} \
          CARGO_PROFILE_RELEASE_BUILD_OVERRIDE_STRIP=${CARGO_PROFILE_RELEASE_BUILD_OVERRIDE_STRIP:-false} \
          npx tauri build --bundles app )
        tgt=${CARGO_TARGET_DIR:-$HS_ROOT/launcher/src-tauri/target}
        mkdir -p "$HS_ROOT/build/launcher"
        rm -rf "$HS_ROOT/build/launcher/Heavenly Sword Launcher.app"
        cp -R "$tgt/release/bundle/macos/Heavenly Sword Launcher.app" "$HS_ROOT/build/launcher/"
        echo "$HS_ROOT/build/launcher/Heavenly Sword Launcher.app" ;;
    *)
        echo "unknown step '$s' (stage decrypt analyse lift spu build launcher)" >&2; exit 2 ;;
    esac
done
say "done"
