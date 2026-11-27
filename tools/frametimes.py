#!/usr/bin/env python3
"""Frame-time percentiles from a PS3_FTRACE timeline.

    tools/frametimes.py <trace.txt> [--kind present|flip] [--skip S]
        [--worst N] [--stall-ms MS] [--target-fps FPS]

PS3_FTRACE=<start s>:<seconds>:<path> (the toolkit's include/ps3emu/ps3_ftrace.h)
records a PRESENT span each time the host shows a guest frame and a FLIP_REQ
instant each time the title asks for a flip. The intervals between successive
events are the frame times; this prints their count, mean, p50/p95/p99/max
and how many exceed 1.5x and 2x the target frame interval (default 29.97 fps).
Use --target-fps 59.94 for the chapter 1 performance target. --skip drops
the first S seconds of the window (a scene change, a load). --worst lists
the N longest intervals at or above --stall-ms (default 100 ms), with times
relative to the first event in the original capture. These locate hitches;
they do not by themselves identify their cause.
"""
import argparse
import math
import statistics
import sys

KINDS = {'present': 10, 'flip': 9}


def pct(sorted_vals, q):
    if not sorted_vals:
        return float('nan')
    i = min(len(sorted_vals) - 1, max(0, int(round(q / 100.0 * (len(sorted_vals) - 1)))))
    return sorted_vals[i]


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('trace')
    ap.add_argument('--kind', choices=KINDS, default='present')
    ap.add_argument('--skip', type=float, default=0.0, help='seconds to drop at the start')
    ap.add_argument('--worst', type=int, default=0,
                    help='list up to N longest intervals at or above --stall-ms')
    ap.add_argument('--stall-ms', type=float, default=100.0,
                    help='minimum interval to list with --worst (default 100 ms)')
    ap.add_argument('--target-fps', type=float, default=29.97,
                    help='target rate for the 1.5x/2x interval counts (default 29.97)')
    a = ap.parse_args(argv)
    if not math.isfinite(a.target_fps) or a.target_fps <= 0:
        ap.error('--target-fps must be finite and positive')
    target_ms = 1000.0 / a.target_fps
    if a.worst < 0:
        ap.error('--worst must be non-negative')
    if not math.isfinite(a.stall_ms) or a.stall_ms <= 0:
        ap.error('--stall-ms must be finite and positive')
    if not math.isfinite(a.skip) or a.skip < 0:
        ap.error('--skip must be finite and non-negative')
    kind = KINDS[a.kind]
    ts = []
    with open(a.trace) as f:
        for line in f:
            if line[0] in '#T':
                continue
            p = line.split()
            if len(p) == 6 and int(p[0]) == kind:
                ts.append(float(p[5] if kind == 10 else p[4]))
    ts.sort()
    origin = ts[0] if ts else 0
    if ts:
        ts = [t for t in ts if t >= ts[0] + a.skip * 1e6]
    if len(ts) < 3:
        print('frametimes: fewer than 3 %s events in %s' % (a.kind, a.trace), file=sys.stderr)
        return 1
    d = [(b - x) / 1000.0 for x, b in zip(ts, ts[1:])]
    s = sorted(d)
    span = (ts[-1] - ts[0]) / 1e6
    print('%s: %d frames over %.1f s = %.2f fps' % (a.kind, len(d), span, len(d) / span))
    print('  mean %.2f ms  p50 %.2f  p95 %.2f  p99 %.2f  max %.2f  stdev %.2f'
          % (statistics.mean(d), pct(s, 50), pct(s, 95), pct(s, 99), s[-1], statistics.pstdev(d)))
    for k in (1.5, 2.0):
        n = sum(1 for x in d if x > k * target_ms)
        print('  > %.0f ms (%.1fx a %.0f fps frame): %d (%.2f%%)'
              % (k * target_ms, k, a.target_fps, n, 100.0 * n / len(d)))
    if a.worst:
        stalls = [(duration, start, end)
                  for duration, start, end in zip(d, ts, ts[1:])
                  if duration >= a.stall_ms]
        print('  intervals >= %.2f ms: %d; times relative to first captured %s'
              % (a.stall_ms, len(stalls), a.kind))
        for duration, start, end in sorted(stalls, reverse=True)[:a.worst]:
            print('    %.2f ms at %.6f–%.6f s'
                  % (duration, (start - origin) / 1e6, (end - origin) / 1e6))
    return 0


if __name__ == '__main__':
    sys.exit(main())
