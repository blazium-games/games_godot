#!/usr/bin/env python
import json
import sys
from pathlib import Path

from SCons.Errors import UserError

sys.path.insert(0, str(Path(".").resolve()))
from sources import BREAKPAD
from tools.trim_api import generate_trimmed_api

if not Path("godot-cpp/SConstruct").exists():
    raise UserError("godot-cpp is missing. Run: git submodule update --init")

version = Path("VERSION").read_text().strip()

# One library serves the editor, debug exports and release exports. It is built for Godot 4.1, and
# every later version of Godot 4 loads it.
Path("gen").mkdir(exist_ok=True)
api = generate_trimmed_api("godot-cpp/gdextension/extension_api.json", "build_profile.json")
# The bindings refuse a Godot that is older than this. Version 4.1.4 has the same interface as 4.1.
api["header"]["version_patch"] = 0
api = json.dumps(api)
api_file = Path("gen/extension_api.json")
if not api_file.exists() or api_file.read_text() != api:
    api_file.write_text(api)
ARGUMENTS.setdefault("target", "template_release")
ARGUMENTS.setdefault("custom_api_file", str(api_file.resolve()))
ARGUMENTS.setdefault("debug_symbols", "yes")
if sys.platform == "darwin":
    ARGUMENTS.setdefault("macos_deployment_target", "11.0")

env = SConscript("godot-cpp/SConstruct")
platform = env["platform"]
if platform not in BREAKPAD:
    raise UserError("No crash capture for " + platform)

# Error messages name the source file. They need not name the folder of the computer that built it.
root = str(Path(".").resolve())
env.Append(CCFLAGS=["/d1trimfile:" + root + "\\"] if env.get("is_msvc") else ["-ffile-prefix-map=" + root + "/="])

env = env.Clone()
env.Append(CPPPATH=["src", "gen"])
env.Prepend(CPPPATH=["thirdparty/breakpad/src"])
if platform == "windows":
    env.Append(LIBS=["advapi32", "dbghelp", "ole32", "shell32", "user32"])
    # Breakpad would end its thread by force. If that thread holds the lock of the heap then, the game stands still.
    env.Append(CPPDEFINES=["BREAKPAD_NO_TERMINATE_THREAD"])
    if env.get("is_msvc"):
        # The C++ runtime is linked in. The C runtime is the one of Windows, which the game uses as
        # well: only so does the handler for abort() see an abort in the game.
        env.Append(LINKFLAGS=["/NODEFAULTLIB:libucrt.lib", "/DEFAULTLIB:ucrt.lib", "/PDBALTPATH:%_PDB%"])
        env.Append(CCFLAGS=["/W3", "/wd4244", "/wd4267"])  # Both come from the headers of godot-cpp.
elif platform == "linux":
    env.Append(LIBS=["pthread", "dl"], LINKFLAGS=["-Wl,--build-id"])
    env.Append(CCFLAGS=["-Wall"])
elif platform == "android":
    # The C++ runtime is linked in. The name inside the library tells a report which file of the
    # APK it is, and new devices load only libraries that fit memory pages of 16 KB.
    env.Append(LIBS=["dl", "log"], LINKFLAGS=["-static-libstdc++", "-Wl,--build-id", "-Wl,-z,max-page-size=16384"])
    env.Append(LINKFLAGS=["-Wl,-soname,libblazium_games_native." + env["arch"] + ".so"])
    env.Append(CCFLAGS=["-Wall"], ASPPFLAGS=[flag for flag in env["LINKFLAGS"] if str(flag).startswith("--target=")])
else:
    env.Append(CCFLAGS=["-Wall"])
    if platform == "ios":
        # Breakpad keeps its memory in the same way as on a Mac.
        env.Append(CCFLAGS=["-fvisibility=hidden"], CPPDEFINES={"USE_PROTECTED_ALLOCATIONS": 0})
    env.Append(LINKFLAGS=["-framework", "CoreFoundation", "-framework", "CoreServices", "-framework", "Foundation"])

def write_version(target, source, env):
    number = source[0].get_text_contents().strip()
    Path(str(target[0])).write_text('#pragma once\n#define BLAZIUM_GAMES_GODOT_VERSION "%s"\n' % number)

env.Command("gen/version.h", "VERSION", write_version)

def write_docs(target, source, env):
    # Each file ends with a zero, and so does the list.
    text = "".join(Path(str(file)).read_text(encoding="utf-8") + "\0" for file in source).encode()
    Path(str(target[0])).write_text("static const char DOCS[] = {" + ",".join(str(byte if byte < 128 else byte - 256) for byte in text) + ",0};\n")

env.Command("gen/docs.h", sorted(Glob("doc_classes/*.xml"), key=str), write_docs)

breakpad = env.Clone()
breakpad.Append(CPPDEFINES=["UNICODE", "_UNICODE", "_SILENCE_STDEXT_ARR_ITERS_DEPRECATION_WARNING"] if platform == "windows" else [])
if env.get("is_msvc"):
    breakpad["CCFLAGS"] = [f for f in breakpad["CCFLAGS"] if not str(f).startswith("/w") and f != "/W3"] + ["/w"]
else:
    breakpad.Append(CCFLAGS=["-w"])

objects = [env.SharedObject("build/src/" + f.stem + env["suffix"], str(f)) for f in sorted(Path("src").glob("*.cpp"))]
for name in BREAKPAD[platform]:
    path = Path(name)
    objects.append(breakpad.SharedObject("build/breakpad/" + str(path.with_suffix("")) + env["suffix"], "thirdparty/breakpad/src/" + name))

folder = "addons/blazium_games_native/bin/" + platform
name = "blazium_games_native" + ("" if platform == "macos" else "." + env["arch"])
if platform == "ios":
    # Godot links the library into the app. tools/build_ios.sh makes one file of these two.
    library = env.StaticLibrary("build/ios/libobjects" + env["suffix"] + ".a", objects)
    library += [lib for lib in env["LIBS"] if not isinstance(lib, str)]
else:
    library = env.SharedLibrary("%s/%s%s%s" % (folder, "" if platform == "windows" else "lib", name, env["SHLIBSUFFIX"]), objects)
Default(library)
