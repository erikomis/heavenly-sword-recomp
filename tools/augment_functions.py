#!/usr/bin/env python3
"""Add function entries the loader's OPD walk misses, before lifting.

    augment_functions.py EBOOT.elf functions.json jumptables.txt out.json

Three kinds of entry are added, and the function list is split at each:

1. TOC-switch stubs. Heavenly Sword's EBOOT has six TOCs. A call from code
   on one TOC to code on another goes through a linker stub

       std   r2,40(r1)
       addis r2,r2,hi
       addi  r2,r2,lo
       b     target

   and the caller reloads r2 with `ld r2,40(r1)` afterwards. Stubs the lifter
   never saw as a function are dropped as "bl -> non-code": the call does not
   happen and the caller then reloads r2 from a slot nobody wrote. The first
   one, at 0x10200 (just before the .init function at 0x10210, outside every
   OPD range), is the call from .init into the static constructors: with it
   dropped, r2 came back as another module's TOC and every TOC-relative
   global in the CRT read the null page. Every such stub becomes a function.

2. Jump-table case targets (from the Afro Samurai port). The lifter resolves a
   `switch` only over the cases inside the function it lifted, and may cut a
   large function where another branch target begins; a case past that cut
   needs a lifted FUNCTION at its address or the indirect call is dropped.
   Tables are found automatically (GCC's PPC64 pattern, through any of the
   module's TOCs) or listed in jumptables.txt:
       <r2 offset of the module TOC slot> <module offset of the table pointer> <entries> [toc]

3. Single entries, listed in jumptables.txt as `entry <hex address>`.
"""
import json
import struct
import sys


