#!/bin/zsh
# Put the toolkit this port builds against in place: upstream ps3recomp
# v0.20.0 (d81c393e) plus patches/ps3recomp-d81c393e-hs.patch.
#
#   tools/setup_toolkit.sh            clone into $PS3RECOMP_DIR (../ps3recomp-hs)
#   tools/setup_toolkit.sh --check    only say whether $PS3RECOMP_DIR matches the patch
#
#   PS3RECOMP_URL   where to clone from (default: the upstream GitHub repository)
#   PS3RECOMP_DIR   the checkout (tools/env.sh)
#
# An existing checkout is never overwritten: if it is already at d81c393e with
# exactly the patch applied it is left alone, otherwise the script stops and
# says why. tools/export_toolkit_patch.sh turns a checkout back into the patch.
set -eu
here=${0:A:h}; source "$here/env.sh"
BASE=d81c393e
PATCH=$HS_ROOT/patches/ps3recomp-d81c393e-hs.patch
URL=${PS3RECOMP_URL:-https://github.com/sp00nznet/ps3recomp.git}
fail() { print -u2 -r -- "ERROR: setup_toolkit: $*"; exit 1; }
check=0
case ${1:-} in
    --check) check=1 ;;
    -h|--help) sed -n '2,14p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
    '') ;;
    *) fail "unknown option: $1 (use --help)" ;;
esac
command -v git >/dev/null || fail "git is missing"
[[ -f $PATCH ]] || fail "patch missing: $PATCH"

# Checkout and patch are compared as git trees, never as diff text: the text
# of a diff depends on the machine's git (the function names in the hunk
# headers, diff.noprefix, core.abbrev...). A comparison of the text failed on
# a fresh clone wherever git was set up unlike the maintainer's, and the
# install stopped there for good.
patch_tree() {   # <checkout> <patch>: the tree of BASE with the patch on it
    local idx=$(mktemp -t toolkit-idx.XXXXXX) rc=0
    rm -f "$idx"   # git makes it: an empty file is not an index
    GIT_INDEX_FILE=$idx git -C "$1" read-tree "$BASE" &&
        GIT_INDEX_FILE=$idx git -C "$1" apply --cached --binary --whitespace=nowarn "$2" 2>/dev/null &&
        GIT_INDEX_FILE=$idx git -C "$1" write-tree || rc=1
    rm -f "$idx"
    return $rc
}
checkout_tree() {   # <checkout>: the tree of its files, new ones included
    local idx=$(mktemp -t toolkit-idx.XXXXXX) rc=0
    cp "$(git -C "$1" rev-parse --absolute-git-dir)/index" "$idx" &&
        GIT_INDEX_FILE=$idx git -C "$1" -c core.excludesFile= add -A -- . ':(exclude,glob)**/.DS_Store' &&
        GIT_INDEX_FILE=$idx git -C "$1" write-tree || rc=1
    rm -f "$idx"
    return $rc
}
at_base() {
    local head=$(git -C "$1" rev-parse --verify -q HEAD)
    [[ -n $head && $head == $(git -C "$1" rev-parse --verify -q "$BASE^{commit}") ]]
}
matches() {   # the checkout is at BASE and its changes are exactly the patch
    at_base "$1" || return 1
    local want=$(patch_tree "$1" "$PATCH") have=$(checkout_tree "$1")
    [[ -n $want && $want == "$have" ]]
}

# The checkout is BASE plus an earlier version of the patch (the sources were
# updated since the last build): move it to the current one. Only a checkout
# whose changes are exactly one of the patch's versions in this repository's
# history is touched; if the move fails it is put back as it was.
upgrade() {
    local d=$1 root=$HS_ROOT rel=patches/ps3recomp-d81c393e-hs.patch cur old rev ok=1
    at_base "$d" || return 1
    git -C "$root" rev-parse --git-dir >/dev/null 2>&1 || return 1
    old=$(mktemp -t toolkit-old.XXXXXX)
    if cur=$(checkout_tree "$d"); then
        for rev in $(git -C "$root" log --format=%H -- "$rel"); do
            git -C "$root" show "$rev:$rel" > "$old" 2>/dev/null || continue
            [[ $cur == $(patch_tree "$d" "$old") ]] || continue
            if git -C "$d" apply --reverse --binary --whitespace=nowarn "$old"; then
                if git -C "$d" apply --binary --whitespace=nowarn "$PATCH" && matches "$d"; then
                    ok=0
                else
                    git -C "$d" reset --quiet --hard "$BASE"; git -C "$d" clean -qfd
                    git -C "$d" apply --binary --whitespace=nowarn "$old"
                fi
            fi
            break
        done
    fi
    rm -f "$old"
    return $ok
}

if [[ -e $PS3RECOMP_DIR ]]; then
    [[ -d $PS3RECOMP_DIR/.git || -f $PS3RECOMP_DIR/.git ]] || fail "$PS3RECOMP_DIR exists and is not a git checkout; preserved"
    if matches "$PS3RECOMP_DIR"; then
        print -r -- "setup_toolkit: $PS3RECOMP_DIR is at $BASE with the port patch applied."
        exit 0
    fi
    if (( ! check )) && upgrade "$PS3RECOMP_DIR"; then
        print -r -- "setup_toolkit: $PS3RECOMP_DIR had an earlier version of the port patch; now at $BASE with the current one."
        exit 0
    fi
    fail "$PS3RECOMP_DIR differs from $BASE + the port patch; preserved.
  Export its changes with tools/export_toolkit_patch.sh, or point PS3RECOMP_DIR elsewhere."
fi
(( ! check )) || fail "no toolkit checkout at $PS3RECOMP_DIR (run tools/setup_toolkit.sh)"

tmp=$PS3RECOMP_DIR.partial
rm -rf "$tmp"   # an earlier run stopped half way (this script's own folder)
print -r -- "setup_toolkit: cloning $URL"
git clone --quiet "$URL" "$tmp" || fail "could not download the toolkit from $URL. Check the internet connection and run this again."
git -C "$tmp" checkout --quiet -b hs/v0.20 "$BASE"
git -C "$tmp" apply --binary --whitespace=nowarn "$PATCH" || fail "the patch does not apply; left $tmp for a look"
mv "$tmp" "$PS3RECOMP_DIR"
matches "$PS3RECOMP_DIR" || fail "$PS3RECOMP_DIR is not $BASE + the port patch after applying it"
print -r -- "setup_toolkit: ready: $PS3RECOMP_DIR ($BASE + $(git -C "$PS3RECOMP_DIR" status --porcelain | wc -l | tr -d ' ') changed files)"
