#!/usr/bin/env python3
# Regenerate the placeholder icon: python3 scripts/make_icon.py src-tauri/icons/app-icon.png
# then: npx tauri icon src-tauri/icons/app-icon.png
# An original placeholder (no game art, no logo, no character): an abstract
# emblem of a crimson crescent crossed by three amber slash marks, on an
# ink-black rounded square. Standard library only.
import math, struct, sys, zlib

N = 1024

def rr(px, py, r=200, m=40):
    """Inside the rounded square."""
    x0, y0, x1, y1 = m, m, N - m, N - m
    cx = min(max(px, x0 + r), x1 - r)
    cy = min(max(py, y0 + r), y1 - r)
    return (px - cx) ** 2 + (py - cy) ** 2 <= r * r and x0 <= px <= x1 and y0 <= py <= y1

C1 = (512, 512, 330)          # the crescent's outer circle
C2 = (600, 440, 300)          # the circle cut out of it
SLASHES = [(-120, 15), (0, 22), (120, 15)]   # offset across the diagonal, half width
DIAG = (math.sqrt(0.5), -math.sqrt(0.5))     # bottom-left to top-right

def layer(px, py):
    """The colour at a point, or None for the background."""
    # three slash marks along the diagonal, tapering at both ends
    dx, dy = px - 512, py - 512
    t = dx * DIAG[0] + dy * DIAG[1]          # along
    n = -dx * DIAG[1] + dy * DIAG[0]         # across
    for off, w in SLASHES:
        reach = 360 - abs(off) * 0.8
        if abs(t) <= reach:
            k = abs(t) / reach
            if abs(n - off) <= w * (1 - k ** 3):
                return (236, 178, 84) if abs(n - off) < w * 0.35 * (1 - k ** 3) else (204, 132, 52)
    d1 = math.hypot(px - C1[0], py - C1[1])
    d2 = math.hypot(px - C2[0], py - C2[1])
    if d1 <= C1[2] and d2 > C2[2]:
        return (176, 18, 38) if d1 < C1[2] - 16 else (122, 10, 26)
    return None

S = [(0.25, 0.25), (0.75, 0.25), (0.25, 0.75), (0.75, 0.75)]
rows = []
for y in range(N):
    row = bytearray([0])
    for x in range(N):
        inside = 0
        acc = [0, 0, 0]
        for sx, sy in S:
            px, py = x + sx, y + sy
            if not rr(px, py):
                continue
            inside += 1
            t = py / N
            bg = (int(18 - 10 * t), int(15 - 9 * t), int(16 - 9 * t))   # ink black, darker below
            c = layer(px, py) or bg
            for i in range(3):
                acc[i] += c[i]
        if inside == 0:
            row += b"\0\0\0\0"
            continue
        row += bytes([acc[i] // inside for i in range(3)] + [int(255 * inside / 4)])
    rows.append(bytes(row))

def chunk(t, d):
    return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xFFFFFFFF)

png = (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", N, N, 8, 6, 0, 0, 0))
       + chunk(b"IDAT", zlib.compress(b"".join(rows), 9)) + chunk(b"IEND", b""))
open(sys.argv[1], "wb").write(png)
