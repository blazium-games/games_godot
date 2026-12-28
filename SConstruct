#!/usr/bin/env python
import sys
from pathlib import Path

from SCons.Errors import UserError

sys.path.insert(0, str(Path(".").resolve()))
from sources import BREAKPAD

if not Path("godot-cpp/SConstruct").exists():
    raise UserError("godot-cpp is missing. Run: git submodule update --init")

version = Path("VERSION").read_text().strip()

# One library serves the editor, debug exports and release exports.
ARGUMENTS.setdefault("target", "template_release")
ARGUMENTS.setdefault("api_version", "4.3")
ARGUMENTS.setdefault("build_profile", str(Path("build_profile.json").resolve()))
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
    if env.get("is_msvc"):
        # The C++ runtime is linked in. The C runtime is the one of Windows, which the game uses as
        # well: only so does the handler for abort() see an abort in the game.
        env.Append(LINKFLAGS=["/NODEFAULTLIB:libucrt.lib", "/DEFAULTLIB:ucrt.lib", "/PDBALTPATH:%_PDB%"])
        env.Append(CCFLAGS=["/W3", "/wd4244", "/wd4267"])  # Both come from the headers of godot-cpp.
elif platform == "linux":
    env.Append(LIBS=["pthread", "dl"], LINKFLAGS=["-Wl,--build-id"])
    env.Append(CCFLAGS=["-Wall"])
else:
    env.Append(CCFLAGS=["-Wall"])
    env.Append(LINKFLAGS=["-framework", "CoreFoundation", "-framework", "CoreServices", "-framework", "Foundation"])

def write_version(target, source, env):
    number = source[0].get_text_contents().strip()
    Path(str(target[0])).write_text('#pragma once\n#define BLAZIUM_GAMES_GODOT_VERSION "%s"\n' % number)

env.Command("gen/version.h", "VERSION", write_version)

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
objects.append(env.GodotCPPDocData("gen/doc_data.gen.cpp", source=sorted(Glob("doc_classes/*.xml"), key=str)))

folder = "addons/blazium_games_native/bin/" + platform
name = "blazium_games_native" + ("" if platform == "macos" else "." + env["arch"])
library = env.SharedLibrary("%s/%s%s%s" % (folder, "" if platform == "windows" else "lib", name, env["SHLIBSUFFIX"]), objects)
Default(library)
