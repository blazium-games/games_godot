"""Exports the test game with an official Godot, crashes it, and looks at what arrives.

    python tests/run_tests.py --godot 4.8

The game runs from the release ZIP in dist/, so this tests exactly what people download.
"""

import argparse
import json
import os
import re
import shutil
import subprocess
import sys
import threading
import time
import zipfile
from concurrent.futures import ThreadPoolExecutor
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path[:0] = [str(ROOT / "tools"), str(ROOT / "tests")]
from fetch_godot import fetch, system
from minidump import Minidump

APP = "11111111-2222-4333-8444-555555555555"
OFF, EDITOR, NOT_SET_UP, NO_CONSENT, ENGINE, ACTIVE = range(6)
MAIN, OTHER_THREAD, ABORT, ENGINE_ABORT = range(4)
MACOS = sys.platform == "darwin"
ANDROID = IOS = False  # run_android_tests.py and run_ios_tests.py set them.


class Service(BaseHTTPRequestHandler):
    """Takes reports like api.blazium.online. The build ID says how it answers."""

    reports, files, tries, lock = {}, {}, [], threading.Lock()

    def answer(self, code, data, headers=()):
        body = json.dumps(data).encode()
        self.send_response(code)
        for name, value in headers:
            self.send_header(name, value)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_POST(self):
        if self.path == "/api/v1/server/verify-player":
            token = json.loads(self.rfile.read(int(self.headers["Content-Length"])))["token"]
            if self.headers["X-Server-Key"] != "test key":
                return self.answer(401, {"message": "Wrong key."})
            if token != "good":
                return self.answer(409, {"message": "Used before."})
            return self.answer(200, {"data": {"user_uid": APP, "game_uid": APP}})
        report = json.loads(self.rfile.read(int(self.headers["Content-Length"])))
        build = self.headers["X-Build-Id"]
        with self.lock:
            again = [t for t in self.tries if t == build]
            self.tries.append(build)
        if build == "refused":
            return self.answer(422, {"success": False, "error": {"code": 4030, "message": "The reason."}})
        if build == "later" and not again:
            return self.answer(503, {"ok": False}, [("Retry-After", "3600")])
        assert self.path == "/api/v1/public/crashes" and self.headers["X-App-Id"] == APP
        with self.lock:
            self.reports[build] = {**report, "user_agent": self.headers["User-Agent"]}
        address = f"http://127.0.0.1:{OPTIONS.port}/files/{build}/"
        uploads = {name: {"url": address + name} for name in ("dump", "log") if report["has_" + name]}
        self.answer(200, {"ok": True, "support_code": "ABC-123", "uploads": uploads})

    def do_PUT(self):
        data = self.rfile.read(int(self.headers["Content-Length"]))
        _, _, build, name = self.path.split("/")
        with self.lock:
            self.files[build, name] = data
        self.answer(200, {})

    def log_message(self, *_):
        pass


class Game:
    def __init__(self, program, home):
        self.program, self.home = program, home
        home.mkdir(parents=True)
        self.env = {**os.environ, "APPDATA": str(home), "LOCALAPPDATA": str(home), "HOME": str(home), "XDG_DATA_HOME": str(home)}
        data = home / "Library/Application Support" if MACOS else home
        self.user = data / ("Godot" if sys.platform == "win32" or MACOS else "godot") / "app_userdata/Blazium Games Native Test"

    def run(self, *steps, crash=False, engine_arguments=()):
        result = self.user / "result.json"
        result.unlink(missing_ok=True)
        command = [str(self.program), "--headless", *engine_arguments, "--", *steps]
        done = subprocess.run(command, env=self.env, cwd=self.program.parent, capture_output=True, timeout=90)
        self.output = (done.stdout + done.stderr).decode("utf-8", "replace")
        if crash:
            assert done.returncode != 0 and not result.exists(), f"the game did not crash\n{self.output}"
            return None
        assert result.exists(), f"the game ended with {done.returncode}\n{self.output}"
        return json.loads(result.read_text(encoding="utf-8"))

    def saved(self, ending=".dmp"):
        return sorted((self.user / "crashes").glob("*" + ending))


def equal(found, expected, what):
    assert found == expected, f"{what} is {found!r}, not {expected!r}"


