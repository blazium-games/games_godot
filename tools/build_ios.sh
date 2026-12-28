#!/bin/sh
# Builds blazium_games_native.xcframework for iPhones, iPads and the simulator. It needs a Mac with Xcode.
set -eu
out=build/ios
target=addons/blazium_games_native/bin/ios/blazium_games_native.xcframework
rm -rf "$out" "$target"
mkdir -p "$out/device" "$out/simulator" "$(dirname "$target")"

# Joins the objects of one processor type. Only the entry function stays visible, so that another
# extension in the same app can have its own copy of godot-cpp.
join() { # folder, sdk, target triple, suffix of the libraries
	clang -r -nostdlib -target "$3" -isysroot "$(xcrun --sdk "$2" --show-sdk-path)" \
		-Wl,-exported_symbol,_blazium_games_native_init -Wl,-force_load,"build/ios/libobjects$4.a" "godot-cpp/bin/libgodot-cpp$4.a" \
		-o "$out/$1/${3%%-*}.o"
}

minimum=12.0
jobs=$(sysctl -n hw.ncpu)
scons "-j$jobs" platform=ios arch=arm64 ios_min_version=$minimum
join device iphoneos arm64-apple-ios$minimum .ios.template_release.arm64
for arch in arm64 x86_64; do
	scons "-j$jobs" platform=ios arch=$arch ios_simulator=yes ios_min_version=$minimum
	join simulator iphonesimulator $arch-apple-ios$minimum-simulator .ios.template_release.$arch.simulator
done
libtool -static -o "$out/device/libblazium_games_native.a" "$out/device/arm64.o"
for arch in arm64 x86_64; do
	libtool -static -o "$out/simulator/$arch.a" "$out/simulator/$arch.o"
done
lipo -create "$out/simulator/arm64.a" "$out/simulator/x86_64.a" -output "$out/simulator/libblazium_games_native.a"
for file in "$out"/device/libblazium_games_native.a "$out"/simulator/libblazium_games_native.a; do
	strip -S "$file"
	nm -gU "$file" | grep -q _blazium_games_native_init
done
xcodebuild -create-xcframework -library "$out/device/libblazium_games_native.a" -library "$out/simulator/libblazium_games_native.a" -output "$target"
