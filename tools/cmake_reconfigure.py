# PlatformIO pre-script: deletes a stale CMake cache, so PlatformIO reconfigures ESP-IDF.
# PlatformIO's staleness check skips component CMake files but reconfigures without a cache;
# without this a changed component REQUIRES or a removed component needed `pio run -t fullclean`.
import os
import sys

Import("env")

project_dir = env.subst("$PROJECT_DIR")
sys.path.insert(0, os.path.join(project_dir, "tools"))
from cmake_cache_guard import cmake_cache_is_stale  # noqa: E402 (needs the path above)

cache_file = os.path.join(env.subst("$BUILD_DIR"), "CMakeCache.txt")
if cmake_cache_is_stale(project_dir, cache_file):
    print("cmake_reconfigure: component CMake files changed, deleting " + cache_file)
    os.remove(cache_file)
