#!/usr/bin/env bash
# Builds BoringSSL as static libraries (libssl.a, libcrypto.a) into libs/boringssl.
# It is needed by libEZRadius (MS-CHAP, MPPE, EAP) and by netRector / RizWEB (HTTPS).
# The build itself is done by the script of the netRector submodule.
#
#   scripts/BuildBoringSsl.sh [prefix]     # default: libs/boringssl
# Needs: git, cmake (>= 3.22), ninja, python3, a C++17 compiler.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
PREFIX="${1:-$ROOT/libs/boringssl}"
BUILDER="$ROOT/third_party/netRector/scripts/build_boringssl.sh"

if [[ -f "$PREFIX/lib/libssl.a" && -f "$PREFIX/lib/libcrypto.a" ]]; then
    echo "BoringSSL already built in $PREFIX"
    exit 0
fi

[[ -f "$BUILDER" ]] || { echo "submodules missing: run  git submodule update --init --depth 1" >&2; exit 1; }
bash "$BUILDER" "$PREFIX"
