"""Tests tools/panel_bundle.py on temporary web directories, removed after each test, and on the real panel.

Run: python3 tools/panel_bundle_test.py
"""
import os
import tempfile
import unittest

from panel_bundle import PanelBundleError, bundle_scripts

PANEL_WEB_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "components", "web_server", "web")


class BundleScriptsTest(unittest.TestCase):
    def setUp(self):
        web = tempfile.TemporaryDirectory()
        self.addCleanup(web.cleanup)
        self.web_dir = web.name

    def _write(self, relative_path, content):
        path = os.path.join(self.web_dir, relative_path)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "w") as f:
            f.write(content)

    def _assert_bundle_error(self, message):
        with self.assertRaises(PanelBundleError) as raised:
            bundle_scripts(self.web_dir)
        self.assertEqual(str(raised.exception), message)

    def test_bundle_follows_list_order(self):
        self._write("js/a.js", "let a;\n")
        self._write("js/b.js", "let b;\n")
        self._write("app.js.list", "js/b.js\njs/a.js\n")
        self.assertEqual(bundle_scripts(self.web_dir), "let b;\nlet a;\n")

    def test_file_without_final_newline_gets_one(self):
        self._write("js/a.js", "let a;")
        self._write("js/b.js", "let b;\n")
        self._write("app.js.list", "js/a.js\njs/b.js\n")
        self.assertEqual(bundle_scripts(self.web_dir), "let a;\nlet b;\n")

    def test_blank_list_lines_are_skipped(self):
        self._write("js/a.js", "let a;\n")
        self._write("js/b.js", "let b;\n")
        self._write("app.js.list", "js/a.js\n\njs/b.js\n")
        self.assertEqual(bundle_scripts(self.web_dir), "let a;\nlet b;\n")

    def test_listed_file_must_exist(self):
        self._write("app.js.list", "js/a.js\n")
        self._assert_bundle_error("js/a.js from app.js.list does not exist")

    def test_missing_list_is_an_error(self):
        self._assert_bundle_error("app.js.list does not exist")

    def test_script_outside_list_is_an_error(self):
        self._write("js/a.js", "let a;\n")
        self._write("js/b.js", "let b;\n")
        self._write("app.js.list", "js/a.js\n")
        self._assert_bundle_error("js/b.js is missing from app.js.list")

    def test_nested_script_outside_list_is_an_error(self):
        self._write("js/a.js", "let a;\n")
        self._write("js/sub/c.js", "let c;\n")
        self._write("app.js.list", "js/a.js\n")
        self._assert_bundle_error("js/sub/c.js is missing from app.js.list")

    def test_panel_bundle_holds_every_script(self):
        bundle = bundle_scripts(PANEL_WEB_DIR)
        self.assertIn("function poll(", bundle)
        self.assertIn("function renderWorkout(", bundle)


if __name__ == "__main__":
    unittest.main()
