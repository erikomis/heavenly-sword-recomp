#!/usr/bin/env python3
"""The `spu` step of tools/rebuild.sh for Windows, where there is no zsh.

    python tools/windows/lift_spu.py [--toolkit DIR] [--only spu_0000|...|pm|jobmods]

Does what rebuild.sh spu, lift_spu.sh and lift_jobmods.sh do, with the same
options: the embedded SPU ELFs, the WWS job manager's policy module and its
job modules, guest registers in C locals and float checks deferred. What those
scripts know about this game (the pointer-table scan and the per-module extra
entries) is read from tools/lift_jobmods.sh, so there is one copy of it: a
lift made without them leaves a section of jobmod_b2bca4270516 in the SPU
interpreter, and the battles run at 2-3 frames a second.

Output: port/spu/ (generated from game code: never commit it). Run
tools/windows/build.ps1 -ConfigureOnly, then build.ps1, afterwards.
"""
import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
TITLE = "BCUS98132"


def run(cmd, env=None, log=None):
    r = subprocess.run([str(c) for c in cmd], env=env, capture_output=True, text=True, errors="replace")
    if log:
        log.parent.mkdir(parents=True, exist_ok=True)
        log.write_text(r.stdout + r.stderr, encoding="utf-8")
    if r.returncode:
        sys.exit(f"lift_spu: {Path(str(cmd[1])).name} failed ({r.returncode})\n{(r.stdout + r.stderr)[-3000:]}")
    return r.stdout


def from_script(pattern, text, what):
    m = re.search(pattern, text, re.S)
    if not m:
        sys.exit(f"lift_spu: {what} not found in tools/lift_jobmods.sh (it changed: update this script)")
    return m


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--toolkit", default=os.environ.get("PS3RECOMP_DIR") or ROOT.parent / "ps3recomp-hs")
    ap.add_argument("--eboot", default=os.environ.get("HS_EBOOT") or ROOT / "game/EBOOT.elf")
    ap.add_argument("--only", action="append", help="one part (repeatable): an image (spu_0000), pm or jobmods")
    a = ap.parse_args()
    py, kit, eboot = sys.executable, Path(a.toolkit) / "tools", Path(a.eboot)
    spu, images = ROOT / "port/spu", ROOT / "analysis" / TITLE / "spu"
    want = lambda n: not a.only or n in a.only
    if not eboot.is_file():
        sys.exit(f"lift_spu: no {eboot}: decrypt the EBOOT first")
    env = dict(os.environ, SPU_LIFT_PROMOTE_REGS="1", SPU_LIFT_DEFER_FLOAT="1")
    spu.mkdir(parents=True, exist_ok=True)
    run([py, kit / "extract_spu_images.py", eboot, "-o", images])

    def image(elf):
        stem = elf.stem
        cmd = [py, kit / "spu_lifter.py", elf, "--auto-functions", elf, "--symbol-prefix", stem + "_",
               "-o", spu / stem, "--source-name", "spu_recomp.c", "--header-name", "spu_recomp.h"]
        extra = run([py, "-I", ROOT / "tools/spu_pointer_entries.py", elf]).strip()
        if extra:
            cmd += ["--extra-funcs", extra]
        run(cmd, env, ROOT / "cache" / f"lift_spu_{stem}.log")
        return f"[lift_spu] {stem}"

    def jobmods():
        sh = (ROOT / "tools/lift_jobmods.sh").read_text(encoding="utf-8")
        scan = from_script(r"<<'PYEOF'\n(.*?)\nPYEOF\n", sh, "the pointer-table scan").group(1)
        per_module = re.findall(r'export (LBP_JOBMOD_EXTRA_FUNCS_\w+)="\$\{\w+:-([^}]*)\}"', sh)
        if not per_module:
            sys.exit("lift_spu: no per-module entries in tools/lift_jobmods.sh (it changed: update this script)")
        e = dict(env)
        for k, v in per_module:
            e.setdefault(k, v)
        with tempfile.TemporaryDirectory() as t:
            p = Path(t) / "scan.py"
            p.write_text(scan, encoding="utf-8")
            extra = run([py, "-I", p, eboot]).strip()
        e["LBP_JOBMOD_EXTRA_FUNCS"] = ",".join(x for x in (e.get("LBP_JOBMOD_EXTRA_FUNCS", ""), extra) if x)
        dest = spu / "jobmods"
        if dest.exists():
            shutil.rmtree(dest)
        dest.mkdir()
        run([py, kit / "lift_jobmods.py", "--engine-elf", eboot, "--out", dest,
             "--register", dest / "jobmods_register.c", "--symbol-prefix", "hs"], e, ROOT / "cache/lift_jobmods.log")
        return "[lift_spu] jobmods"

    def pm():
        run([py, ROOT / "tools/lift_pm.py", a.toolkit, eboot, spu])
        return "[lift_spu] policy module"

    elfs = [p for p in sorted(images.glob("spu_*.elf")) if want(p.stem.split("_at_")[0])]
    with ThreadPoolExecutor(4) as ex:
        jobs = [ex.submit(image, p) for p in elfs]
        jobs += [ex.submit(f) for n, f in (("pm", pm), ("jobmods", jobmods)) if want(n)]
        for j in jobs:
            print(j.result(), flush=True)
    if elfs:
        run([py, ROOT / "tools/spu_patches.py", spu])
        run([py, kit / "build_spu_workloads.py", "--images", images, "--lifted", spu,
             "--out", spu / "spu_workloads.c", "--constructor", "--skip-lift"])
    print(f"lift_spu: done -> {spu}")


if __name__ == "__main__":
    main()
