"""Tests the PWA files of the panel. Run: python3 tools/pwa_assets_test.py"""
import json
import os
import struct
import unittest

WEB_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "components", "web_server", "web")
PNG_SIGNATURE = b"\x89PNG\r\n\x1a\n"


def read_web_file(name, mode="r"):
    with open(os.path.join(WEB_DIR, name), mode) as f:
        return f.read()


def png_size(name):
    data = read_web_file(name, "rb")
    if data[:8] != PNG_SIGNATURE:
        raise AssertionError(name + " is not a PNG file")
    return struct.unpack(">II", data[16:24])


class PwaAssetsTest(unittest.TestCase):
    def setUp(self):
        self.manifest = json.loads(read_web_file("manifest.webmanifest"))

    def test_manifest_describes_standalone_app(self):
        self.assertEqual(self.manifest["name"], "TreadLink")
        self.assertEqual(self.manifest["display"], "standalone")
        self.assertEqual(self.manifest["start_url"], "./")

    def test_icons_exist_with_declared_size_and_purpose(self):
        declared = set()
        for icon in self.manifest["icons"]:
            width, height = (int(v) for v in icon["sizes"].split("x"))
            self.assertEqual(png_size(icon["src"]), (width, height), icon["src"])
            declared.add((icon["sizes"], icon["purpose"]))
        self.assertEqual(declared, {("192x192", "any"), ("512x512", "any"), ("192x192", "maskable"), ("512x512", "maskable")})

    def test_panel_links_manifest(self):
        self.assertIn('<link rel="manifest" href="manifest.webmanifest">', read_web_file("index.html"))

    def test_panel_links_apple_touch_icon(self):
        self.assertIn('<link rel="apple-touch-icon" href="icon-192.png">', read_web_file("index.html"))

    def test_panel_links_svg_favicon(self):
        self.assertIn('<link rel="icon" href="favicon.svg" type="image/svg+xml">', read_web_file("index.html"))

    def test_panel_links_ico_favicon_for_browsers_without_svg(self):
        self.assertIn('<link rel="icon" href="favicon.ico" sizes="32x32">', read_web_file("index.html"))

    def test_panel_links_stylesheet(self):
        self.assertIn('<link rel="stylesheet" href="panel.css">', read_web_file("index.html"))

    def test_panel_has_no_inline_styles(self):
        self.assertNotIn("<style", read_web_file("index.html"))

    def test_stylesheet_has_rules(self):
        self.assertIn(".multi-step .wk-row", read_web_file("panel.css"))

    def test_panel_loads_bundled_script(self):
        self.assertIn('<script src="app.js"></script>', read_web_file("index.html"))

    def test_panel_has_no_inline_script(self):
        self.assertNotIn("<script>", read_web_file("index.html"))

    def test_panel_header_shows_logo(self):
        self.assertIn('<img class="logo" src="icon-192.png" alt="">', read_web_file("index.html"))

    def test_svg_favicon_is_svg(self):
        self.assertTrue(read_web_file("favicon.svg").startswith("<svg "))

    def test_ico_favicon_is_ico(self):
        self.assertEqual(read_web_file("favicon.ico", "rb")[:4], b"\x00\x00\x01\x00")


if __name__ == "__main__":
    unittest.main()
