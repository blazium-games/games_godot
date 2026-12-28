"""Adds Godot releases to godot.json, with the SHA-256 of each file that the tests need.

python tools/pin_godot.py 4.8.1            for every system
python tools/pin_godot.py 4.8.1 --only linux.x86_64

The editors are checked against the SHA512-SUMS.txt of the release.
"""

import argparse
import hashlib
import io
import json
import urllib.error
import urllib.request
import zipfile
from concurrent.futures import ThreadPoolExecutor

from fetch_godot import PINS, ROOT, URL, Remote

SYSTEMS = {
    "windows": ("win64.exe", ["windows_debug_x86_64.exe", "windows_release_x86_64.exe"]),
    "linux.x86_64": ("linux.x86_64", ["linux_debug.x86_64", "linux_release.x86_64"]),
    "linux.arm64": ("linux.arm64", ["linux_debug.arm64", "linux_release.arm64"]),
    "macos": ("macos.universal", ["macos.zip"]),
}


def pin(version, system):
    name, templates = SYSTEMS[system]
    sums = urllib.request.urlopen(URL.format(version, "").rsplit("/", 1)[0] + "/SHA512-SUMS.txt", timeout=60).read().decode()
    full = URL.format(version, name + ".zip").rsplit("/", 1)[1]
    expected = [line.split()[0] for line in sums.splitlines() if line.endswith(full)]
    if not expected:
        return None  # Godot has no editor for this system in this version.
    with urllib.request.urlopen(URL.format(version, name + ".zip"), timeout=300) as answer:
        data = answer.read()
    if hashlib.sha512(data).hexdigest() != expected[0]:
        raise SystemExit(f"{full} is not the file of the release")
    result = {
        "program": "Godot.app/Contents/MacOS/Godot" if system == "macos" else full[:-4],
        "editor": name + ".zip",
        "editor_sha256": hashlib.sha256(data).hexdigest(),
        "templates": {},
    }
    with zipfile.ZipFile(io.BufferedReader(Remote(URL.format(version, "export_templates.tpz")), 8 << 20)) as archive:
        for template in templates:
            result["templates"][template] = hashlib.sha256(archive.read("templates/" + template)).hexdigest()
    print(version, system, flush=True)
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("versions", nargs="+")
    parser.add_argument("--only", choices=SYSTEMS)
    options = parser.parse_args()
    wanted = [(v, s) for v in options.versions for s in ([options.only] if options.only else SYSTEMS) if s not in PINS.get(v, {})]
    with ThreadPoolExecutor(6) as pool:
        for (version, system), found in zip(wanted, pool.map(lambda row: pin(*row), wanted)):
            if found:
                PINS.setdefault(version, {})[system] = found
    text = json.dumps(dict(sorted(PINS.items(), key=lambda row: [int(n) for n in row[0].split(".")])), indent="\t")
    (ROOT / "tools/godot.json").write_text(text + "\n", encoding="utf-8", newline="\n")


if __name__ == "__main__":
    main()
