# Shared settings for the shell scripts in tools/. Sourced, not run (zsh).
#
#   HS_ROOT      this repository (default: the parent of tools/)
#   PS3RECOMP_DIR  the toolkit checkout (default: ../ps3recomp-hs: upstream
#                  v0.20.0 + the Afro Samurai port's toolkit patch, branch
#                  hs/v0.20; a worktree of ../ps3recomp-up-r8, not shared
#                  with the other ports; title choices stay env-gated in
#                  port/main.cpp)
#   HS_GAME      the game's files and the decrypted EBOOT (default:
#                  $HS_ROOT/game): EBOOT.elf, EBOOT.BIN, PARAM.SFO
#   HS_EBOOT     the decrypted PPU ELF the loader and lifter read
#   Disc data      the ISO stays in ~/Downloads behind $HS_ROOT/game_iso;
#                  run.sh mounts it read-only and links PS3_GAME into the VFS
#   HS_KEYS      the disc SELF key file (tools/fetch_keys.py writes it to a
#                  per-user folder outside the repository)
#   PY             the Python in this repository's venv (.venv, made by
#                  tools/setup.sh)
export HS_ROOT=${HS_ROOT:-${0:A:h:h}}
export PS3RECOMP_DIR=${PS3RECOMP_DIR:-$HS_ROOT/../ps3recomp-hs}
export HS_TITLE_ID=BCUS98132
export HS_GAME=${HS_GAME:-$HS_ROOT/game}
export HS_EBOOT=${HS_EBOOT:-$HS_GAME/EBOOT.elf}
export HS_EBOOT_BIN=${HS_EBOOT_BIN:-$HS_GAME/EBOOT.BIN}
export HS_ANALYSIS=${HS_ANALYSIS:-$HS_ROOT/analysis/$HS_TITLE_ID}
export HS_RECOMP=${HS_RECOMP:-$HS_ROOT/recompiled/$HS_TITLE_ID}
export HS_BUILD=${HS_BUILD:-$HS_ROOT/build/$HS_TITLE_ID}
export HS_ISO_DIR=${HS_ISO_DIR:-$HS_ROOT/game_iso}
export HS_MOUNT=${HS_MOUNT:-/Volumes/HEAVENLY_SWORD}
# Disc SELF (key_rev 0x0001, APP). tools/fetch_keys.py writes it here.
if [[ $OSTYPE == darwin* ]]; then _hs_data=$HOME/Library/Application\ Support
else _hs_data=${XDG_DATA_HOME:-$HOME/.local/share}; fi
export HS_KEYS=${HS_KEYS:-$_hs_data/heavenly-sword-recomp/keys/self_keys.txt}
unset _hs_data
# The VFS tree run.sh assembles: the disc's PS3_GAME by leaf symlinks, plus the
# save/cache trees the title creates under this repo, not under RPCS3's install.
export HS_VFS_ROOT=${HS_VFS_ROOT:-$HS_ROOT/rpcs3/dev_hdd0/disc/$HS_TITLE_ID}
export HS_VENV=${HS_VENV:-$HS_ROOT/.venv}
export PY=${PY:-$HS_VENV/bin/python}
export PATH=/opt/homebrew/bin:$PATH
