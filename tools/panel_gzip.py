# PlatformIO pre-script: gzip the web panel files with CMake before ESP-IDF embeds them.
# Runs on every build; CMake configure needs the files to exist, so they are made here, not by SCons.
import os
import subprocess

Import("env")

project_dir = env.subst("$PROJECT_DIR")
web_dir = os.path.join(project_dir, "components", "web_server", "web")
gzip_script = os.path.join(project_dir, "components", "web_server", "gzip_file.cmake")
gz_dir = os.path.join(project_dir, ".pio", "panel")
cmake = os.path.join(env.PioPlatform().get_package_dir("tool-cmake"), "bin", "cmake")

panel_files = [
    (os.path.join(web_dir, "index.html"), os.path.join(gz_dir, "index.html.gz")),
    (os.path.join(web_dir, "panel.css"), os.path.join(gz_dir, "panel.css.gz")),
]

os.makedirs(gz_dir, exist_ok=True)
for source, compressed in panel_files:
    newest_input = max(os.path.getmtime(source), os.path.getmtime(gzip_script))
    if not os.path.isfile(compressed) or os.path.getmtime(compressed) < newest_input:
        subprocess.check_call([cmake, "-DIN=" + source, "-DOUT=" + compressed, "-P", gzip_script])
