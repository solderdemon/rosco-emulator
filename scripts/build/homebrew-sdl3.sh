#!/bin/sh
#
# Stands in for "pkg-config sdl3" on a Mac that has SDL3 from Homebrew but no
# pkg-config, which Homebrew does not install along with it. Takes the same
# --exists, --cflags and --libs that scripts/src/osd/sdl3.lua passes to the
# real thing, and ignores everything else.

prefix=
for dir in "${HOMEBREW_PREFIX:-}" /opt/homebrew /usr/local; do
	if [ -n "$dir" ] && [ -f "$dir/include/SDL3/SDL.h" ] && [ -f "$dir/lib/libSDL3.dylib" ]; then
		prefix="$dir"
		break
	fi
done
[ -n "$prefix" ] || exit 1

for arg in "$@"; do
	case "$arg" in
		--cflags) echo "-I$prefix/include" ;;
		--libs)   echo "-L$prefix/lib -lSDL3" ;;
	esac
done
