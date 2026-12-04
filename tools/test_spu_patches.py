"""Checks for tools/spu_patches.py on synthetic sources; no game data needed."""
import contextlib
import io
from pathlib import Path
import tempfile
import unittest

import spu_patches


class SpuPatchTests(unittest.TestCase):
    def tree(self, folder, body):
        for name, image, fname, old, new, earlier in spu_patches.PATCHES:
            d = Path(folder) / image
            d.mkdir(parents=True, exist_ok=True)
            (d / fname).write_text(body(old))
        return folder

    def run_patches(self, folder, *flags):
        out, err = io.StringIO(), io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
            rc = spu_patches.main([str(folder), *flags])
        return rc, out.getvalue(), err.getvalue()

    def text(self, folder):
        name, image, fname, old, new, earlier = spu_patches.PATCHES[0]
        return (Path(folder) / image / fname).read_text()

    def test_applies_once_and_is_idempotent(self):
        with tempfile.TemporaryDirectory() as folder:
            self.tree(folder, lambda old: "/* before */\n" + old + "\n/* after */\n")
            rc, out, err = self.run_patches(folder)
            self.assertEqual(rc, 0, err)
            self.assertIn("applied", out)
            patched = self.text(folder)
            self.assertIn("spu_patches.py slot_rereq", patched)
            self.assertIn("/* before */", patched)
            self.assertIn("/* after */", patched)
            rc, out, err = self.run_patches(folder)
            self.assertEqual(rc, 0, err)
            self.assertIn("already applied", out)
            self.assertEqual(self.text(folder), patched)

    def test_check_changes_nothing(self):
        with tempfile.TemporaryDirectory() as folder:
            self.tree(folder, lambda old: old)
            before = self.text(folder)
            rc, out, err = self.run_patches(folder, "--check")
            self.assertEqual(rc, 0, err)
            self.assertIn("would apply", out)
            self.assertEqual(self.text(folder), before)

    def test_missing_or_repeated_block_fails(self):
        for body in (lambda old: "/* the lifter moved it */\n", lambda old: old + "\n" + old):
            with tempfile.TemporaryDirectory() as folder:
                self.tree(folder, body)
                rc, out, err = self.run_patches(folder)
                self.assertEqual(rc, 1)
                self.assertIn("expected once", err)

    def test_missing_image_fails(self):
        with tempfile.TemporaryDirectory() as folder:
            rc, out, err = self.run_patches(folder)
            self.assertEqual(rc, 1)
            self.assertIn("missing", err)

    def test_upgrades_a_tree_patched_by_an_earlier_version(self):
        earlier = spu_patches.PATCHES[0][5][0]
        with tempfile.TemporaryDirectory() as folder:
            self.tree(folder, lambda old: "/* before */\n" + earlier + "\n/* after */\n")
            rc, out, err = self.run_patches(folder)
            self.assertEqual(rc, 0, err)
            self.assertIn("applied", out)
            patched = self.text(folder)
            self.assertIn("spurs_port_request_lost", patched)
            self.assertNotIn("cntvct_el0", patched)
            self.assertIn("/* before */", patched)

    def test_fix_is_on_unless_disabled(self):
        new = spu_patches.PATCHES[0][4]
        self.assertIn('HS_SLOT_REREQ', new)
        self.assertIn("e[0] == '0'", new)        # only HS_SLOT_REREQ=0 turns it off
        self.assertIn("spurs_port_request_lost(10u", new)   # asks only when lost
        self.assertNotIn("cntvct_el0", new)                  # no blind timer


if __name__ == "__main__":
    unittest.main()