def check_report(build, kind="crash", in_library=True):
    report = Service.reports[build]
    details = report["metadata"]
    equal(report["app_id"], APP, "app_id")
    equal(report["build_id"], build, "build_id")
    equal(report["app_version"], "1.2.3", "app_version")
    equal(details["kind"], kind, "kind")
    equal(details["debug_build"] if "debug_build" in details else False, OPTIONS.debug, "debug_build")
    assert re.fullmatch(r"Godot Engine v\d+\.\d+(\.\d+)?\.stable\.official", report["engine_version"]), report["engine_version"]
    assert len(report["engine_hash"]) == 40, report["engine_hash"]
    assert report["user_agent"].startswith("BlaziumGamesGodot/"), report["user_agent"]
    assert re.fullmatch(r"\d{4}-\d\d-\d\dT\d\d:\d\d:\d\dZ", report["crashed_at"]), report["crashed_at"]
    assert details["context"]["cpu"] and details["context"]["log_filename"].endswith(".log"), details
    # The privacy policy names neither for crash reports.
    assert not {"locale", "window_size", "focused"} & set(details["context"]), details
    log = Service.files[build, "log"].decode()
    assert "Written by" in log and "someone@example.com" not in log, log
    dump = Minidump(Service.files[build, "dump"])
    names = [name for _, _, name in dump.modules]
    library = "game" if IOS else "blazium_games_native"  # On iOS it is a part of the app.
    assert any(library in name for name in names), names
    if in_library:
        assert library in (dump.module_at(dump.pc) or ""), (hex(dump.pc or 0), names)
        assert dump.crash_thread in dump.threads
    return report, dump


def crash_and_send(game, build, kind, in_library=True):
    game.run(f"build={build}", "consent=yes", "details=1", f"crash={kind}", crash=True)
    game.crash_output = game.output
    assert len(game.saved()) == 1, f"{len(game.saved())} dumps are saved, not 1\n{game.output}"
    assert build not in Service.reports, "the report was sent during the crash"
    result = game.run(f"build={build}", "until_sent=1")
    equal(result["status"], ACTIVE, "status")
    equal([row[1] for row in result["sent"]], ["ABC-123"], f"sent, with {result['failed']},")
    equal(list((game.user / "crashes").iterdir()), [], "the folder after sending")
    return check_report(build, in_library=in_library)


def test_main_thread(game):
    report, dump = crash_and_send(game, "main", MAIN)
    context = report["metadata"]["context"]
    messages = [row["message"] for row in context["breadcrumbs"]]
    assert "Scene: Main" in messages and not any("other@" in message for message in messages), messages
    equal(context["tags"], {"level": "3", "password": "<redacted>"}, "tags")
    assert "install_id" not in report, "IDs without a yes to usage data"
    if ANDROID:
        return  # Android starts Godot on a thread of its own.
    equal(dump.crash_thread, dump.threads[0], "the crashed thread")
    if OPTIONS.debug and sys.platform.startswith("linux"):
        assert "Program crashed with signal 11" in game.crash_output, "Godot's own trace is missing\n" + game.crash_output


def test_other_thread(game):
    _, dump = crash_and_send(game, "thread", OTHER_THREAD)
    assert dump.crash_thread != dump.threads[0], "the crash is on the main thread"


def test_abort(game):
    crash_and_send(game, "abort", ABORT, in_library=False)


def test_engine_abort(game):
    crash_and_send(game, "engine_abort", ENGINE_ABORT, in_library=False)


def test_no_answer(game):
    game.run("build=silent", f"crash={MAIN}", crash=True)
    assert not (game.user / "crashes").exists(), "a report was saved without a yes"
    equal(game.run()["status"], NO_CONSENT, "status")


def test_no_files(game):
    game.run("no_files=1", "build=no_files", "consent=yes", f"crash={MAIN}", crash=True)
    equal(len(game.run("no_files=1", "build=no_files", "until_sent=1")["sent"]), 1, "sent")
    report = Service.reports["no_files"]
    equal((report["has_dump"], report["has_log"]), (False, False), "the files of the report")
    assert not [name for name in Service.files if name[0] == "no_files"], "a file was sent"
    equal(list((game.user / "crashes").iterdir()), [], "the folder after sending")


