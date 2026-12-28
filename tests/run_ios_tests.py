"""Runs the tests of run_tests.py in the iPhone simulator.

    python tests/run_ios_tests.py --godot 4.8

It needs a Mac with Xcode. Godot's library for the simulator is only for Intel, so a Mac with Apple silicon runs the app with Rosetta.
"""

import argparse
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import threading
import time
from http.server import ThreadingHTTPServer

import run_tests as tests

BUNDLE = "online.blazium.games.nativetest"
LEFT_OUT = ("steps_aside", "changes_mind")  # The second one starts the game too often for the slow simulator.
SMALL_PHONE = "com.apple.CoreSimulator.SimDeviceType.iPhone-SE-3rd-generation"
# Godot 4.4 and newer use MetalFX, which the SDK of the simulator does not have. The app starts without it.
METALFX = """--- !tapi-tbd
tbd-version: 4
targets: [ x86_64-ios-simulator ]
install-name: '/System/Library/Frameworks/MetalFX.framework/MetalFX'
exports:
  - targets: [ x86_64-ios-simulator ]
    objc-classes: [ MTLFXSpatialScalerDescriptor, MTLFXTemporalScalerDescriptor ]
...
"""


def call(*command, check=True, timeout=900):
    done = subprocess.run(command, capture_output=True, timeout=timeout)
    output = (done.stdout + done.stderr).decode("utf-8", "replace")
    assert done.returncode == 0 or not check, f"{command}\n{output[-6000:]}"
    return output


class Game(tests.Game):
    installed = False
    phone = ""
    limit = 420  # Seconds for one start.

    def __init__(self, app):
        if not Game.installed:
            call("xcrun", "simctl", "uninstall", Game.phone, BUNDLE, check=False)
            call("xcrun", "simctl", "install", Game.phone, str(app))
            Game.installed = True
        self.user = tests.Path(call("xcrun", "simctl", "get_app_container", Game.phone, BUNDLE, "data").strip()) / "Documents"
        # Only the shaders stay. It takes a minute to make them again.
        for path in self.user.iterdir():
            if path.is_dir() and path.name != "shader_cache":
                shutil.rmtree(path)
            elif path.is_file():
                path.unlink()

    def run(self, *steps, crash=False, engine_arguments=()):
        result = self.user / "result.json"
        result.unlink(missing_ok=True)
        # A game cannot end itself on iOS, so the test ends it when the result is there.
        with tempfile.TemporaryFile() as output:
            game = subprocess.Popen(["xcrun", "simctl", "launch", "--console-pty", "--terminate-running-process", Game.phone, BUNDLE, *engine_arguments, "--", *steps],
                                    stdout=output, stderr=subprocess.STDOUT)
            end = time.monotonic() + self.limit
            while game.poll() is None and not result.exists() and time.monotonic() < end:
                time.sleep(0.2)
            ended = game.poll() is not None or result.exists()
            state = "" if ended else self.look()
            time.sleep(0.5)
            call("xcrun", "simctl", "terminate", Game.phone, BUNDLE, check=False)
            game.wait(30)
            output.seek(0)
            self.output = output.read().decode("utf-8", "replace")
        if crash:  # What the last crash left behind, to look at it after a failed test.
            for path in self.saved():
                shutil.copy(path, tests.ROOT / "build/ios_tests/last.dmp")
        assert ended, f"the game did not end\n{self.output[-6000:]}\n{state}"
        if crash:
            assert not result.exists(), f"the game did not crash\n{self.output}"
            return None
        assert result.exists(), f"the game ended early\n{self.output}"
        return json.loads(result.read_text(encoding="utf-8"))


    def look(self):
        """What the game does right now. A game in the simulator is a program of the Mac."""
        call("xcrun", "simctl", "io", Game.phone, "screenshot", str(tests.ROOT / "build/ios_tests/screen.png"), check=False)
        found = subprocess.run(["pgrep", "-f", "/game.app/game"], capture_output=True, text=True).stdout.split()
        stack = call("sample", found[-1], "2", "-mayDie", check=False) if found else "The game does not run."
        files = "\n".join(str(path.relative_to(self.user)) for path in self.user.rglob("*"))
        log = call("xcrun", "simctl", "spawn", Game.phone, "log", "show", "--last", "2m", "--style", "compact", "--predicate", 'process == "game"', check=False)
        written = self.user / "logs/godot.log"
        written = written.read_text(encoding="utf-8", errors="replace") if written.exists() else ""
        return f"The log of the game:\n{written[-5000:]}\nFiles:\n{files}\nStack:\n{stack[:7000]}\nLog:\n{log[-5000:]}"