def load_elf(path):
    e = open(path, "rb").read()
    ph = struct.unpack(">Q", e[32:40])[0]
    phs, phn = struct.unpack(">HH", e[54:58])
    segs = [struct.unpack(">IIQQQQQQ", e[ph + i * phs:ph + i * phs + 56]) for i in range(phn)]

    def r32(va):
        for kind, _, off, v, _, fs, _, _ in segs:
            if kind == 1 and v <= va < v + fs:
                return struct.unpack(">I", e[off + va - v:off + va - v + 4])[0]
        raise KeyError(va)

    # The executable PT_LOAD (PF_X); the code is read from its file bytes.
    text = next(s for s in segs if s[0] == 1 and (s[1] & 1))
    _, _, off, lo, _, fs, _, _ = text
    words = struct.unpack(">%dI" % (fs // 4), e[off:off + fs - fs % 4])
    return r32, lo, lo + fs, words


def simm16(x):
    x &= 0xFFFF
    return x - 0x10000 if x & 0x8000 else x


def toc_stubs(lo, words):
    """Addresses of `std r2,40(r1); addis r2,r2,X; addi r2,r2,Y; b T`."""
    out = []
    for i in range(len(words) - 3):
        if words[i] != 0xF8410028:                 # std r2,40(r1)
            continue
        a, b, c = words[i + 1:i + 4]
        if (a >> 16) == 0x3C42 and (b >> 16) == 0x3842 and (c >> 26) == 18 and (c & 3) == 0:
            out.append(lo + 4 * i)
    return out


def auto_tables(r32, lo, hi, words, tocs):
    """GCC PPC64 jump tables: within a few dozen instructions before a bctr,
    `lwz rM,k(r2)` (module TOC slot) ... `lwz rT,d(rM)` (table base) ...,
    bounded by the nearest `cmplwi crN,rX,imm`. Every TOC is tried; a table
    counts only if all its targets land in the text segment."""
    found = {}
    for i, x in enumerate(words):
        if x != 0x4E800420:          # bctr
            continue
        lo_i = max(0, i - 48)
        imm = None
        for j in range(i - 1, lo_i, -1):
            y = words[j]
            if (y >> 26) == 10 and ((y >> 21) & 1) == 0:
                imm = y & 0xFFFF
                break
        if imm is None:
            continue
        cands = []
        for j in range(i - 1, lo_i, -1):
            y = words[j]
            if (y >> 26) != 32:
                continue
            rm, d = (y >> 16) & 31, simm16(y)
            for k in range(j - 1, max(0, j - 400), -1):
                z = words[k]
                if (z >> 26) == 32 and ((z >> 16) & 31) == 2 and ((z >> 21) & 31) == rm:
                    for toc in tocs:
                        try:
                            cands.append(r32((r32((toc + simm16(z)) & 0xFFFFFFFF) + d) & 0xFFFFFFFF))
                        except KeyError:
                            pass
                    break
        for table in cands:
            try:
                offs = [r32(table + 4 * c) for c in range(imm + 1)]
            except KeyError:
                continue
            tg = [(table + (o - (1 << 32) if o & 0x80000000 else o)) & 0xFFFFFFFF for o in offs]
            if all(lo <= t < hi and not (t & 3) for t in tg):
                found[table] = tg
                break
    return found


def main():
    eboot, funcs_path, tables_path, out_path = sys.argv[1:5]
    r32, lo, hi, words = load_elf(eboot)
    funcs = json.load(open(funcs_path))
    tocs = sorted({int(str(f["toc"]), 0) for f in funcs if f.get("toc")})
    targets = set()

    stubs = toc_stubs(lo, words)
    targets.update(stubs)
    print(f"[augment] {len(stubs)} TOC-switch stub(s) in 0x{lo:X}..0x{hi:X} ({len(tocs)} TOCs)")

    # Only tables whose cases span at least MIN_SPAN bytes: those are the ones
    # that run past where the lifter cuts a function.
    MIN_SPAN = 0x1000
    used = 0
    for table, tg in auto_tables(r32, lo, hi, words, tocs).items():
        if max(tg) - min(tg) < MIN_SPAN:
            continue
        used += 1
        targets.update(tg)
    print(f"[augment] auto-detected jump tables used: {used} (span >= 0x{MIN_SPAN:X})")

    for line in open(tables_path):
        line = line.split("#", 1)[0].strip()
        if not line:
            continue
        parts = line.split()
        if parts[0] == "entry":
            targets.add(int(parts[1], 16))
            continue
        toc_off, mod_off, count = (int(x, 16) for x in parts[:3])
        toc = int(parts[3], 16) if len(parts) > 3 else tocs[0]
        toc_off = toc_off - (1 << 32) if toc_off > 0x7FFFFFFF else toc_off
        mod_off = mod_off - (1 << 32) if mod_off > 0x7FFFFFFF else mod_off
        table = r32((r32((toc + toc_off) & 0xFFFFFFFF) + mod_off) & 0xFFFFFFFF)
        for i in range(count):
            off = r32(table + 4 * i)
            off = off - (1 << 32) if off & 0x80000000 else off
            targets.add((table + off) & 0xFFFFFFFF)
        print(f"[augment] table 0x{table:08X}: {count} entries")

    starts = {int(str(f["start"]), 0) for f in funcs}
    new = sorted(t for t in targets - starts if lo <= t < hi)
    out = []
    covered = set()
    for f in funcs:
        s, e = int(str(f["start"]), 0), int(str(f["end"]), 0)
        cuts = [t for t in new if s < t < e]
        covered.update(cuts)
        if not cuts:
            out.append(f)
            continue
        bounds = [s, *cuts, e]
        for a, b in zip(bounds, bounds[1:]):
            g = dict(f)
            g["start"], g["end"] = hex(a), hex(b)
            if a != s:
                g.pop("opd", None)       # interior entries have no descriptor
            out.append(g)
    # Entries outside every listed function (the stub at 0x10200): a function
    # of their own, up to the next known start, on the TOC of the code after.
    ordered = sorted(out, key=lambda f: int(str(f["start"]), 0))
    begins = [int(str(f["start"]), 0) for f in ordered]
    import bisect
    loose = [t for t in new if t not in covered]
    for t in loose:
        k = bisect.bisect_right(begins, t)
        end = begins[k] if k < len(begins) else hi
        nxt = ordered[k] if k < len(ordered) else ordered[-1]
        g = {"start": hex(t), "end": hex(min(end, t + 16) if t in stubs else end)}
        if nxt.get("toc"):
            g["toc"] = nxt["toc"]
        out.append(g)
    out.sort(key=lambda f: int(str(f["start"]), 0))
    json.dump(out, open(out_path, "w"), indent=0)
    print(f"[augment] {len(new)} new function start(s) ({len(loose)} outside any function); "
          f"{len(funcs)} -> {len(out)} entries")


if __name__ == "__main__":
    main()
