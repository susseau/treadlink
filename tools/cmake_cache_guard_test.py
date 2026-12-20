"""Tests tools/cmake_cache_guard.py. Run: python3 tools/cmake_cache_guard_test.py"""
import os
import tempfile
import unittest

from cmake_cache_guard import cmake_cache_is_stale

BEFORE_CACHE = 1_000_000
CACHE_WRITTEN = 2_000_000
AFTER_CACHE = 3_000_000


class CmakeCacheIsStaleTest(unittest.TestCase):
    def setUp(self):
        project = tempfile.TemporaryDirectory()
        self.addCleanup(project.cleanup)
        self.project_dir = project.name
        self.cache_file = self._write("build/CMakeCache.txt", CACHE_WRITTEN)
        self.component_cmakelists = self._write("components/probe/CMakeLists.txt", BEFORE_CACHE)
        self.component_source = self._write("components/probe/probe.c", BEFORE_CACHE)
        self.cmake_module = self._write("cmake/version.cmake", BEFORE_CACHE)
        self.components_dir = os.path.join(self.project_dir, "components")
        os.utime(self.components_dir, (BEFORE_CACHE, BEFORE_CACHE))

    def _write(self, relative_path, mtime):
        path = os.path.join(self.project_dir, relative_path)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        open(path, "w").close()
        os.utime(path, (mtime, mtime))
        return path

    def _is_stale_after_changing(self, path):
        os.utime(path, (AFTER_CACHE, AFTER_CACHE))
        return cmake_cache_is_stale(self.project_dir, self.cache_file)

    def test_cache_newer_than_cmake_files_is_fresh(self):
        self.assertFalse(cmake_cache_is_stale(self.project_dir, self.cache_file))

    def test_missing_cache_is_not_stale(self):
        os.remove(self.cache_file)
        self.assertFalse(cmake_cache_is_stale(self.project_dir, self.cache_file))

    def test_changed_component_cmakelists_makes_cache_stale(self):
        self.assertTrue(self._is_stale_after_changing(self.component_cmakelists))

    def test_changed_cmake_module_makes_cache_stale(self):
        self.assertTrue(self._is_stale_after_changing(self.cmake_module))

    def test_added_or_removed_component_makes_cache_stale(self):
        self.assertTrue(self._is_stale_after_changing(self.components_dir))

    def test_changed_component_source_keeps_cache_fresh(self):
        self.assertFalse(self._is_stale_after_changing(self.component_source))


if __name__ == "__main__":
    unittest.main()
