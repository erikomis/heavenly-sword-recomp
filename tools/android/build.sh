#!/bin/zsh
# The Android native build (libSDL2.so + libmain.so, arm64-v8a). It has the
# same guards as tools/build.sh: one build at a time (the same lock), stop on
# low memory, refuse low disk. Never run ninja or cmake --build directly
# (AGENTS.md). The Mac install's lift is compiled as it is; nothing is lifted
# again.
#
#   tools/android/build.sh                 configure if needed, build libmain.so
#   tools/android/build.sh --configure     configure only
#   tools/android/build.sh --check         say what would be rebuilt
#   BUILD_TARGET="a b" ...                 build these targets (e.g. ps3recomp_runtime first)
#
#   ANDROID_NDK      the NDK (default: newest under $ANDROID_HOME/ndk)
#   ANDROID_HOME     the SDK (default: $HS_ANDROID_DEPS/sdk, else the shared
#                    /Users/Shared/r1android/toolchains/sdk, else ~/Android/sdk)
#   HS_ANDROID_SRC   SDL2 and glslang sources (default: $HS_ANDROID_DEPS/src, else ~/Android/src)
#   BUILD_JOBS=n     parallel compiles (default 2)
#   BUILD_KEEP_GOING=1  do not stop at the first failed file (ninja -k 0)
#   BUILD_ALLOW_FULL=1  allow compiling every lifted chunk (a first build does)
#   HS_LIFT_OPT=0    compile the plain lift instead of tools/lift_opt.py's copy
#                    (cache/lift_opt/<title>); HS_LIFT_OPT_PASSES picks the passes
#   HS_PGO_SCOPE=game|runtime  with HS_PGO=use: the profile for one side only
#   HS_PGO=generate|use, HS_PGO_PROFILE=<.profdata>  profile-guided builds, set
#                    at configure time (tools/android/pgo.sh drives them, each
#                    in its own HS_ANDROID_BUILD directory)
#
# Exit codes: 0 built, 1 failed, 2 refused (nothing started), 99 memory guard.
export PATH=/opt/homebrew/bin:$PATH
here=${0:A:h}; source "$here/../env.sh"
LOCK=$HS_ROOT/cache/build.lock
MIN_DISK_GB=${MIN_DISK_GB:-4} MIN_MEM_PCT=15 MAX_CHUNKS=6
JOBS=${BUILD_JOBS:-2} OWNER=${BUILD_OWNER:-$USER}
TARGET=${BUILD_TARGET:-HeavenlySwordRecomp}
ABUILD=${HS_ANDROID_BUILD:-$HS_ROOT/build/android-arm64}
DEPS=${HS_ANDROID_DEPS:-}

refuse() { print -u2 "android build: REFUSED: $*"; exit 2; }

