"""Makes the ZIP files of a release in dist/.

blazium_games_native-<version>.zip   The extension.
blazium_games_godot-<version>.zip    The extension and the addon "Blazium Games".
blazium_games_native-<version>-symbols.zip   Symbols for a debugger.
"""

import argparse
import hashlib
import io
import json
import re
import subprocess
import tempfile
import urllib.request
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
ADDON = "addons/blazium_games_native/"
PINS = json.loads((ROOT / "tools/downloads.json").read_text())
LIBRARIES = {
    "windows": ["bin/windows/blazium_games_native.x86_64.dll"],
    "linux": ["bin/linux/libblazium_games_native.x86_64.so"],
    "linux-arm64": ["bin/linux/libblazium_games_native.arm64.so"],
    "macos": ["bin/macos/libblazium_games_native.dylib"],
    "android": [f"bin/android/libblazium_games_native.{arch}.so" for arch in ("arm64", "arm32", "x86_64")],
    "ios": [
        "bin/ios/blazium_games_native.xcframework/" + name
        for name in ("Info.plist", "ios-arm64/libblazium_games_native.a", "ios-arm64_x86_64-simulator/libblazium_games_native.a")
    ],
}
SDK = {"windows": ("sdk_windows", "blazium_api64.dll"), "linux": ("sdk_linux", "libblazium_api.so")}
SYMBOLS = (".pdb", ".debug", ".dSYM")
# A file that is made public names no folder of the computer that built it.
PRIVATE = re.compile(rb"[A-Za-z]:[\\/]Users[\\/]|/Users/(?!runner/)[a-z]|/home/(?!runner/)[a-z]|blazium_ecosystem|BEGIN [A-Z ]*PRIVATE KEY|gh[pousr]_[A-Za-z0-9]{30}")


def download(name):
    pin = PINS[name]
    cache = ROOT / "build/downloads" / pin["url"].rsplit("/", 1)[-1]
    data = cache.read_bytes() if cache.exists() else urllib.request.urlopen(pin["url"], timeout=120).read()
    found = hashlib.sha256(data).hexdigest()
    if found != pin["sha256"]:
        raise SystemExit(f"{pin['url']} has the SHA-256 {found}, not {pin['sha256']}")
    cache.parent.mkdir(parents=True, exist_ok=True)
    cache.write_bytes(data)
    return zipfile.ZipFile(io.BytesIO(data))


def find(archive, name):
    names = [n for n in archive.namelist() if n.rsplit("/", 1)[-1] == name]
    if len(names) != 1:
        raise SystemExit(f"{name} is in the archive {len(names)} times")
    return archive.read(names[0])


def write_zip(path, files):
    path.parent.mkdir(exist_ok=True)
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as archive:
        for name in sorted(files):
            # A fixed time, so that the same input gives the same file.
            info = zipfile.ZipInfo(name, (2026, 1, 1, 0, 0, 0))
            info.compress_type = zipfile.ZIP_DEFLATED
            info.external_attr = 0o644 << 16
            archive.writestr(info, files[name])
    digest = hashlib.sha256(path.read_bytes()).hexdigest()
    path.with_name(path.name + ".sha256").write_text(f"{digest}  {path.name}\n", newline="\n")
    print(path.relative_to(ROOT), path.stat().st_size, digest)


def patch(files):
    """Makes the addon run in Godot 4.1 and 4.2. A release of the addon with these changes ends the patch."""
    with tempfile.TemporaryDirectory() as folder:
        for name in files:
            if name.startswith("addons/blazium_games/"):
                path = Path(folder, name)
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(files[name])
        subprocess.run(["git", "init", "-q"], cwd=folder, check=True)
        subprocess.run(["git", "-c", "core.autocrlf=false", "apply", str(ROOT / "tools/addon_older_godot.patch")], cwd=folder, check=True)
        for path in Path(folder, "addons").rglob("*"):
            if path.is_file():
                files[path.relative_to(folder).as_posix()] = path.read_bytes()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--tag", help="The release tag. It must be the version in VERSION.")
    parser.add_argument("--platforms", default=",".join(LIBRARIES), help="A test on one computer needs only its own.")
    options = parser.parse_args()
    version = (ROOT / "VERSION").read_text().strip()
    if options.tag and options.tag != "v" + version:
        raise SystemExit(f"The tag {options.tag} is not v{version} from VERSION")
    if options.tag and f"## {version}" not in (ROOT / "CHANGELOG.md").read_text(encoding="utf-8"):
        raise SystemExit(f"CHANGELOG.md does not tell what is in {version}")

    source = ROOT / ADDON
    files = {ADDON + "blazium_games_native.gdextension": (source / "blazium_games_native.gdextension").read_bytes()}
    for name in ("LICENSE", "THIRD_PARTY.md"):
        files[ADDON + name] = (ROOT / name).read_bytes()
    if f'version="{version}"' not in (source / "plugin.cfg").read_text():
        raise SystemExit(f"plugin.cfg does not have the version {version}")
    for path in [source / "plugin.cfg", source / "blazium_game_server.gd", *sorted((source / "luau").rglob("*"))]:
        if path.is_file() and path.suffix not in (".import", ".uid"):
            files[ADDON + path.relative_to(source).as_posix()] = path.read_bytes()
    for platform in options.platforms.split(","):
        for library in LIBRARIES[platform]:
            files[ADDON + library] = (source / library).read_bytes()
        if platform in SDK:
            archive = download(SDK[platform][0])
            files[f"{ADDON}bin/{platform}/{SDK[platform][1]}"] = find(archive, SDK[platform][1])
            files[ADDON + "SDK_AGREEMENT.txt"] = find(archive, "SDK_AGREEMENT.txt")
    for name, data in files.items():
        found = PRIVATE.search(data)
        if found and not name.endswith(tuple(library for _, library in SDK.values())):
            raise SystemExit(f"{name} contains {found.group()!r}")

    dist = ROOT / "dist"
    write_zip(dist / f"blazium_games_native-{version}.zip", files)

    addon = download("addon")
    both = dict(files)
    for name in addon.namelist():
        if name.startswith("addons/blazium_games/") and not name.endswith("/"):
            both[name] = addon.read(name)
    patch(both)
    both["addons/blazium_games/LICENSE"] = addon.read("LICENSE")
    write_zip(dist / f"blazium_games_godot-{version}.zip", both)

    symbols = {}
    for path in sorted((source / "bin").rglob("*")):
        name = path.relative_to(source / "bin").as_posix()
        if path.is_file() and any(part.endswith(SYMBOLS) for part in name.split("/")):
            symbols[name] = path.read_bytes()
    if symbols:
        write_zip(dist / f"blazium_games_native-{version}-symbols.zip", symbols)


if __name__ == "__main__":
    main()
