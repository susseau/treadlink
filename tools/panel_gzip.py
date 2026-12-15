# PlatformIO pre-script: gzip the web panel with CMake before ESP-IDF embeds it.
# Runs on every build; CMake configure needs the file to exist, so it is made here, not by SCons.
import os
import subprocess

Import("env")

project_dir = env.subst("$PROJECT_DIR")
panel_html = os.path.join(project_dir, "components", "web_server", "web", "index.html")
gzip_script = os.path.join(project_dir, "components", "web_server", "gzip_file.cmake")
panel_gz = os.path.join(project_dir, ".pio", "panel", "index.html.gz")
cmake = os.path.join(env.PioPlatform().get_package_dir("tool-cmake"), "bin", "cmake")

newest_input = max(os.path.getmtime(panel_html), os.path.getmtime(gzip_script))
if not os.path.isfile(panel_gz) or os.path.getmtime(panel_gz) < newest_input:
    os.makedirs(os.path.dirname(panel_gz), exist_ok=True)
    subprocess.check_call([cmake, "-DIN=" + panel_html, "-DOUT=" + panel_gz, "-P", gzip_script])