def test_player_says_no(game):
    game.run("build=no", "consent=yes", f"crash={MAIN}", crash=True)
    equal(len(game.saved()), 1, "the number of saved dumps")
    result = game.run("build=no", "consent=no", "wait=1")
    equal((result["status"], result["pending"]), (NO_CONSENT, []), "the status and the reports")
    equal(list((game.user / "crashes").iterdir()), [], "the folder after a no")
    game.run("build=no", f"crash={MAIN}", crash=True)
    equal(game.saved(), [], "the dumps after a no")
    assert "no" not in Service.tries, "something was sent after a no"


def test_changes_mind(game):
    # Each no stops the capture. The game must still run and end after it.
    game.run("build=mind", "change_consent=600")
    game.run("build=mind", "change_consent=601", f"crash={MAIN}", crash=True)
    equal(len(game.saved()), 1, "the number of saved dumps")


def test_addon_consent(game):
    # The addon saves its file while the game runs. The extension sees it within a second or two.
    game.run("build=addon", "addon_consent=crashes,usage", "wait=2.5", "ids=1", f"crash={MAIN}", crash=True)
    game.run("until_sent=1")
    equal(Service.reports["addon"].get("install_id"), "a0123456789abcdef0123456789abcde", "install_id")
    equal(Service.reports["addon"].get("play_session_id"), "b0123456789abcdef0123456789abcde", "play_session_id")


def test_consent_without_dump(game):
    # A yes to words that named no crash dump is no yes to one. A newer answer counts again.
    game.run("build=short", "addon_consent=crashes,without_dump", "wait=2.5", f"crash={MAIN}", crash=True)
    equal(len(game.saved()), 0, "the number of saved dumps")
    game.run("build=short", "addon_consent=crashes,without_dump", "consent=yes", f"crash={MAIN}", crash=True)
    equal(len(game.saved()), 1, "the number of saved dumps after a new yes")


def test_with_the_addon(game):
    # The answer that the real addon saves, from the same ZIP.
    game.run("build=both", "real_addon=1", "wait=2.5", f"crash={MAIN}", crash=True)
    equal(len(game.run("until_sent=1")["sent"]), 1, "sent")
    check_report("both")


def test_server(game):
    """BlaziumGameServer asks who a player is. It needs no native library."""
    players = game.run("server=1")["players"]
    equal(players[0], {"ok": True, "user_uid": APP, "game_uid": APP}, "a good token")
    equal([row["code"] for row in players[1:]], ["already_used", "refused", "bad_request", "bad_request"], "the other answers")


def test_refused(game):
    game.run("build=refused", "consent=yes", f"crash={MAIN}", crash=True)
    result = game.run("until_sent=1")
    equal([row[1:] for row in result["failed"]], [["HTTP 422: The reason.", 422]], "failed")
    result = game.run("wait=2")
    equal([row["state"] for row in result["pending"]], ["refused"], "the state")
    equal(Service.tries.count("refused"), 1, "the number of tries")


def test_service_is_down(game):
    game.run("build=later", "consent=yes", f"crash={MAIN}", crash=True)
    result = game.run("until_sent=1")
    equal([row[2] for row in result["failed"]], [503], "failed")
    equal(len(game.saved()), 1, "the kept dumps")
    equal(len(game.run("until_sent=1")["sent"]), 1, "sent at the third start")
    check_report("later")


def test_freeze(game):
    result = game.run("build=freeze", "consent=yes", "wait=1", "freeze=7000")
    if MACOS or ANDROID:
        return equal(result["pending"], [], "freeze reports")
    equal([row["kind"] for row in result["pending"]], ["hang"], "the waiting reports")
    result = game.run("wait=2")
    equal((len(result["freezes"]), result["sent"]), (1, []), "the question and what was sent without it")
    equal(len(game.run("send_freezes=1", "until_sent=1")["sent"]), 1, "sent")
    check_report("freeze", kind="hang", in_library=False)


def test_steps_aside(game):
    result = game.run("consent=yes", "engine=1")
    equal(result["status"], ENGINE, "the status in Blazium Engine")
    result = game.run(engine_arguments=["--school-project"])
    equal(result["status"], NO_CONSENT, "the status in a school project")