SDK=${ANDROID_HOME:-${ANDROID_SDK_ROOT:-}}
[ -z "$SDK" ] && [ -n "$DEPS" ] && [ -d "$DEPS/sdk" ] && SDK=$DEPS/sdk
# A shared fallback is only used when this user owns it and nobody else can
# write to it: its libraries and tools end up inside the APK.
hs_own_dir() {
    [ -d "$1" ] || return 1
    local owner perm
    owner=$(stat -f %Su "$1" 2>/dev/null) && perm=$(stat -f %Lp "$1" 2>/dev/null) || return 1
    [ "$owner" = "$(id -un)" ] && (( (8#$perm & 8#022) == 0 ))
}
[ -z "$SDK" ] && hs_own_dir /Users/Shared/r1android/toolchains/sdk && SDK=/Users/Shared/r1android/toolchains/sdk
[ -z "$SDK" ] && [ -d "$HOME/Android/sdk" ] && SDK=$HOME/Android/sdk
[ -z "$ANDROID_NDK" ] && ANDROID_NDK=${ANDROID_NDK_HOME:-$(print -l $SDK/ndk/*(N/) | tail -1)}
[ -f "$ANDROID_NDK/build/cmake/android.toolchain.cmake" ] || refuse "no NDK at '$ANDROID_NDK' (ANDROID_NDK=...)"

SRC=${HS_ANDROID_SRC:-}
[ -z "$SRC" ] && [ -n "$DEPS" ] && [ -d "$DEPS/src" ] && SRC=$DEPS/src
[ -z "$SRC" ] && SRC=$HOME/Android/src
SDL2=$(print -l $SRC/SDL2-2.*(N/) | tail -1)
GLSLANG=$(print -l $SRC/glslang-*(N/) | tail -1)
[ -n "$SDL2" ] && [ -n "$GLSLANG" ] || refuse "SDL2/glslang sources missing under $SRC"

[ -f "$HS_RECOMP/ppu_recomp.h" ] || refuse "no lift at $HS_RECOMP: install the game on the Mac first (tools/install.sh)"
SPU_DIR=${HS_SPU_DIR:-$HS_ROOT/port/spu}

mkdir -p "$HS_ROOT/cache"
others=$(pgrep -x ninja | while read p; do ps -o pid=,etime=,command= -p $p; done)
[ -n "$others" ] && refuse "another ninja is running, wait for it:
$others"
free_gb=$(df -g "$HS_ROOT" | awk 'NR==2{print $4}')
[ "$free_gb" -lt $MIN_DISK_GB ] && refuse "only ${free_gb} GB free on disk (minimum $MIN_DISK_GB)"

if ! mkdir "$LOCK" 2>/dev/null; then
    holder=$(cat "$LOCK/pid" 2>/dev/null)
    if [ -n "$holder" ] && kill -0 "$holder" 2>/dev/null; then
        refuse "held by $(cat "$LOCK/owner" 2>/dev/null) (pid $holder)"
    fi
    rm -rf "$LOCK"; mkdir "$LOCK" || refuse "cannot take $LOCK"
fi
echo $$ > "$LOCK/pid"; echo "$OWNER (android)" > "$LOCK/owner"
trap 'rm -rf "$LOCK"' EXIT
source "$here/../build_slot.sh"
hs_take_build_slot "android build" || refuse "another port is building (shared build slot)"
trap 'hs_release_build_slot; rm -rf "$LOCK"' EXIT

# The PPU lift is compiled from an optimised copy (tools/lift_opt.py) unless
# HS_LIFT_OPT=0. On the tablet's chapter 1 fight this measured 19.03 and
# 18.61 fps against 18.10 and 17.83 for the plain lift, in both run orders.
# Passes: tail calls stay on the frame (musttail), so the thread-local
# trampoline test after every call goes away; compares feed their branches
# directly; XER.SO is dropped (HS writes only CA to XER); __restrict ctx; NaN
# tests on float results only. The copy is rewritten only where its text
# changes, so an unchanged lift recompiles nothing.
if [ "${HS_LIFT_OPT:-1}" != 0 ]; then
    OPT_DIR=$HS_ROOT/cache/lift_opt/${HS_RECOMP:t}
    echo "android build: lift_opt $HS_RECOMP -> $OPT_DIR"
    optlog=$HS_ROOT/cache/lift_opt.log
    "$PY" -I "$HS_ROOT/tools/lift_opt.py" "$HS_RECOMP" "$OPT_DIR" \
        --passes ${HS_LIFT_OPT_PASSES:-drain,so,cr,noalias,nan,tail,cs} -j ${HS_LIFT_OPT_JOBS:-4} \
        > "$optlog" 2>&1 || { tail -20 "$optlog"; print -u2 "android build: lift_opt failed"; exit 1; }
    grep -E "^lift_opt: [0-9]+ files|tail:" "$optlog" | cut -c1-200
    "$PY" -I "$HS_ROOT/tools/ppu_spin_wfe.py" "$OPT_DIR"
    HS_RECOMP=$OPT_DIR
fi
# A build directory configured for the other tree is pointed at this one
# (its other settings, PGO included, stay as they were).
if [ -f "$ABUILD/CMakeCache.txt" ] && [ "$1" != "--configure" ]; then
    was=$(sed -n 's/^RECOMP_DIR:PATH=//p' "$ABUILD/CMakeCache.txt")
    if [ "$was" != "$HS_RECOMP" ]; then
        echo "android build: lift was $was, now $HS_RECOMP"
        cmake -DRECOMP_DIR="$HS_RECOMP" "$ABUILD" > "$HS_ROOT/cache/android-configure.log" 2>&1 \
            || { tail -30 "$HS_ROOT/cache/android-configure.log"; exit 1; }
    fi
fi

if [ ! -f "$ABUILD/build.ninja" ] || [ "$1" = "--configure" ]; then
    echo "android build: configuring $ABUILD"
    echo "  NDK     $ANDROID_NDK"
    echo "  toolkit $PS3RECOMP_DIR"
    echo "  lift    $HS_RECOMP"
    echo "  spu     $SPU_DIR"
    cmake -S "$HS_ROOT/android" -B "$ABUILD" -G Ninja \
        -DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK/build/cmake/android.toolchain.cmake" \
        -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-31 \
        -DANDROID_STL=c++_shared \
        -DCMAKE_BUILD_TYPE=Release \
        -DPS3RECOMP_DIR="$PS3RECOMP_DIR" -DRECOMP_DIR="$HS_RECOMP" -DSPU_DIR="$SPU_DIR" \
        -DHS_SDL2_SOURCE="$SDL2" -DHS_GLSLANG_SOURCE="$GLSLANG" \
        -DPython3_EXECUTABLE="$PY" \
        -DHS_PGO="${HS_PGO:-}" -DHS_PGO_PROFILE="${HS_PGO_PROFILE:-}" -DHS_PGO_SCOPE="${HS_PGO_SCOPE:-all}" \
        > "$HS_ROOT/cache/android-configure.log" 2>&1 \
        || { tail -30 "$HS_ROOT/cache/android-configure.log"; exit 1; }
    grep -E "SDL2:|Vulkan:|Shaders:|Lifted|WWS|HLE NID|fiber|Fiber" "$HS_ROOT/cache/android-configure.log"
    [ "$1" = "--configure" ] && exit 0
fi

cd "$ABUILD" || exit 2
ninja build.ninja > /dev/null || { print -u2 "android build: regenerating build.ninja failed"; exit 1; }
tmp=dry_$$.ninja plan=$(mktemp)
cp build.ninja $tmp; ninja -f $tmp -n ${=TARGET} > "$plan" 2>&1; rm -f $tmp
steps=$(grep -c '^\[' "$plan"); chunks=$(grep -o 'ppu_recomp_[0-9]*\.cpp\.o' "$plan" | sort -u | wc -l | tr -d ' ')
rm -f $plan
echo "android build: $TARGET, $steps steps, $chunks lifted chunks, ${free_gb} GB free on disk"
[ "$1" = "--check" ] && exit 0
[ "$chunks" -gt $MAX_CHUNKS ] && [ -z "$BUILD_ALLOW_FULL" ] && \
    refuse "$chunks lifted chunks would compile; set BUILD_ALLOW_FULL=1"

log=$HS_ROOT/cache/android-build-last.log
keep=(); [ -n "${BUILD_KEEP_GOING:-}" ] && keep=(-k 0)
ninja -j$JOBS $keep ${=TARGET} > "$log" 2>&1 &
pid=$!
low=100
while kill -0 $pid 2>/dev/null; do
    f=$(memory_pressure 2>/dev/null | awk -F': ' '/free percentage/{print int($2)}')
    [ -n "$f" ] && [ "$f" -lt "$low" ] && low=$f
    if [ -n "$f" ] && [ "$f" -lt $MIN_MEM_PCT ]; then
        print -u2 "android build: GUARD: ${f}% memory free, stopping this build"
        kill $pid; wait $pid; exit 99
    fi
    d=$(df -g "$HS_ROOT" | awk 'NR==2{print $4}')
    if [ "$d" -lt 2 ]; then
        print -u2 "android build: GUARD: ${d} GB free on disk, stopping this build"
        kill $pid; wait $pid; exit 99
    fi
    sleep 5
done
wait $pid; rc=$?
echo "android build: ninja rc=$rc, lowest free memory ${low}%, log $log"
[ $rc -eq 0 ] || { grep -E "error:|FAILED" "$log" | cut -c1-240 | head -${BUILD_ERRORS:-30}; exit 1; }
tail -1 "$log" | cut -c1-120
