#!/usr/bin/env python3
"""Routines an SPU ELF names only in tables of function pointers.

    tools/spu_pointer_entries.py <image.elf> [--lifted <spu_recomp.h>]

Prints them comma-separated, as spu_lifter.py --extra-funcs takes them.

Havok's collide image (spu_0000) calls small virtual methods through tables
in its data: a bare `bi $0` at LS 0x1AD60, `il $3,1; bi $0` at 0x1B3B8. No
branch names them, so the lift had no entry there; each call began in the
SPU interpreter, and the interpreter, having returned, carried on through the
caller (LS 0x3068) and the rest of the collision loop. In chapter 1 that was
most of the frame on all five SPU lanes.

A word counts when it is a 4-aligned address inside an executable segment,
the word in front of that address ends a routine or pads one (`bi $0`, `br`,
nop, lnop) and the one at it does not. No instruction looks like such a word (it
would be a `stop`), and a false hit only splits a lifted function in two.
The heuristic is the Resistance 3 port's tools/extract_jobmods_elf.py
(pointer_table_entries), from the inFAMOUS 2 port. --lifted drops the
addresses an existing lift already has as functions.
"""
import argparse
import re
import struct


def segments(elf):
    phoff = struct.unpack_from(">I", elf, 0x1C)[0]
    phentsize, phnum = struct.unpack_from(">HH", elf, 0x2A)
    for i in range(phnum):
        p_type, off, vaddr, _, filesz, _, flags, _ = struct.unpack_from(">8I", elf, phoff + i * phentsize)
        if p_type == 1 and filesz:
            yield vaddr, elf[off:off + filesz], bool(flags & 1)


def entries(elf):
    ls = bytearray(0x40000)
    code = []
    for vaddr, data, exe in segments(elf):
        ls[vaddr:vaddr + len(data)] = data
        if exe:
            code.append((vaddr, vaddr + len(data)))
    word = lambda a: struct.unpack_from(">I", ls, a)[0]
    filler = lambda w: w == 0x00200000 or (w >> 21) == 0x201      # lnop, nop
    out = set()
    for vaddr, data, _ in segments(elf):
        for at in range(vaddr, vaddr + len(data) - 3, 4):
            w = word(at)
            if w % 4 or not any(lo + 4 <= w < hi for lo, hi in code):
                continue
            before, here = word(w - 4), word(w)
            ends = before == 0x35000000 or (before >> 23) == 0x064      # bi $0, br
            if (ends or filler(before)) and here and not filler(here):
                out.add(w)
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("elf")
    ap.add_argument("--lifted", help="an existing spu_recomp.h: leave out what it already has")
    a = ap.parse_args()
    found = entries(open(a.elf, "rb").read())
    if a.lifted:
        have = {int(x, 16) for x in re.findall(r"spu_func_([0-9A-F]{8})\(", open(a.lifted).read())}
        found -= have
    print(",".join(f"0x{x:X}" for x in sorted(found)))


if __name__ == "__main__":
    main()
