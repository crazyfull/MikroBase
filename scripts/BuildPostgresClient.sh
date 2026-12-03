#!/usr/bin/env bash
# Builds the PostgreSQL client library (libpq) as STATIC libraries, without any optional
# dependency (no OpenSSL, no GSSAPI, no LDAP, no zlib...), so MikroBase can be linked
# fully static and stays portable.
#
#   scripts/BuildPostgresClient.sh [output-dir]
#
# Output (default libs/postgres):  lib/libpq.a  lib/libpgcommon_shlib.a  lib/libpgport_shlib.a  include/*.h
# (libpq must be linked with the _shlib variants: they export pg_char_to_encoding & co. under the public names)
# Needs: git, gcc, make, perl, bison.  Only the sources libpq needs are downloaded (sparse clone).
# Environment: PG_TAG (default REL_17_6), PG_WORK_DIR (default build-deps/postgres-src).
set -euo pipefail

PG_TAG="${PG_TAG:-REL_17_6}"
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
OUT="${1:-$ROOT/libs/postgres}"
WORK="${PG_WORK_DIR:-$ROOT/build-deps/postgres-src}"

if [[ -f "$OUT/lib/libpq.a" && -f "$OUT/include/libpq-fe.h" ]]; then
    echo "libpq already built in $OUT"
    exit 0
fi

if [[ ! -d "$WORK/.git" ]]; then
    mkdir -p "$(dirname "$WORK")"
    git clone --depth 1 --filter=blob:none --sparse --branch "$PG_TAG" \
        https://github.com/postgres/postgres "$WORK"
fi

cd "$WORK"
git sparse-checkout set config src/include src/port src/common src/interfaces src/makefiles \
    src/template src/tools src/backend

# flex is only needed by the server; libpq does not use it.
FLEX="${FLEX:-/bin/true}" ./configure --prefix="$WORK/install" \
    --without-readline --without-zlib --without-icu --without-openssl --without-gssapi \
    --without-ldap --without-pam --without-systemd --without-libxml --without-libxslt \
    --without-lz4 --without-zstd --disable-nls CFLAGS="-O2 -fPIC" >/dev/null

JOBS="$(nproc 2>/dev/null || echo 2)"
make -C src/backend generated-headers >/dev/null
make -C src/port -j"$JOBS" >/dev/null
make -C src/common -j"$JOBS" >/dev/null
make -C src/interfaces/libpq -j"$JOBS" all-static-lib >/dev/null

mkdir -p "$OUT/lib" "$OUT/include"
cp src/interfaces/libpq/libpq.a src/common/libpgcommon_shlib.a src/port/libpgport_shlib.a "$OUT/lib/"
cp src/interfaces/libpq/libpq-fe.h src/include/postgres_ext.h src/include/pg_config_ext.h "$OUT/include/"
echo "libpq ($PG_TAG) installed in $OUT"
