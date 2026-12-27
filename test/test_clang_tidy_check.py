"""Tests for the changed-line scoping in bin/clang-tidy-check."""

import importlib.machinery
import importlib.util
import json
import os
import shlex
import subprocess
import tempfile
import unittest
from pathlib import Path
from unittest import mock

SCRIPT = Path(__file__).resolve().parents[1] / "bin" / "clang-tidy-check"
loader = importlib.machinery.SourceFileLoader("clang_tidy_check", str(SCRIPT))
spec = importlib.util.spec_from_loader("clang_tidy_check", loader)
tidy = importlib.util.module_from_spec(spec)
loader.exec_module(tidy)


class ChangedLinesTest(unittest.TestCase):
    """Runs the real git commands in a scratch repository."""

    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name)
        # A git hook's GIT_DIR would point these commands at the real repository.
        environment = {key: value for key, value in os.environ.items() if not key.startswith("GIT_")}
        patched = mock.patch.dict(os.environ, environment, clear=True)
        patched.start()
        self.addCleanup(patched.stop)
        original_root = tidy.ROOT
        self.addCleanup(setattr, tidy, "ROOT", original_root)
        tidy.ROOT = str(self.root)

        self.git("init", "--quiet", "--initial-branch=develop")
        self.write("lib/A.cpp", "one\ntwo\nthree\nfour\n")
        self.write("lib/Gone.cpp", "one\n")
        self.commit("upstream 1")
        self.git("branch", "upstream")
        self.git("checkout", "--quiet", "-b", "fork")

    def git(self, *args):
        identity = ["-c", "user.name=t", "-c", "user.email=t@example.com", "-c", "commit.gpgsign=false"]
        subprocess.run(["git", *identity, *args], cwd=self.root, check=True, capture_output=True)

    def write(self, path, text):
        target = self.root / path
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_text(text, encoding="utf-8")

    def commit(self, message):
        self.git("add", "-A")
        self.git("commit", "--quiet", "-m", message)

    def changed(self):
        entries = json.loads(tidy.line_filter(tidy.upstream_base("upstream")))
        return {entry["name"]: entry["lines"] for entry in entries if not entry["name"].startswith("/../")}

    def test_reports_changed_and_added_lines_only(self):
        self.write("lib/A.cpp", "one\nTWO\nthree\nfour\nfive\nsix\n")
        self.write("lib/New.h", "a\nb\n")
        (self.root / "lib/Gone.cpp").unlink()
        self.commit("fork")
        self.assertEqual(self.changed(), {"/lib/A.cpp": [[2, 2], [5, 6]], "/lib/New.h": [[1, 2]]})

    def test_names_cover_headers_included_through_a_parent_directory(self):
        reported = "/repo/test/../src/util/../store/Entry.h"
        self.assertTrue(any(reported.endswith(name) for name in tidy.filter_names("src/store/Entry.h")))
        self.assertFalse(any(reported.endswith(name) for name in tidy.filter_names("src/other/Entry.h")))

    def test_a_pure_deletion_leaves_nothing_to_report(self):
        self.write("lib/A.cpp", "one\nfour\n")
        self.commit("fork")
        self.assertEqual(tidy.line_filter(tidy.upstream_base("upstream")), "[]")

    def test_includes_uncommitted_edits_and_skips_other_files(self):
        self.write("lib/A.cpp", "ONE\ntwo\nthree\nfour\n")
        self.write("lib/miniz/miniz.c", "vendored\n")
        self.write("notes.md", "text\n")
        self.git("add", "-A")
        self.assertEqual(self.changed(), {"/lib/A.cpp": [[1, 1]]})

    def test_merged_upstream_changes_are_not_the_forks(self):
        self.write("lib/New.h", "a\n")
        self.commit("fork")
        self.git("checkout", "--quiet", "upstream")
        self.write("lib/A.cpp", "zero\none\ntwo\nthree\nfour\n")
        self.commit("upstream 2")
        self.git("checkout", "--quiet", "fork")
        self.assertEqual(self.changed(), {"/lib/New.h": [[1, 1]]})
        self.git("merge", "--quiet", "--no-commit", "upstream")
        self.assertEqual(self.changed(), {"/lib/New.h": [[1, 1]]})
        self.commit("merge")
        self.assertEqual(self.changed(), {"/lib/New.h": [[1, 1]]})

    def test_a_filter_longer_than_one_argument_still_runs(self):
        lines = json.dumps([{"name": f"/lib/File{i}.cpp", "lines": [[1, 2]]} for i in range(5000)])
        self.assertGreater(len(lines), 128 * 1024)
        saved = tidy.write_line_filter(str(self.root), lines)
        self.assertEqual(shlex.split(Path(saved).read_text(encoding="utf-8")), [f"--line-filter={lines}"])
        _, code, out, _ = tidy.run_one("echo", "db", "A.cpp", False, saved)
        self.assertEqual((code, out.split()[0]), (0, f"@{saved}"))


if __name__ == "__main__":
    unittest.main()
