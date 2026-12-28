#!/bin/bash
set -euo pipefail

source_dir="$(cd -- "$(dirname -- "$0")" && pwd)"
build_dir="${RAWSHARE_BUILD_DIR:-$source_dir/build}"
dist_dir="${RAWSHARE_DIST_DIR:-$source_dir/dist}"
archive="$source_dir/vendor/libusb-1.0.29.tar.bz2"
expected_sha="5977fc950f8d1395ccea9bd48c06b3f808fd3c2c961b44b0c2e6e29fc3a70a85"
actual_sha="$(shasum -a 256 "$archive" | awk '{print $1}')"
if [[ "$actual_sha" != "$expected_sha" ]]; then
  echo "libusb source archive checksum does not match." >&2
  exit 1
fi
mkdir -p "$build_dir" "$dist_dir"
build_dir="$(cd "$build_dir" && pwd)"
dist_dir="$(cd "$dist_dir" && pwd)"
if [[ ! -f "$build_dir/libusb-1.0.29/configure" ]]; then
  tar -xjf "$archive" -C "$build_dir"
fi
sdk="$(xcrun --sdk macosx --show-sdk-path)"
compiler="$(xcrun --find clang)"
usb_source="$build_dir/libusb-1.0.29"

for architecture in arm64 x86_64; do
  output="$build_dir/$architecture"
  usb_build="$output/libusb"
  mkdir -p "$usb_build" "$output/fixtures"
  if [[ "$architecture" == arm64 ]]; then
    host="aarch64-apple-darwin"
  else
    host="x86_64-apple-darwin"
  fi
  if [[ ! -f "$usb_build/Makefile" ]]; then
    (
      cd "$usb_build"
      CC="$compiler" CFLAGS="-arch $architecture -isysroot $sdk -mmacosx-version-min=11.0 -O2" \
        LDFLAGS="-arch $architecture -isysroot $sdk -mmacosx-version-min=11.0" \
        "$usb_source/configure" --host="$host" --disable-shared --enable-static \
        --disable-dependency-tracking --disable-examples-build --disable-tests-build
    ) > "$output/configure.log" 2>&1 || { cat "$output/configure.log"; exit 1; }
  fi
  make -C "$usb_build/libusb" -j4 > "$output/libusb-build.log" 2>&1 || { cat "$output/libusb-build.log"; exit 1; }
  flags=(-arch "$architecture" -isysroot "$sdk" -mmacosx-version-min=11.0 -std=c11 -O2 -Wall -Wextra -Werror -pedantic)
  "$compiler" "${flags[@]}" -I "$usb_source/libusb" \
    "$source_dir/main.c" "$source_dir/guid_protocol.c" "$usb_build/libusb/.libs/libusb-1.0.a" \
    -lobjc -framework IOKit -framework CoreFoundation -framework Security -Wl,-dead_strip \
    -o "$output/rawshare-guid-setter"
  "$compiler" "${flags[@]}" "$source_dir/guid_protocol.c" "$source_dir/guid_protocol_tests.c" \
    -o "$output/protocol-tests"
  if /usr/bin/arch "-$architecture" /usr/bin/true 2>/dev/null; then
    /usr/bin/arch "-$architecture" "$output/protocol-tests" "$output/fixtures"
    /usr/bin/arch "-$architecture" "$output/rawshare-guid-setter" --version
    /usr/bin/arch "-$architecture" "$output/rawshare-guid-setter" --help > "$output/help.txt"
  else
    echo "Built $architecture; runtime tests skipped because this Mac cannot execute that architecture."
  fi
done

binary="$dist_dir/rawshare-guid-setter"
xcrun lipo -create "$build_dir/arm64/rawshare-guid-setter" "$build_dir/x86_64/rawshare-guid-setter" -output "$binary"
signing_identity="${RAWSHARE_SIGNING_IDENTITY:--}"
if [[ "$signing_identity" == - ]]; then
  /usr/bin/codesign --force --sign - --identifier io.rawshare.sony-guid-setter "$binary"
else
  /usr/bin/codesign --force --sign "$signing_identity" --timestamp --options runtime \
    --identifier io.rawshare.sony-guid-setter "$binary"
fi
/usr/bin/codesign --verify --strict "$binary"
xcrun lipo "$binary" -verify_arch arm64 x86_64
file "$binary"
echo "Built $binary (macOS 11 or later; Apple Silicon and Intel)."
