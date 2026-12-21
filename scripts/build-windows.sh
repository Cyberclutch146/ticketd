#!/usr/bin/env bash
# Cross-builds a self-contained Windows package (ticketd.exe, no installs needed on the target PC)
# from Linux / WSL. Needs: sudo apt install mingw-w64 zip curl make
# Output: dist/ticketd-windows/  and  dist/ticketd-windows.zip
set -euo pipefail
cd "$(dirname "$0")/.."
ROOT="$PWD"
CC=x86_64-w64-mingw32-gcc
SQLITE_URL=https://www.sqlite.org/2024/sqlite-amalgamation-3460100.zip
MHD_URL=https://ftpmirror.gnu.org/libmicrohttpd/libmicrohttpd-1.0.1.tar.gz
W="$ROOT/build-win"; mkdir -p "$W"; cd "$W"

[ -f sqlite3.c ] || { curl -fsSL "$SQLITE_URL" -o sqlite.zip && unzip -qj sqlite.zip '*/sqlite3.c' '*/sqlite3.h' && rm sqlite.zip; }

if [ ! -f mhd/lib/libmicrohttpd.a ]; then
  [ -d libmicrohttpd-1.0.1 ] || { curl -fsSL "$MHD_URL" | tar xz; }
  ( cd libmicrohttpd-1.0.1 &&
    ./configure --host=x86_64-w64-mingw32 --prefix="$W/mhd" --disable-shared --enable-static \
      --disable-https --disable-curl --disable-doc --disable-examples --disable-httpupgrade >/dev/null &&
    make -j"$(nproc)" >/dev/null && make install >/dev/null )
fi

$CC -O2 -c -DSQLITE_OMIT_LOAD_EXTENSION sqlite3.c -o sqlite3.o

OUT="$ROOT/dist/ticketd-windows"; rm -rf "$OUT"; mkdir -p "$OUT"
$CC -O2 -std=c11 -Wall -Wextra -DMHD_W32LIB -I"$W" -I"$W/mhd/include" \
  "$ROOT"/src/main.c "$ROOT"/src/http.c "$ROOT"/src/handlers.c "$ROOT"/src/auth.c "$ROOT"/src/json.c \
  "$ROOT"/src/db.c "$ROOT"/src/util.c sqlite3.o -o "$OUT/ticketd.exe" \
  -static -L"$W/mhd/lib" -lmicrohttpd -lws2_32 -lbcrypt

cp -r "$ROOT/web" "$ROOT/sql" "$OUT/"
cp "$ROOT/windows/Start Ticket Site.bat" "$ROOT/windows/Reset Admin Password.bat" "$ROOT/windows/READ ME FIRST.txt" "$OUT/"
( cd "$ROOT/dist" && rm -f ticketd-windows.zip && zip -qr ticketd-windows.zip ticketd-windows )
echo "Built: $ROOT/dist/ticketd-windows.zip"
