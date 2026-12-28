#!/usr/bin/env bash
#
# Build the emulator for the browser with the Emscripten container.
#
#   scripts/build-web.sh [output directory]      (default: build/web)
#
# The tree is copied into a Docker volume first, so the native build next to
# it stays as it is and later runs only compile what changed.
#
# Writes rosco.js, rosco.wasm and the m68k ROM set. Optimised for size: it is
# a download, and still runs at many times the speed of the board.

set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
OUT="${1:-$ROOT/build/web}"
IMAGE="${EMSDK_IMAGE:-emscripten/emsdk:7.0.5}"
VOLUME="${WEB_BUILD_VOLUME:-rosco-emulator-web}"

mkdir -p "$OUT"
OUT="$(cd "$OUT" && pwd)"

docker run --rm -i \
	-v "$ROOT:/tree:ro" -v "$VOLUME:/src" -v "$OUT:/out" \
	-e JOBS="${JOBS:-}" -e MAKE_ARGS="${MAKE_ARGS:-}" "$IMAGE" bash -euo pipefail <<'EOF'
mkdir -p /src/tree
cd /tree
# cp -u keeps timestamps, so make sees only real changes
cp -au makefile dist.mak COPYING scripts src 3rdparty uismall.bdf /src/tree/
cd /src/tree
rm -rf 3rdparty/genie/bin/darwin
emmake make ${MAKE_ARGS:-} -j"${JOBS:-$(nproc)}" OSD=web TARGETOS=asmjs REGENIE=1 OPTIMIZE=s \
	SYMBOLS=0 STRIP_SYMBOLS=1 NOWERROR=1 PYTHON_EXECUTABLE=python3
cp rosco.js rosco.wasm /out/
EOF

cp "$ROOT/roms/rosco_m68k_010.zip" "$OUT/"
ls -l "$OUT"
