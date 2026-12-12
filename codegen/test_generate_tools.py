#!/usr/bin/env python3
"""generate_tools.py --check: green on the tree as committed, red on a one-byte change to the vendored list or the C++.

Each case copies the generator, the pin, the vendored list and the generated C++ into a temporary tree of the same
shape and runs --check there, so the repo's own files are never touched.

    python codegen/test_generate_tools.py
"""

from __future__ import annotations

import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
FILES = (
    "codegen/generate_tools.py",
    "codegen/tools-pin.json",
    "codegen/tools/tools.json",
    "Plugin/OnlyWorlds/Core/Private/OWTools.generated.cpp",
)


class CheckTest(unittest.TestCase):
    def setUp(self) -> None:
        self._dir = tempfile.TemporaryDirectory(prefix="l773-tools-")
        self.tree = Path(self._dir.name)
        for rel in FILES:
            (self.tree / rel).parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(ROOT / rel, self.tree / rel)

    def tearDown(self) -> None:
        self._dir.cleanup()

    def check(self) -> subprocess.CompletedProcess[str]:
        return subprocess.run(
            [sys.executable, str(self.tree / "codegen" / "generate_tools.py"), "--check"],
            capture_output=True, text=True, cwd=str(self.tree),
        )

    def flip(self, rel: str, needle: bytes, to: bytes) -> None:
        path = self.tree / rel
        data = path.read_bytes()
        self.assertIn(needle, data)
        path.write_bytes(data.replace(needle, to, 1))

    def test_the_committed_tree_is_green(self) -> None:
        run = self.check()
        self.assertEqual(run.returncode, 0, run.stderr)

    def test_one_byte_in_the_vendored_list_is_red(self) -> None:
        self.flip("codegen/tools/tools.json", b'"Atlas"', b'"Atlaz"')
        run = self.check()
        self.assertEqual(run.returncode, 1)
        self.assertIn("the pin says", run.stderr)

    def test_one_byte_in_the_generated_table_is_red(self) -> None:
        self.flip(FILES[3], b'"Atlas"', b'"Atlaz"')
        run = self.check()
        self.assertEqual(run.returncode, 1)
        self.assertIn("DRIFT", run.stderr)


class RowTest(unittest.TestCase):
    """A row's open.worlds is baked, so a repinned list that names worlds is not offered on every world."""

    def row(self, **open_keys: object) -> str:
        sys.path.insert(0, str(ROOT / "codegen"))
        try:
            import generate_tools
        finally:
            sys.path.pop(0)
        door = {"world": "https://kite.example/{world}", "element": None, "needs": None, **open_keys}
        return generate_tools.row({"id": "kite", "name": "Kite", "url": "https://kite.example", "client": None,
                                   "rung": "listed", "open": door})

    def test_worlds_is_baked_after_opens_public(self) -> None:
        w = "0199c3a1-7b2e-7c3d-8e4f-5a6b7c8d9e0f"
        self.assertIn(f'std::nullopt, {{}}, std::nullopt, false, std::vector<std::string>{{"{w}"}}}}}},\n',
                      self.row(worlds=[w]))
        self.assertIn(f'"account", {{}}, std::nullopt, true, std::vector<std::string>{{"{w}"}}}}}},\n',
                      self.row(worlds=[w], needs="account", opens_public=True))

    def test_a_row_without_worlds_bakes_as_before(self) -> None:
        self.assertTrue(self.row().endswith('std::nullopt, std::nullopt}},\n'))
        self.assertTrue(self.row(worlds=None).endswith('std::nullopt, std::nullopt}},\n'))


if __name__ == "__main__":
    unittest.main()
