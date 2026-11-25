#!/usr/bin/env python3
"""Measure guest flip-request rate from a GCM_FLIPCOUNT probe log.

    tools/fliprate.py cache/probe/run.log --start 180 --end 210

Times are seconds since the first flip, as reported in the log. The runtime
logs only every tenth request after flip 400, so rates use counter differences,
not line counts. The selected samples determine the actual measurement window;
no boundary interpolation is performed. These are guest requests, not displayed
frames. Use frametimes.py on PS3_FTRACE for individual frame-time percentiles.
"""
import argparse
import math
import re
import sys

FLIP = re.compile(r'^\[flip\] (\d+) at (\d+) ms\s*$')


def read_flips(lines):
    """Keep log order and reject resets instead of joining separate runs."""
    previous = None
    for line_number, line in enumerate(lines, 1):
        match = FLIP.match(line)
        if not match:
            continue
        counter, timestamp = map(int, match.groups())
        if previous is not None:
            if counter <= previous[0] or timestamp < previous[1]:
                raise ValueError(
                    f'line {line_number}: flip counter or clock reset; '
                    'use a log containing a single run')
        previous = counter, timestamp
        yield previous


def seconds(value):
    result = float(value)
    if not math.isfinite(result) or result < 0:
        raise argparse.ArgumentTypeError('expected finite, non-negative seconds')
    return result


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('log')
    parser.add_argument('--start', type=seconds, default=0,
                        help='start time in seconds since the first flip')
    parser.add_argument('--end', type=seconds,
                        help='end time in seconds since the first flip (inclusive)')
    args = parser.parse_args(argv)
    if args.end is not None and args.end <= args.start:
        parser.error('--end must be greater than --start')

    first = last = None
    samples = 0
    try:
        with open(args.log) as source:
            for counter, timestamp in read_flips(source):
                if timestamp < args.start * 1000:
                    continue
                if args.end is not None and timestamp > args.end * 1000:
                    continue
                if first is None:
                    first = counter, timestamp
                last = counter, timestamp
                samples += 1
    except (OSError, ValueError) as error:
        print(f'fliprate: {error}', file=sys.stderr)
        return 1
    if samples < 2 or last[1] == first[1]:
        print('fliprate: need at least two samples spanning positive time '
              'in the selected window', file=sys.stderr)
        return 1

    requests = last[0] - first[0]
    duration = (last[1] - first[1]) / 1000
    print(f'guest flip requests: {requests} over {duration:.3f} s '
          f'= {requests / duration:.2f} requests/s')
    print(f'  logged window {first[1] / 1000:.3f}–{last[1] / 1000:.3f} s; '
          f'counters {first[0]}–{last[0]}; {samples} samples')
    return 0


if __name__ == '__main__':
    sys.exit(main())
