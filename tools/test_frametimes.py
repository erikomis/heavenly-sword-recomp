"""Locate frame pacing spikes in synthetic captures without game data."""
import contextlib
import io
from pathlib import Path
import tempfile
import unittest

import frametimes


class FrameTimesTests(unittest.TestCase):
    def run_trace(self, *args):
        with tempfile.TemporaryDirectory() as folder:
            trace = Path(folder) / 'trace.ft'
            timestamps = (1000000, 1030000, 1180000, 1210000, 1510000)
            trace.write_text('# synthetic capture\nT 1 main\n' + ''.join(
                f'10 1 0 0 {stamp - 1000} {stamp}\n'
                for stamp in timestamps))
            out = io.StringIO()
            with contextlib.redirect_stdout(out):
                result = frametimes.main([str(trace), *args])
            self.assertEqual(result, 0)
            return out.getvalue()

    def test_largest_stall_is_first_and_limit_is_applied(self):
        output = self.run_trace('--worst', '1')
        self.assertIn('intervals >= 100.00 ms: 2', output)
        self.assertIn('300.00 ms at 0.210000–0.510000 s', output)
        self.assertNotIn('150.00 ms at', output)

    def test_skip_preserves_original_capture_origin(self):
        output = self.run_trace('--skip', '0.18', '--worst', '5')
        self.assertIn('intervals >= 100.00 ms: 1', output)
        self.assertIn('300.00 ms at 0.210000–0.510000 s', output)

    def test_threshold_includes_boundary_and_zero_matches(self):
        self.assertIn('intervals >= 150.00 ms: 2',
                      self.run_trace('--worst', '5', '--stall-ms', '150'))
        self.assertIn('intervals >= 400.00 ms: 0',
                      self.run_trace('--worst', '5', '--stall-ms', '400'))

    def test_default_output_has_no_stall_listing(self):
        self.assertNotIn('intervals >=', self.run_trace())

    def test_sixty_fps_target_counts_short_hitches(self):
        output = self.run_trace('--target-fps', '59.94')
        self.assertIn('> 25 ms (1.5x a 60 fps frame): 4 (100.00%)', output)
        self.assertIn('> 33 ms (2.0x a 60 fps frame): 2 (50.00%)', output)
        self.assertIn('> 50 ms (1.5x a 30 fps frame): 2 (50.00%)', self.run_trace())

    def test_invalid_diagnostic_options(self):
        for args in (('--worst', '-1'), ('--stall-ms', 'nan'),
                     ('--stall-ms', '0'), ('--skip', '-1'),
                     ('--target-fps', '0'), ('--target-fps', 'nan'),
                     ('--target-fps', 'inf')):
            with self.subTest(args=args), contextlib.redirect_stderr(io.StringIO()):
                with self.assertRaises(SystemExit) as raised:
                    frametimes.main(['unused.ft', *args])
                self.assertEqual(raised.exception.code, 2)


if __name__ == '__main__':
    unittest.main()
