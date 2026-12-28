"""Runs the tests of run_tests.py in the iPhone simulator.

    python tests/run_ios_tests.py --godot 4.8

It needs a Mac with Xcode. Godot's library for the simulator is only for Intel, so a Mac with Apple silicon runs the app with Rosetta.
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

import run_tests as tests

BUNDLE = "online.blazium.games.nativetest"
LEFT_OUT = ("steps_aside",)


def call(*command, check=True, timeout=900):
    done = subprocess.run(command, capture_output=True, timeout=timeout)
    output = (done.stdout + done.stderr).decode("utf-8", "replace")
    assert done.returncode == 0 or not check, f"{command}\n{output[-6000:]}"
    return output


class Game(tests.Game):
    def __init__(self, app):
        call("xcrun", "simctl", "uninstall", "booted", BUNDLE, check=False)
        call("xcrun", "simctl", "install", "booted", str(app))
        self.user = tests.Path(call("xcrun", "simctl", "get_app_container", "booted", BUNDLE, "data").strip()) / "Documents"

    def run(self, *steps, crash=False, engine_arguments=()):
        result = self.user / "result.json"
        result.unlink(missing_ok=True)
        try:
            self.output = call("xcrun", "simctl", "launch", "--console-pty", "--terminate-running-process", "booted", BUNDLE, *engine_arguments, "--", *steps,
                               check=False, timeout=90)
        except subprocess.TimeoutExpired as problem:
            raise AssertionError(f"the game did not end\n{(problem.stdout or b'').decode('utf-8', 'replace')[-6000:]}") from None
        if crash:
            assert not result.exists(), f"the game did not crash\n{self.output}"
            return None
        assert result.exists(), f"the game ended early\n{self.output}"
        return json.loads(result.read_text(encoding="utf-8"))


def build(godot, folder):
    """Godot makes a project for Xcode. Without an account of Apple only the simulator can run it."""
    try:
        tests.export(godot, folder, "ios", "game.ipa")
    except AssertionError as problem:
        if not (folder / "game/game.xcodeproj").exists():
            raise
        print("Godot did not make the archive:", str(problem)[-1500:])
    configuration = "Debug" if tests.OPTIONS.debug else "Release"
    call("xcodebuild", "-project", str(folder / "game/game.xcodeproj"), "-scheme", "game", "-configuration", configuration,
         "-sdk", "iphonesimulator", "-derivedDataPath", str(folder / "derived"), "ARCHS=x86_64", "ONLY_ACTIVE_ARCH=NO",
         "CODE_SIGNING_ALLOWED=NO", "EXCLUDED_ARCHS=", "build")
    return next((folder / "derived/Build/Products" / f"{configuration}-iphonesimulator").glob("*.app"))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--godot", default="4.8")
    parser.add_argument("--debug", action="store_true", help="Use the debug template.")
    parser.add_argument("--port", type=int, default=18473)
    parser.add_argument("only", nargs="*")
    tests.OPTIONS = options = parser.parse_args()
    tests.IOS = True
    godot = tests.fetch(options.godot, os.environ.get("GODOT_FOLDER", tests.ROOT / "build/godot"), "ios")
    folder = tests.ROOT / "build/ios_tests"
    shutil.rmtree(folder, ignore_errors=True)
    folder.mkdir(parents=True)
    app = build(godot, folder)

    listed = json.loads(call("xcrun", "simctl", "list", "--json"))
    systems = [runtime["identifier"] for runtime in listed["runtimes"] if runtime["isAvailable"] and "x86_64" in runtime.get("supportedArchitectures", ["x86_64"])]
    phone = next(device for system in sorted(systems, reverse=True) if "iOS" in system
                 for device in listed["devices"].get(system, []) if device["isAvailable"] and "iPhone" in device["name"])
    print("The simulator:", phone["name"], phone["deviceTypeIdentifier"], flush=True)
    call("xcrun", "simctl", "boot", phone["udid"], check=False)
    call("xcrun", "simctl", "bootstatus", phone["udid"], "-b")
    server = ThreadingHTTPServer(("127.0.0.1", options.port), tests.Service)
    threading.Thread(target=server.serve_forever, daemon=True).start()

    names = options.only or [name[5:] for name in vars(tests) if name.startswith("test_") and name[5:] not in LEFT_OUT]
    failed = 0
    for name in names:
        began = time.monotonic()
        error = ""
        try:
            getattr(tests, "test_" + name)(Game(app))
        except Exception as problem:
            failed += 1
            error = f"\n{type(problem).__name__}: {problem}"
        print(f"{'FAILED' if error else 'ok':6} {name} ({time.monotonic() - began:.1f} s){error}", flush=True)
    print(f"{len(names) - failed} of {len(names)} tests passed with Godot {options.godot} on iOS ({'debug' if options.debug else 'release'})")
    sys.exit(bool(failed))


if __name__ == "__main__":
    main()
