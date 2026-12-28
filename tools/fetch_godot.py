"""Downloads an official Godot editor and the export templates of this computer.

The templates are one file of more than 1 GB. This reads only the needed parts of it and checks
each of them against a known SHA-256.
"""

import argparse
import hashlib
import io
import json
import os
import platform
import stat
import sys
import urllib.request
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
PINS = json.loads((ROOT / "tools/godot.json").read_text())
URL = "https://github.com/godotengine/godot/releases/download/{0}-stable/Godot_v{0}-stable_{1}"


def system():
    machine = "arm64" if platform.machine().lower() in ("arm64", "aarch64") else "x86_64"
    return {"win32": "windows", "darwin": "macos"}.get(sys.platform, "linux." + machine)


class Remote(io.RawIOBase):
    """A file on a server that zipfile can read in parts."""

    def __init__(self, url):
        request = urllib.request.Request(url, method="HEAD")
        with urllib.request.urlopen(request, timeout=60) as answer:
            self.url, self.size = answer.url, int(answer.headers["Content-Length"])
        self.at = 0

    def seekable(self):
        return True

    def readable(self):
        return True

    def tell(self):
        return self.at

    def seek(self, offset, whence=0):
        self.at = offset + (0, self.at, self.size)[whence]
        return self.at

    def readinto(self, buffer):
        end = min(self.at + len(buffer), self.size)
        if end <= self.at:
            return 0
        request = urllib.request.Request(self.url, headers={"Range": f"bytes={self.at}-{end - 1}"})
        with urllib.request.urlopen(request, timeout=120) as answer:
            data = answer.read()
        buffer[: len(data)] = data
        self.at += len(data)
        return len(data)


def check(name, data, expected):
    found = hashlib.sha256(data).hexdigest()
    if found != expected:
        raise SystemExit(f"{name} has the SHA-256 {found}, not {expected}")


def fetch(version, folder, other=None):
    """Returns the editor's path. "other" is another system whose templates are needed too. The templates lie in its own "editor_data" folder."""
    pins = PINS[version][system()]
    folder = Path(folder) / version
    program = folder / pins["program"]
    if not program.exists():
        with urllib.request.urlopen(URL.format(version, pins["editor"]), timeout=300) as answer:
            data = answer.read()
        check(pins["editor"], data, pins["editor_sha256"])
        with zipfile.ZipFile(io.BytesIO(data)) as archive:
            archive.extractall(folder)
        for path in folder.rglob("*"):
            if path.is_file():
                path.chmod(path.stat().st_mode | stat.S_IXUSR)
    inside = folder / "Godot.app/.." if system() == "macos" else folder
    (inside / "._sc_").touch()
    templates = folder / "editor_data/export_templates" / (version + ".stable")
    wanted = {**pins["templates"], **(PINS[version][other]["templates"] if other else {})}
    missing = {name: sha for name, sha in wanted.items() if not (templates / name).exists()}
    if missing:
        templates.mkdir(parents=True, exist_ok=True)
        with zipfile.ZipFile(io.BufferedReader(Remote(URL.format(version, "export_templates.tpz")), 8 << 20)) as archive:
            for name, sha in missing.items():
                data = archive.read("templates/" + name)
                check(name, data, sha)
                (templates / name).write_bytes(data)
    return program


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("version", choices=PINS)
    parser.add_argument("--to", default=os.environ.get("GODOT_FOLDER", ROOT / "build/godot"))
    options = parser.parse_args()
    print(fetch(options.version, options.to))
