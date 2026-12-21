#!/bin/zsh
# Turn a toolkit checkout back into patches/ps3recomp-d81c393e-hs.patch: every
# change from d81c393e in the working tree, new files included, as one binary
# git diff. The checkout's own index is not touched.
#
#   tools/export_toolkit_patch.sh                write the patch from $PS3RECOMP_DIR
#   tools/export_toolkit_patch.sh --stdout [DIR] print it instead (DIR: another checkout)
#
# Refuses when the checkout is not at d81c393e, so a patch never silently
# carries upstream commits. Run it after every toolkit change that goes in a
# commit of this repository.
set -eu
here=${0:A:h}; source "$here/env.sh"
BASE=d81c393e
PATCH=$HS_ROOT/patches/ps3recomp-d81c393e-hs.patch
fail() { print -u2 -r -- "export_toolkit_patch: $*"; exit 1; }
out=1
[[ ${1:-} == --stdout ]] && { out=0; shift; }
dir=${1:-$PS3RECOMP_DIR}
head=$(git -C "$dir" rev-parse --verify -q HEAD) || fail "$dir is not a git checkout"
[[ $head == $(git -C "$dir" rev-parse --verify -q "$BASE^{commit}") ]] \
    || fail "$dir is at ${head[1,8]}, not $BASE; this port's patch is against $BASE only"
idx=$(mktemp -t hs-toolkit-index)
trap 'rm -f "$idx"' EXIT
gitdir=$(git -C "$dir" rev-parse --git-dir)
[[ $gitdir == /* ]] || gitdir=$dir/$gitdir
cp "$gitdir/index" "$idx"
# A throwaway index with every non-ignored file added, so untracked new files
# are in the diff too.
GIT_INDEX_FILE=$idx git -C "$dir" -c core.excludesFile= add -A -- . ':(exclude,glob)**/.DS_Store'
# The same text on every machine, whatever its git is set up to do (Apple's
# git also names the Objective-C methods in the hunk headers).
diff() {
    GIT_INDEX_FILE=$idx GIT_ATTR_NOSYSTEM=1 git -C "$dir" -c core.attributesFile= -c core.abbrev=8 \
        -c diff.algorithm=myers -c diff.noprefix=false -c diff.mnemonicPrefix=false \
        -c diff.context=3 -c diff.interHunkContext=0 -c diff.renames=true \
        diff --cached --binary --no-color --no-ext-diff "$BASE"
}
if (( out )); then
    diff > "$PATCH.partial"
    mv "$PATCH.partial" "$PATCH"
    print -r -- "export_toolkit_patch: $PATCH ($(grep -c '^diff --git' "$PATCH") files, $(wc -c < "$PATCH" | tr -d ' ') bytes)"
else
    diff
fi
