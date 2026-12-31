# PlatformIO pre-script: bundle the panel and tablet scripts and gzip the web files with CMake before ESP-IDF
# embeds them. Runs on every build; CMake configure needs the files to exist, so they are made here, not by SCons.
import os
import subprocess
import sys

Import("env")

project_dir = env.subst("$PROJECT_DIR")
sys.path.insert(0, os.path.join(project_dir, "tools"))
from panel_bundle import PanelBundleError, bundle_scripts  # noqa: E402 (needs the path above)

web_dir = os.path.join(project_dir, "components", "web_server", "web")
tablet_dir = os.path.join(web_dir, "tablet")
gzip_script = os.path.join(project_dir, "components", "web_server", "gzip_file.cmake")
panel_build_dir = os.path.join(project_dir, ".pio", "panel")
app_js = os.path.join(panel_build_dir, "app.js")
tablet_js = os.path.join(panel_build_dir, "tablet.js")
cmake = os.path.join(env.PioPlatform().get_package_dir("tool-cmake"), "bin", "cmake")

panel_files = [
    (os.path.join(web_dir, "index.html"), os.path.join(panel_build_dir, "index.html.gz")),
    (os.path.join(web_dir, "panel.css"), os.path.join(panel_build_dir, "panel.css.gz")),
    (app_js, os.path.join(panel_build_dir, "app.js.gz")),
    (os.path.join(tablet_dir, "tablet.html"), os.path.join(panel_build_dir, "tablet.html.gz")),
    (os.path.join(tablet_dir, "theme.css"), os.path.join(panel_build_dir, "theme.css.gz")),
    (os.path.join(tablet_dir, "tablet.css"), os.path.join(panel_build_dir, "tablet.css.gz")),
    (os.path.join(tablet_dir, "before-workout.css"), os.path.join(panel_build_dir, "before-workout.css.gz")),
    (os.path.join(tablet_dir, "workout-chart.css"), os.path.join(panel_build_dir, "workout-chart.css.gz")),
    (tablet_js, os.path.join(panel_build_dir, "tablet.js.gz")),
]


def write_if_changed(path, content):
    # An unchanged file keeps its mtime, so it is not gzipped again
    if os.path.isfile(path):
        with open(path, encoding="utf-8") as f:
            if f.read() == content:
                return
    with open(path, "w", encoding="utf-8") as f:
        f.write(content)


os.makedirs(panel_build_dir, exist_ok=True)
try:
    write_if_changed(app_js, bundle_scripts(web_dir))
    write_if_changed(tablet_js, bundle_scripts(tablet_dir))
except PanelBundleError as e:
    print(f"panel_bundle: {e}", file=sys.stderr)
    env.Exit(1)

for source, compressed in panel_files:
    newest_input = max(os.path.getmtime(source), os.path.getmtime(gzip_script))
    if not os.path.isfile(compressed) or os.path.getmtime(compressed) < newest_input:
        subprocess.check_call([cmake, "-DIN=" + source, "-DOUT=" + compressed, "-P", gzip_script])
