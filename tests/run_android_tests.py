"""Runs the tests of run_tests.py in an Android emulator that is already running.

    python tests/run_android_tests.py --godot 4.8

It needs ANDROID_HOME, JAVA_HOME, and an emulator that allows "adb root".
"""

import argparse
import json
import os
import shutil
import subprocess
import sys
import threading
import time
from http.server import ThreadingHTTPServer
from pathlib import Path

import run_tests as tests

PACKAGE = "online.blazium.games.nativetest"
FILES = f"/data/data/{PACKAGE}/files"
# A phone has no program that starts the game with arguments.
LEFT_OUT = ("steps_aside",)
ADB = str(Path(os.environ["ANDROID_HOME"], "platform-tools/adb"))


def adb(*arguments, check=True):
    done = subprocess.run([ADB, *arguments], capture_output=True, timeout=180)
    output = (done.stdout + done.stderr).decode("utf-8", "replace")
    assert done.returncode == 0 or not check, f"adb {arguments}\n{output}"
    return output


def shell(command, check=True):
    return adb("shell", command, check=check)


class Game(tests.Game):
    """The game on the device. Its files are copied to this computer after each run."""

    def __init__(self, home):
        self.home = home
        self.user = home / "files"
        shell(f"am force-stop {PACKAGE}; pm clear {PACKAGE}")

    def run(self, *steps, crash=False, engine_arguments=()):
        assert not engine_arguments
        owner = shell(f"stat -c %U /data/data/{PACKAGE}").strip()
        text = "\\n".join(steps)
        shell(f"mkdir -p {FILES} && rm -f {FILES}/result.json && printf '{text}' > {FILES}/steps.txt && "
              f"chown -R {owner}:{owner} {FILES} && restorecon -R {FILES}")
        adb("logcat", "-c", check=False)
        activity = shell(f"cmd package resolve-activity --brief -c android.intent.category.LAUNCHER {PACKAGE}").split()[-1]
        end = time.monotonic() + 120
        started = ""
        # The game removes its steps when it begins. A device that has just started can end it before that.
        while time.monotonic() < end and "steps.txt" in shell(f"ls {FILES}"):
            if not shell(f"pidof {PACKAGE}", check=False).strip():
                started += shell(f"am start -n {activity}")
            time.sleep(0.5)
        while time.monotonic() < end and shell(f"pidof {PACKAGE}", check=False).strip():
            time.sleep(0.3)
        ended = not shell(f"pidof {PACKAGE}", check=False).strip()
        self.output = started + "\n".join(adb("logcat", "-d", check=False).splitlines()[-250:])
        shutil.rmtree(self.user, ignore_errors=True)
        self.home.mkdir(parents=True, exist_ok=True)
        adb("pull", FILES, str(self.home))
        result = self.user / "result.json"
        assert ended, f"the game did not end\n{self.output}"
        if crash:
            assert not result.exists(), f"the game did not crash\n{self.output}"
            return None
        assert result.exists(), f"the game ended early\n{self.output}"
        return json.loads(result.read_text(encoding="utf-8"))


def set_up_export(godot, folder):
    """The editor reads the places of the Android tools and of the signing keys from its settings."""
    key = folder / "test.keystore"
    subprocess.run([str(Path(os.environ["JAVA_HOME"], "bin/keytool")), "-genkeypair", "-keystore", str(key), "-storepass", "android",
                    "-alias", "test", "-keypass", "android", "-keyalg", "RSA", "-validity", "30", "-dname", "CN=Test"], check=True)
    for kind in ("DEBUG", "RELEASE"):
        os.environ[f"GODOT_ANDROID_KEYSTORE_{kind}_PATH"] = str(key)
        os.environ[f"GODOT_ANDROID_KEYSTORE_{kind}_USER"] = "test"
        os.environ[f"GODOT_ANDROID_KEYSTORE_{kind}_PASSWORD"] = "android"
    settings = "\n".join([
        '[gd_resource type="EditorSettings" format=3]', "", "[resource]",
        f'export/android/android_sdk_path = "{os.environ["ANDROID_HOME"]}"', f'export/android/java_sdk_path = "{os.environ["JAVA_HOME"]}"',
        f'export/android/debug_keystore = "{key}"', 'export/android/debug_keystore_user = "test"', 'export/android/debug_keystore_pass = "android"', ""])
    minor = ".".join(tests.OPTIONS.godot.split(".")[:2])
    for name in ("editor_settings-4.tres", f"editor_settings-{minor}.tres"):
        (godot.parent / "editor_data" / name).write_text(settings)
    # Godot 4.1 to 4.3 know the release key only from the preset.
    return "".join(f'\nkeystore/{kind}="{key}"\nkeystore/{kind}_user="test"\nkeystore/{kind}_password="android"' for kind in ("debug", "release")) + "\n"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--godot", default="4.8")
    parser.add_argument("--debug", action="store_true", help="Use the debug template.")
    parser.add_argument("--port", type=int, default=18473)
    parser.add_argument("only", nargs="*")
    tests.OPTIONS = options = parser.parse_args()
    tests.ANDROID = True
    godot = tests.fetch(options.godot, os.environ.get("GODOT_FOLDER", tests.ROOT / "build/godot"), "android")
    folder = tests.ROOT / "build/android tests"
    shutil.rmtree(folder, ignore_errors=True)
    folder.mkdir(parents=True)
    keys = set_up_export(godot, folder)
    presets = tests.ROOT / "tests/project/export_presets.cfg"
    before = presets.read_text()
    try:
        presets.write_text(before + keys)
        apk, _ = tests.export(godot, folder, "android", "game.apk")
    finally:
        presets.write_text(before)

    adb("wait-for-device")
    for attempt in range(5):  # The connection can close for a moment while the emulator starts.
        if "unable to connect" not in adb("root", check=attempt == 4):
            break
        time.sleep(3)
        adb("wait-for-device")
    adb("wait-for-device")
    adb("reverse", f"tcp:{options.port}", f"tcp:{options.port}")
    shell("settings put global hide_error_dialogs 1; svc power stayon true; input keyevent 82")
    adb("uninstall", PACKAGE, check=False)
    adb("install", str(apk))
    # Android tells its parts later that the game is new, and ends the game then. A device that has just started is slow with it.
    shell("timeout 150 am wait-for-broadcast-idle", check=False)
    server = ThreadingHTTPServer(("127.0.0.1", options.port), tests.Service)
    threading.Thread(target=server.serve_forever, daemon=True).start()

    names = options.only or [name[5:] for name in vars(tests) if name.startswith("test_") and name[5:] not in LEFT_OUT]
    failed = 0
    for name in names:
        began = time.monotonic()
        error = ""
        try:
            getattr(tests, "test_" + name)(Game(folder / "home" / name))
        except Exception as problem:
            failed += 1
            error = f"\n{type(problem).__name__}: {problem}"
        print(f"{'FAILED' if error else 'ok':6} {name} ({time.monotonic() - began:.1f} s){error}", flush=True)
    print(f"{len(names) - failed} of {len(names)} tests passed with Godot {options.godot} on Android ({'debug' if options.debug else 'release'})")
    sys.exit(bool(failed))


if __name__ == "__main__":
    main()
