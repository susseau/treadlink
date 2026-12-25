"""Joins the panel scripts into one app.js, in the order of components/web_server/web/app.js.list.

Run: python3 tools/panel_bundle.py (prints the joined script)
"""
import os
import sys
from pathlib import Path

SCRIPT_LIST = "app.js.list"


class PanelBundleError(Exception):
    pass


def bundle_scripts(web_dir):
    web_path = Path(web_dir)
    listed = _read_script_list(web_path)
    _check_listed_scripts_exist(web_path, listed)
    _check_no_script_is_unlisted(web_path, listed)
    return "".join(_read_script(web_path / script) for script in listed)


def _read_script_list(web_path):
    list_path = web_path / SCRIPT_LIST
    if not list_path.is_file():
        raise PanelBundleError(SCRIPT_LIST + " does not exist")
    lines = (line.strip() for line in list_path.read_text(encoding="utf-8").splitlines())
    return [line for line in lines if line]


def _check_listed_scripts_exist(web_path, listed):
    for script in listed:
        if not (web_path / script).is_file():
            raise PanelBundleError(f"{script} from {SCRIPT_LIST} does not exist")


def _check_no_script_is_unlisted(web_path, listed):
    for script_path in sorted((web_path / "js").rglob("*.js")):
        script = script_path.relative_to(web_path).as_posix()
        if script not in listed:
            raise PanelBundleError(f"{script} is missing from {SCRIPT_LIST}")


def _read_script(script_path):
    content = script_path.read_text(encoding="utf-8")
    return content if content.endswith("\n") else content + "\n"


def main():
    tools_dir = os.path.dirname(os.path.abspath(__file__))
    try:
        script = bundle_scripts(os.path.join(tools_dir, "..", "components", "web_server", "web"))
    except PanelBundleError as e:
        sys.exit(f"panel_bundle: {e}")
    # Bytes, because the locale may give stdout an encoding without the panel's Polish letters
    sys.stdout.buffer.write(script.encode("utf-8"))


if __name__ == "__main__":
    main()
