"""Exercise the real launcher lock with a disposable fake game and VFS."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import time
import unittest


class RunLockTests(unittest.TestCase):
    def test_lock_survives_exec_and_is_released_on_exit(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            tool_dir = root / 'tools'
            tool_dir.mkdir()
            for name in ('run.sh', 'env.sh'):
                shutil.copy(Path(__file__).parent / name, tool_dir / name)
            mount = tool_dir / 'mount.sh'
            mount.write_text('#!/bin/zsh\nexit 0\n')
            mount.chmod(0o755)
            build = root / 'build' / 'BCUS98132'
            build.mkdir(parents=True)
            game = build / 'HeavenlySwordRecomp'
            game.write_text('#!/usr/bin/env python3\n'
                            'import os,time\nfrom pathlib import Path\n'
                            'Path(os.environ["HS_ROOT"],"ready").touch()\n'
                            'while True: time.sleep(1)\n')
            game.chmod(0o755)
            env = os.environ.copy()
            for name in list(env):
                if name.startswith('HS_') or name in ('PS3_VFS_ROOT', 'HS_WRAP'):
                    env.pop(name, None)
            env['HS_ROOT'] = str(root)
            processes = []
            try:
                for attempt in range(2):
                    ready = root / 'ready'
                    ready.unlink(missing_ok=True)
                    process = subprocess.Popen(['zsh', str(tool_dir / 'run.sh')],
                                               env=env, stdout=subprocess.DEVNULL,
                                               stderr=subprocess.PIPE)
                    processes.append(process)
                    deadline = time.monotonic() + 5
                    while not ready.exists() and process.poll() is None and time.monotonic() < deadline:
                        time.sleep(0.02)
                    self.assertTrue(ready.exists(), 'fake game failed to start')
                    other = subprocess.run(['zsh', str(tool_dir / 'run.sh')],
                                           env=env, capture_output=True, text=True,
                                           timeout=5)
                    self.assertEqual(other.returncode, 2, other.stderr)
                    self.assertIn('outro jogo/probe', other.stderr)
                    process.terminate()
                    process.communicate(timeout=5)
            finally:
                for process in processes:
                    if process.poll() is None:
                        process.kill()
                    process.communicate(timeout=5)


if __name__ == '__main__':
    unittest.main()