def test_launcher(game):
    result = game.run("launcher=1")["launcher"]
    # The library has no version for macOS and ARM.
    equal(result["available"], not (ANDROID or IOS) and system() in ("windows", "linux.x86_64"), "available")
    equal(result["init"]["ok"], False, "init without a launcher")
    assert result["init"]["code"] in ("no_library", "no_host", "no_config", "not_logged_on"), result
    equal(result["token"]["code"], "not_started", "the token before init")


def test_waiting_bug_reports(game):
    # A stand-in for the SDK library writes down what the extension calls. It does not run on macOS and ARM.
    if ANDROID or IOS or system() not in ("windows", "linux.x86_64"):
        return
    folder = game.home / "game"
    shutil.copytree(game.program.parent, folder)
    game.program = folder / game.program.name
    code = (ROOT / "src/launcher.cpp").read_text(encoding="utf-8")
    names = re.findall(r"F\([^,]+, (\w+),", code[code.index("define REQUIRED_FUNCTIONS") : code.index("define OPTIONAL_FUNCTIONS")])

    def calls(*engine_arguments, new=True):
        source = game.home / "stand_in.c"
        source.write_text("""#include <stdio.h>
#ifdef _WIN32
#define CALL __declspec(dllexport)
#else
#define CALL __attribute__((visibility("default")))
#endif
static void note(const char *text) { FILE *file = fopen("calls.txt", "a"); fputs(text, file); fclose(file); }
CALL int BlaziumAPI_InitFlat(char *message) { note("init "); return 0; }
CALL const char *BlaziumAPI_SaveBugReport() { note("save "); return "{\\"ok\\": true}"; }
""" + ('CALL const char *BlaziumAPI_HoldSavedBugReports(int hold) { note(hold ? "hold=1 " : "hold=0 "); return "{}"; }\n' if new else "")
            + "".join(f"CALL const char *{name}() {{ return 0; }}\n" for name in names if name != "BlaziumAPI_InitFlat"))
        library = folder / ("blazium_api64.dll" if system() == "windows" else "libblazium_api.so")
        library.unlink(missing_ok=True)
        subprocess.run(["gcc", "-shared", "-fPIC", "-o", library.name, str(source.resolve())], cwd=folder, check=True)
        (folder / "calls.txt").unlink(missing_ok=True)
        result = game.run("launcher=1", engine_arguments=engine_arguments)["launcher"]
        equal(result["init"], {"ok": True}, "init with the stand-in")
        return (folder / "calls.txt").read_text().split(), result["saved"].get("code")

    equal(calls("--school-project"), (["hold=1", "init"], "restricted"), "a school project")
    equal(calls("--child-session"), (["hold=1", "init"], "restricted"), "a session of a child")
    equal(calls(), (["hold=0", "init", "save"], None), "a normal session")
    equal(calls("--school-project", new=False), (["init"], "restricted"), "an older library")


def export(godot, folder, preset=None, name=None):
    project = folder / "project"
    shutil.copytree(ROOT / "tests/project", project, ignore=shutil.ignore_patterns(".godot", "addons"))
    release = (ROOT / "VERSION").read_text().strip()
    with zipfile.ZipFile(ROOT / f"dist/blazium_games_godot-{release}.zip") as archive:
        archive.extractall(project)
    settings = project / "project.godot"
    settings.write_text(settings.read_text().replace(":18473/", f":{OPTIONS.port}/"))

    def editor(*arguments):
        done = subprocess.run([str(godot), "--headless", "--path", str(project), *arguments], capture_output=True, timeout=240)
        return (done.stdout + done.stderr).decode("utf-8", "replace")

    version = [int(number) for number in OPTIONS.godot.split(".")]
    if version < [4, 3]:
        presets = project / "export_presets.cfg"
        presets.write_text(presets.read_text().replace('platform="Linux"', 'platform="Linux/X11"'))
    # Godot 4.3 reads the scripts of a new project before it finds the extension, so look at the second time.
    load = ["--import"] if version >= [4, 3] else ["--editor", "--quit-after", "100"]
    editor(*load)
    output = editor(*load)
    assert "SCRIPT ERROR" not in output and "Can't open" not in output, output
    preset = preset or {"windows": "windows", "macos": "macos"}.get(system(), system().replace(".", "_"))
    target = folder / "game" / (name or {"windows": "game.exe", "macos": "game.app"}.get(system(), "game"))
    target.parent.mkdir()
    export_game = ["--export-debug" if OPTIONS.debug else "--export-release", preset, str(target)]
    # On Windows a file lock can outlast the editor process. Retry only the
    # failed save, and still require the exported game to exist and run.
    for delay in (0, 2, 5, 10):
        if delay:
            print(f"Safe save failed for {target.name}. Retrying in {delay}s.", flush=True)
            time.sleep(delay)
        attempt = editor(*export_game)
        output += attempt
        if target.exists() or "Safe save failed" not in attempt or "SCRIPT ERROR" in attempt:
            break
    assert target.exists(), output
    if MACOS and not name:
        target = next((target / "Contents/MacOS").iterdir())
    return target, project


