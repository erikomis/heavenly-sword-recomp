"""Regression checks for sparse GCM_FLIPCOUNT logs; no game data needed."""
import contextlib
import io
from pathlib import Path
import tempfile
import unittest

import fliprate


class FlipRateTests(unittest.TestCase):
    def run_log(self, text, *args):
        with tempfile.TemporaryDirectory() as folder:
            log = Path(folder) / 'probe.log'
            log.write_text(text)
            out, err = io.StringIO(), io.StringIO()
            with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
                result = fliprate.main([str(log), *args])
            return result, out.getvalue(), err.getvalue()

    def test_sparse_counters_and_window(self):
        result, out, err = self.run_log(
            '[flip] 400 at 0 ms\nother log output\n'
            '[flip] 410 at 1000 ms\n[flip] 420 at 2000 ms\n'
            '[flip] 430 at 3000 ms\n', '--start', '1', '--end', '2')
        self.assertEqual(result, 0, err)
        self.assertIn('10 over 1.000 s = 10.00 requests/s', out)
        self.assertIn('counters 410–420; 2 samples', out)

    def test_counter_and_clock_resets(self):
        for second in ('[flip] 1 at 1100 ms', '[flip] 420 at 900 ms'):
            with self.subTest(second=second):
                result, _, err = self.run_log('[flip] 410 at 1000 ms\n' + second)
                self.assertEqual(result, 1)
                self.assertIn('reset', err)

    def test_missing_or_zero_duration_samples(self):
        for text in ('unrelated log\n', '[flip] 1 at 0 ms\n',
                     '[flip] 1 at 0 ms\n[flip] 2 at 0 ms\n'):
            with self.subTest(text=text):
                result, _, err = self.run_log(text)
                self.assertEqual(result, 1)
                self.assertIn('positive time', err)

    def test_same_millisecond_requests_are_counted(self):
        result, out, err = self.run_log(
            '[flip] 1 at 0 ms\n[flip] 2 at 0 ms\n[flip] 3 at 100 ms\n')
        self.assertEqual(result, 0, err)
        self.assertIn('20.00 requests/s', out)

    def test_invalid_windows(self):
        for args in (('--start', '-1'), ('--start', 'nan'),
                     ('--end', 'inf'), ('--start', '2', '--end', '1')):
            with self.subTest(args=args), contextlib.redirect_stderr(io.StringIO()):
                with self.assertRaises(SystemExit) as raised:
                    fliprate.main(['unused.log', *args])
                self.assertEqual(raised.exception.code, 2)


if __name__ == '__main__':
    unittest.main()
