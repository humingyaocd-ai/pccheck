#!/bin/sh
set -eu
cd "$(dirname "$0")/../src"
tmp=$(mktemp -d ./bench.XXXXXXXX)
trap 'rm -f "$tmp/bench"; rmdir "$tmp"' EXIT
gcc -O2 -fshort-wchar -ffunction-sections -fdata-sections -Wl,--gc-sections -DCORE_BUILD=0 test/bench_snapshot.c -o "$tmp/bench"
"$tmp/bench"
