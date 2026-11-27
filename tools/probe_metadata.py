#!/usr/bin/env python3
"""Record a probe's binary identity without reading game data or credentials."""
import argparse
from datetime import datetime, timezone
import hashlib
import json
import os
from pathlib import Path
import subprocess

SETTINGS = {
    'PAD_SCRIPT', 'PAD_STICK', 'PAD_CLOCK', 'PROBE_SNAP', 'GCM_FLIPCOUNT',
    'GCM_WAITFLIP_PPU', 'SPU_MFC_LOOKUP_CACHE', 'SPU_INTERP_STATS',
    'PS3_FRAMEGEN', 'PS3_RES_SCALE', 'PS3_AA', 'SPU_FLOAT_RZ',
    'PS3_FRAMECLOCK_US', 'PS3_VBLANK_US', 'HS_GAME_SPEED', 'HS_PRESENT_TWICE',
    'GCM_PUT_DOORBELL', 'PS3RECOMP_GCM_SPU_PUT_KICK',
    'PS3RECOMP_GCM_PPU_PUT_KICK',
    'PS3RECOMP_RSX_PRESENT_THREAD', 'PS3RECOMP_RSX_PRESENT_THREAD_DEPTH',
    'PS3RECOMP_SPURS_READY_NOLOCK', 'PS3RECOMP_SPU_TASK_POOL',
    'PS3RECOMP_WORKER_QOS',
    'PS3_SHADER_TIMING', 'RSX_WALKER_PROF', 'RSX_WALKER_PROF_TRIGGER',
    'RSX_WALKER_PROF_SECONDS',
    'PS3_VERBOSE', 'PS3_AUDIO_MUTE', 'PS3_FTRACE', 'PS3_FTRACE_CAP',
    'PS3_FTRACE_MIN_US', 'PS3_FTRACE_MERGE_US',
    'PS3RECOMP_METAL_HEADLESS', 'PS3RECOMP_METAL_FRAME_DUMP',
    'PS3RECOMP_METAL_FRAME_DUMP_EVERY',
}


def checkout(path):
    """Describe the checkout at probe start, not the binary's build inputs."""
    def git(*args):
        result = subprocess.run(['git', '-C', str(path), *args],
                                capture_output=True, text=True)
        return result.stdout.strip() if result.returncode == 0 else None
    head = git('rev-parse', 'HEAD')
    changes = git('status', '--porcelain', '--untracked-files=no')
    return {'head': head, 'tracked_changes': bool(changes) if changes is not None else None}


def binary_identity(path):
    digest = hashlib.sha256()
    with path.open('rb') as binary:
        before = os.fstat(binary.fileno())
        for chunk in iter(lambda: binary.read(1024 * 1024), b''):
            digest.update(chunk)
        after = os.fstat(binary.fileno())
    if (before.st_size, before.st_mtime_ns) != (after.st_size, after.st_mtime_ns):
        raise ValueError('executable changed while hashing; wait for the build')
    return {'path': str(path), 'sha256': digest.hexdigest(),
            'size_bytes': after.st_size, 'mtime_ns': after.st_mtime_ns}


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--label', required=True)
    parser.add_argument('--seconds', type=int, required=True)
    parser.add_argument('--out', type=Path, required=True)
    parser.add_argument('overrides', nargs=argparse.REMAINDER)
    args = parser.parse_args(argv)
    root = Path(os.environ['HS_ROOT'])
    executable = Path(os.environ['HS_BUILD']) / 'HeavenlySwordRecomp'
    settings = {name: os.environ[name] for name in SETTINGS if name in os.environ}
    for item in args.overrides:
        name, separator, value = item.partition('=')
        if separator and name in SETTINGS:
            settings[name] = value
    result = {
        'label': args.label,
        'recorded_at_utc': datetime.now(timezone.utc).isoformat(),
        'requested_duration_s': args.seconds,
        'binary': binary_identity(executable),
        'checkout_at_start': checkout(root),
        'toolkit_checkout_at_start': checkout(Path(os.environ['PS3RECOMP_DIR'])),
        'settings': settings,
        'note': 'Checkout state at launch does not prove which sources built the binary. '
                'Settings contain explicit overrides, not internal runtime defaults.',
    }
    args.out.write_text(json.dumps(result, indent=2, sort_keys=True) + '\n')


if __name__ == '__main__':
    main()
