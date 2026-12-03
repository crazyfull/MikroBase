#!/usr/bin/env bash
# Builds SQLite from the official source mirror on GitHub as a STATIC library, with the
# options MikroBase wants (thread safe, no dlopen, WAL friendly), into libs/sqlite.
# When libs/sqlite exists CMake uses it instead of the system libsqlite3.a.
#
#   scripts/BuildSqlite.sh [output-dir]
# Output (default libs/sqlite):  lib/libsqlite3.a  include/sqlite3.h
# Needs: git, gcc, make.  (tclsh is not needed: the SQLite build falls back to its bundled jimsh.)
# Environment: SQLITE_TAG (default version-3.54.1), SQLITE_WORK_DIR (default build-deps/sqlite-src).
set -euo pipefail

SQLITE_TAG="${SQLITE_TAG:-version-3.54.1}"
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
OUT="${1:-$ROOT/libs/sqlite}"
WORK="${SQLITE_WORK_DIR:-$ROOT/build-deps/sqlite-src}"

if [[ -f "$OUT/lib/libsqlite3.a" && -f "$OUT/include/sqlite3.h" ]]; then
    echo "SQLite already built in $OUT"
    exit 0
fi

if [[ ! -d "$WORK/.git" ]]; then
    mkdir -p "$(dirname "$WORK")"
    git clone --depth 1 --branch "$SQLITE_TAG" https://github.com/sqlite/sqlite "$WORK"
fi

BUILD="$WORK/build-mikrobase"
rm -rf "$BUILD" && mkdir -p "$BUILD"
cd "$BUILD"
../configure >/dev/null
make sqlite3.c >/dev/null

# No dlopen (extension loading) -> the static executable has no runtime dependency on glibc's loader.
gcc -O2 -fPIC -c sqlite3.c -o sqlite3.o \
    -DSQLITE_THREADSAFE=1 \
    -DSQLITE_OMIT_LOAD_EXTENSION=1 \
    -DSQLITE_OMIT_DEPRECATED=1 \
    -DSQLITE_DEFAULT_MEMSTATUS=0 \
    -DSQLITE_DEFAULT_WAL_SYNCHRONOUS=1 \
    -DSQLITE_DQS=0 \
    -DSQLITE_USE_ALLOCA=1 \
    -DSQLITE_ENABLE_STAT4=1
ar rcs libsqlite3.a sqlite3.o

mkdir -p "$OUT/lib" "$OUT/include"
cp libsqlite3.a "$OUT/lib/"
cp sqlite3.h "$OUT/include/"
echo "SQLite ($SQLITE_TAG) installed in $OUT"
