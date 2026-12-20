"""Decides whether the ESP-IDF CMake cache predates the CMake files of the components.

PlatformIO's staleness check compares CMakeCache.txt only with the top-level and main/
CMakeLists.txt, so a changed component CMakeLists.txt left a stale code model.
"""
import os

WATCHED_DIRS = ("components", "cmake")


def cmake_cache_is_stale(project_dir, cache_file):
    # Without a cache PlatformIO configures from scratch anyway
    if not os.path.isfile(cache_file):
        return False
    cache_mtime = os.path.getmtime(cache_file)
    return any(mtime > cache_mtime for mtime in _cmake_input_mtimes(project_dir))


def _cmake_input_mtimes(project_dir):
    # Adding or removing a component changes only the mtime of components/ itself
    yield os.path.getmtime(os.path.join(project_dir, "components"))
    for watched_dir in WATCHED_DIRS:
        for dir_path, _, file_names in os.walk(os.path.join(project_dir, watched_dir)):
            for file_name in filter(_is_cmake_file, file_names):
                yield os.path.getmtime(os.path.join(dir_path, file_name))


def _is_cmake_file(file_name):
    return file_name == "CMakeLists.txt" or file_name.endswith(".cmake")
