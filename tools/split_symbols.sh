#!/bin/sh
# Moves the symbols of a finished Linux, Android or macOS library into a file of their own.
set -eu
for library in addons/blazium_games_native/bin/linux/*.so; do
	[ -e "$library" ] || continue
	objcopy --only-keep-debug "$library" "$library.debug"
	strip --strip-unneeded "$library"
	(cd "$(dirname "$library")" && objcopy --add-gnu-debuglink="$(basename "$library").debug" "$(basename "$library")")
done
for library in addons/blazium_games_native/bin/android/*.so; do
	[ -e "$library" ] || continue
	tools="$ANDROID_NDK_ROOT/toolchains/llvm/prebuilt/linux-x86_64/bin"
	"$tools/llvm-objcopy" --only-keep-debug "$library" "$library.debug"
	"$tools/llvm-strip" --strip-unneeded "$library"
	(cd "$(dirname "$library")" && "$tools/llvm-objcopy" --add-gnu-debuglink="$(basename "$library").debug" "$(basename "$library")")
done
for library in addons/blazium_games_native/bin/macos/*.dylib; do
	[ -e "$library" ] || continue
	dsymutil "$library" -o "$library.dSYM"
	strip -x "$library"
	# Apple's processors run no code without a signature. This one names nobody.
	codesign --force --sign - "$library"
done