def main():
    tests = {name[5:]: test for name, test in globals().items() if name.startswith("test_")}
    sys.stdout.reconfigure(encoding="utf-8")
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--godot", default="4.8")
    parser.add_argument("--debug", action="store_true", help="Use the debug template.")
    parser.add_argument("--jobs", type=int, default=4)
    parser.add_argument("--port", type=int, default=18473)
    parser.add_argument("only", nargs="*")
    global OPTIONS
    OPTIONS = parser.parse_args()
    godot = fetch(OPTIONS.godot, os.environ.get("GODOT_FOLDER", ROOT / "build/godot"))
    # Letters outside of ASCII, because the names of players have them.
    # Godot 4.1 and 4.2 misspell such folders themselves on Linux and macOS.
    old = OPTIONS.godot.startswith(("4.1", "4.2")) and sys.platform != "win32"
    folder = ROOT / "build" / f"tests {'plain' if old else 'ü 試'} {OPTIONS.port}"
    shutil.rmtree(folder, ignore_errors=True)
    folder.mkdir(parents=True)
    program, project = export(godot, folder)
    server = ThreadingHTTPServer(("127.0.0.1", OPTIONS.port), Service)
    threading.Thread(target=server.serve_forever, daemon=True).start()

    def run(name):
        began = time.monotonic()
        try:
            tests[name](Game(program, folder / "home" / name))
            error = None
        except Exception as problem:
            error = f"{type(problem).__name__}: {problem}"
        print(f"{'FAILED' if error else 'ok':6} {name} ({time.monotonic() - began:.1f} s)" + (f"\n{error}" if error else ""), flush=True)
        return not error

    # The game that the editor plays saves nothing.
    editor = Game(godot, folder / "home/editor")
    done = subprocess.run([str(godot), "--headless", "--path", str(project), "--", "consent=yes"], env=editor.env, capture_output=True, timeout=90)
    results = [json.loads(path.read_text(encoding="utf-8")) for path in (folder / "home/editor").rglob("result.json")] + [
        json.loads(path.read_text(encoding="utf-8")) for path in godot.parent.glob("editor_data/app_userdata/Blazium Games Native Test/result.json")]
    good = [bool(results) and all(result["status"] == EDITOR for result in results)]
    luau = subprocess.run([str(godot), "--headless", "--path", str(project), "--script", "res://luau_test.gd"], env=editor.env, capture_output=True, timeout=90)
    text = (luau.stdout + luau.stderr).decode("utf-8", "replace")
    good.append(luau.returncode == 0 and "LUAU TESTS ENDED" in text and "SCRIPT ERROR" not in text)
    print("ok     luau" if good[1] else f"FAILED luau\n{text}", flush=True)
    print("ok     editor" if good[0] else f"FAILED editor: {results}\n{(done.stdout + done.stderr).decode('utf-8', 'replace')}", flush=True)
    with ThreadPoolExecutor(OPTIONS.jobs) as pool:
        good += pool.map(run, OPTIONS.only or tests)
    print(f"{sum(good)} of {len(good)} tests passed with Godot {OPTIONS.godot} ({'debug' if OPTIONS.debug else 'release'}, {system()})")
    sys.exit(not all(good))


if __name__ == "__main__":
    main()