def build(godot, folder):
    """Godot makes a project for Xcode. Without an account of Apple only the simulator can run it."""
    try:
        tests.export(godot, folder, "ios", "game.ipa")
    except AssertionError as problem:
        if not (folder / "game/game.xcodeproj").exists():
            raise
        print("Godot did not make the archive:", str(problem)[-1500:])
    configuration = "Debug" if tests.OPTIONS.debug else "Release"
    stubs = folder / "stubs"
    framework = stubs / "MetalFX.framework"
    framework.mkdir(parents=True)
    (framework / "MetalFX.tbd").write_text(METALFX)

    def xcodebuild(*settings):
        done = subprocess.run(["xcodebuild", "-project", str(folder / "game/game.xcodeproj"), "-scheme", "game", "-configuration", configuration,
                               "-destination", "generic/platform=iOS Simulator", "-derivedDataPath", str(folder / "derived"), "ARCHS=x86_64", "ONLY_ACTIVE_ARCH=NO",
                               "CODE_SIGNING_ALLOWED=NO", "EXCLUDED_ARCHS=", f"FRAMEWORK_SEARCH_PATHS=$(inherited) {stubs}", *settings, "build"],
                              capture_output=True, timeout=900)
        return done.returncode, (done.stdout + done.stderr).decode("utf-8", "replace")

    code, output = xcodebuild()
    missing = sorted(set(re.findall(r'"_(accesskit_\w+)", referenced from', output)))
    if code and missing:
        print(f"Godot's library for the simulator misses {len(missing)} functions of AccessKit. The test has empty ones.", flush=True)
        (stubs / "accesskit.c").write_text("".join(f"void *{name}(void) {{ return 0; }}\n" for name in missing))
        call("xcrun", "--sdk", "iphonesimulator", "clang", "-target", "x86_64-apple-ios14.0-simulator", "-c", str(stubs / "accesskit.c"), "-o", str(stubs / "accesskit.o"))
        code, output = xcodebuild(f"OTHER_LDFLAGS=$(inherited) {stubs}/accesskit.o")
    problems = [line[:400] for line in output.splitlines() if re.search(r"error|^ld: |^Undefined|referenced from|symbol\(s\)", line)]
    assert code == 0, "Xcode did not make the app\n" + "\n".join(problems[:80])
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
    system = max((system for system in systems if "iOS" in system), key=lambda name: [int(part) for part in re.findall(r"\d+", name)])
    # A small screen, because the simulator draws without a graphics card.
    Game.phone = phone = call("xcrun", "simctl", "create", "Blazium test", SMALL_PHONE, system).strip().splitlines()[-1]
    print("The simulator:", system, flush=True)
    call("xcrun", "simctl", "boot", phone, check=False)
    call("xcrun", "simctl", "bootstatus", phone, "-b")
    server = ThreadingHTTPServer(("127.0.0.1", options.port), tests.Service)
    threading.Thread(target=server.serve_forever, daemon=True).start()

    names = options.only or [name[5:] for name in vars(tests) if name.startswith("test_") and name[5:] not in LEFT_OUT]
    # The first start prepares the app and its shaders, which can take minutes.
    Game.limit = 900
    Game(app).run("build=first")
    Game.limit = 420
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
        if failed == 3:
            print("Three tests failed. The others did not run.")
            break
    # A second simulator beside this one would make the next run slow.
    call("xcrun", "simctl", "shutdown", phone, check=False)
    call("xcrun", "simctl", "delete", phone, check=False)
    print(f"{len(names) - failed} of {len(names)} tests passed with Godot {options.godot} on iOS ({'debug' if options.debug else 'release'})")
    sys.exit(bool(failed))


if __name__ == "__main__":
    main()
