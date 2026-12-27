#!/bin/bash
# build-core.sh: Builds the Fuse engine and libspectrum for iOS
# Copyright (c) 2026 Viktor (GitHub: Viktor318)
#
# This program is free software; you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation; either version 2 of the License, or
# (at your option) any later version.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.

# Usage (on macOS, with Xcode, automake, libtool and pkg-config):
#   ios/build-core.sh iphoneos          for the iPad and the iPhone
#   ios/build-core.sh iphonesimulator   for the simulator, on this kind of Mac
#
# The result, ios/build/<sdk>/libfusecore.a, holds the engine, our user
# interface functions (ios/engine) and libspectrum.

set -euo pipefail

SDK="${1:?iphoneos or iphonesimulator}"
MIN_IOS="${MIN_IOS:-17.4}"
LIBSPECTRUM_REPO="${LIBSPECTRUM_REPO:-https://github.com/fuse-emulator/libspectrum.git}"

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$ROOT/ios/build/$SDK"
SRC="$ROOT/ios/build/src"
PREFIX="$OUT/prefix"
JOBS="$(sysctl -n hw.ncpu)"

case "$SDK" in
  iphoneos) TARGET="arm64-apple-ios$MIN_IOS" ;;
  iphonesimulator) TARGET="$(uname -m)-apple-ios$MIN_IOS-simulator" ;;
  *) echo "Unknown SDK: $SDK" >&2; exit 1 ;;
esac

SYSROOT="$(xcrun --sdk "$SDK" --show-sdk-path)"
export CC="$(xcrun --sdk "$SDK" --find clang) -target $TARGET -isysroot $SYSROOT"
export AR="$(xcrun --sdk "$SDK" --find ar)"
export RANLIB="$(xcrun --sdk "$SDK" --find ranlib)"
export CFLAGS="-O2 -g"
# The tools that run during the build are for the Mac itself
export CC_FOR_BUILD="$(xcrun --sdk macosx --find clang) -isysroot $(xcrun --sdk macosx --show-sdk-path)"

# Not the same text even with the same processor, so that configure takes it
# as a cross build
case "$TARGET" in
  arm64-*) HOST="aarch64-apple-darwin" ;;
  *) HOST="x86_64-apple-darwin" ;;
esac
CROSS=( --build="$(uname -m | sed s/arm64/aarch64/)-apple-darwin$(uname -r)"
        --host="$HOST" )

mkdir -p "$OUT/libspectrum" "$OUT/fuse" "$SRC"

# For the About window, see project.yml
cat > "$ROOT/ios/build/version.xcconfig" <<END
FUSE_ENGINE_VERSION = $(sed -n 's/^m4_define(\[fuse_version\], \[\(.*\)\])$/\1/p' "$ROOT/configure.ac")
FUSE_BUILD_DATE = $(date +%Y-%m-%d)
FUSE_COMMIT = $(git -C "$ROOT" rev-parse --short=8 HEAD 2>/dev/null || echo "?")
END
cat "$ROOT/ios/build/version.xcconfig"

for try in 1 2 3 4 5; do
  [ -d "$SRC/libspectrum" ] && break
  git clone --depth 1 "$LIBSPECTRUM_REPO" "$SRC/libspectrum" || sleep 15
done
[ -f "$SRC/libspectrum/configure" ] || ( cd "$SRC/libspectrum" && ./autogen.sh )
[ -f "$ROOT/configure" ] || ( cd "$ROOT" && ./autogen.sh )

cd "$OUT/libspectrum"
[ -f Makefile ] || "$SRC/libspectrum/configure" \
  "${CROSS[@]}" --prefix="$PREFIX" --with-fake-glib \
  --without-libgcrypt --without-libaudiofile --disable-shared
make -j"$JOBS" install

cd "$OUT/fuse"
export PKG_CONFIG_LIBDIR="$PREFIX/lib/pkgconfig"
[ -f Makefile ] || LIBSPECTRUM_CFLAGS="-I$PREFIX/include" \
  LIBSPECTRUM_LIBS="-L$PREFIX/lib -lspectrum -lbz2 -lz" \
  "$ROOT/configure" "${CROSS[@]}" --with-null-ui \
  --with-audio-driver=coreaudio --without-libxml2 --without-png \
  --without-gtk --without-x --disable-shared --disable-desktop-integration \
  --disable-internal-tests
# FUSE_IOS: see i18n.c
make -j"$JOBS" CPPFLAGS=-DFUSE_IOS libfuse.la
make -j"$JOBS" CPPFLAGS=-DFUSE_IOS ui.o menu.o uimedia.o ui/no_widget.o ui/null/options.o settings-file.o

for source in "$ROOT"/ios/engine/*.c; do
  [ -e "$source" ] || continue
  $CC $CFLAGS -DHAVE_CONFIG_H -I. -I"$ROOT" -I"$PREFIX/include" \
    -c "$source" -o "ios_$(basename "$source" .c).o"
done

rm -f "$OUT/libfusecore.a"
xcrun libtool -static -o "$OUT/libfusecore.a" .libs/libfuse.a \
  ui.o menu.o uimedia.o ui/no_widget.o ui/null/options.o settings-file.o \
  $(ls ios_*.o 2>/dev/null) "$PREFIX/lib/libspectrum.a"
ls -l "$OUT/libfusecore.a"
