"""Runs the addon's own tests in one version of Godot, with the changes that the release ZIP has.

    python tests/run_addon_tests.py --godot 4.1.4 --addon <folder with games_plugin at the version in tools/downloads.json>
"""

import argparse
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
from fetch_godot import fetch  # noqa: E402

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--godot", default="4.8")
parser.add_argument("--addon", type=Path, required=True)
parser.add_argument("only", nargs="*")
options = parser.parse_args()

version = re.search(r'version="(.+)"', (options.addon / "addons/blazium_games/plugin.cfg").read_text(encoding="utf-8")).group(1)
assert f"/v{version}/" in (ROOT / "tools/downloads.json").read_text(encoding="utf-8"), f"the ZIP has another version than {version}"
for patch in ("tools/addon_older_godot.patch", "tests/addon_tests.patch"):
    subprocess.run(["git", "-c", "core.autocrlf=false", "apply", str(ROOT / patch)], cwd=options.addon, check=True)
godot = fetch(options.godot, ROOT / "build/godot")
sys.exit(subprocess.run([sys.executable, "tests/run_engine_tests.py", str(godot), *options.only], cwd=options.addon).returncode)
