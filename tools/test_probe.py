"""Test probe status and provenance with a fake runner, never the game."""
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest


class ProbeTests(unittest.TestCase):
    def test_runner_status_metadata_and_empty_dumps(self):
        with tempfile.TemporaryDirectory() as folder:
            root = Path(folder)
            tools = root / 'tools'
            tools.mkdir()
            for name in ('probe.sh', 'env.sh', 'probe_metadata.py'):
                shutil.copy(Path(__file__).parent / name, tools / name)
            runner = tools / 'run.sh'
            runner.write_text('#!/bin/zsh\necho fake-runner\nexit "$PROBE_FAKE_EXIT"\n')
            runner.chmod(0o755)
            commands = root / 'bin'
            commands.mkdir()
            caffeinate = commands / 'caffeinate'
            caffeinate.write_text('#!/bin/zsh\nshift\nexec "$@"\n')
            caffeinate.chmod(0o755)
            build = root / 'fake-build'
            build.mkdir()
            binary = build / 'HeavenlySwordRecomp'
            binary.write_bytes(b'synthetic executable identity')
            env = os.environ.copy()
            env.update(HS_ROOT=str(root), HS_BUILD=str(build),
                       PS3RECOMP_DIR=str(root / 'no-toolkit'), PY=sys.executable,
                       PATH=str(commands) + os.pathsep + env['PATH'],
                       PRIVATE_TOKEN='never-record-this', PS3_AUDIO_MUTE='0')
            for code in (0, 2, 7):
                with self.subTest(code=code):
                    env['PROBE_FAKE_EXIT'] = str(code)
                    result = subprocess.run(
                        ['zsh', str(tools / 'probe.sh'), 'fixture', '30',
                         'PS3_AUDIO_MUTE=0', 'PAD_SCRIPT=34:0x4000',
                         'PS3_FRAMEGEN=off', 'PS3RECOMP_WORKER_QOS=2',
                         'PRIVATE_TOKEN=also-never-record-this'],
                        env=env, capture_output=True, text=True, timeout=10)
                    self.assertEqual(result.returncode, code, result.stderr)
                    self.assertIn(f'exited rc={code}', result.stdout)
                    self.assertIn('0 frame dumps', result.stdout)
                    self.assertNotIn('no matches found', result.stderr)
                    metadata = root / 'cache/probe/fixture.meta.json'
                    raw = metadata.read_text()
                    record = json.loads(raw)
                    self.assertEqual(record['binary']['sha256'],
                                     hashlib.sha256(binary.read_bytes()).hexdigest())
                    self.assertEqual(record['settings']['PS3_AUDIO_MUTE'], '0')
                    self.assertEqual(record['settings']['PS3RECOMP_METAL_HEADLESS'], '1')
                    self.assertEqual(record['settings']['PAD_SCRIPT'], '34:0x4000')
                    self.assertEqual(record['settings']['PS3_FRAMEGEN'], 'off')
                    self.assertEqual(record['settings']['PS3RECOMP_WORKER_QOS'], '2')
                    self.assertNotIn('PRIVATE_TOKEN', raw)
                    self.assertNotIn('never-record-this', raw)


if __name__ == '__main__':
    unittest.main()
