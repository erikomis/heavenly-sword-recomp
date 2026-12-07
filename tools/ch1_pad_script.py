#!/usr/bin/env python3
"""Print a PAD_SCRIPT that takes a New Game (no autosave) into chapter 1.

    PAD_SCRIPT="$(tools/ch1_pad_script.py)" tools/probe.sh ch1 600

New Game does not start chapter 1. It plays the opening movie and the
prologue battle, and only then shows the menu with CHAPTER SELECT on top;
there CROSS opens the chapter wheel, already on CHAPTER ONE, and a second
CROSS starts it. The menu's arrival moves by tens of seconds from run to run
(about 270 s in one probe, past 295 s in the next), so fixed presses at
fixed times either land in a cutscene or leave the menu waiting forever, as
the old ch1fps probe did. CROSS is instead pulsed every few seconds across
the whole window: on a cutscene it skips, on the menu and the wheel it takes
the default, which is the way in, and in the chapter's opening tutorial it
is a harmless attack. Chapter 1 play ("The Art of Battle") was on screen by
420 s in ch1nav1 (2026-12-04).

Measure only after the window ends, and look at the frame dumps first.
"""
import argparse

CROSS = 0x4000
NEW_GAME = [34, 38, 46]   # title screen -> New Game -> confirm (AGENTS.md)


def script(start, end, every):
    presses = NEW_GAME + list(range(start, end + 1, every))
    return ','.join(f'{t}:0x{CROSS:04x},{t + 1}:0x0' for t in presses)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--from', dest='start', type=int, default=250, help='first pulse, s (default 250)')
    ap.add_argument('--to', dest='end', type=int, default=400, help='last pulse, s (default 400)')
    ap.add_argument('--every', type=int, default=5, help='seconds between pulses (default 5)')
    a = ap.parse_args()
    if a.every < 2 or a.start <= NEW_GAME[-1] + 1 or a.end < a.start:
        ap.error('need --every >= 2 and 47 < --from <= --to')
    print(script(a.start, a.end, a.every))


if __name__ == '__main__':
    main()
