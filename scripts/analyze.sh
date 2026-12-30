#!/bin/sh
set -eu
cd "$(dirname "$0")/../src"
for f in *.c;do
 echo "gcc -fanalyzer $f"
 case $f in
 native.c) gcc -c -fanalyzer -Wno-analyzer-malloc-leak -o /dev/null "$f";;
 *) core=0; if [ "$f" = cli.c ];then core=1;fi
 gcc -c -fanalyzer -ffreestanding -fshort-wchar -fno-builtin -DCORE_BUILD="$core" '-DCOLLECTOR_VERSION_WIDE=L"2.5.2.0"' -o /dev/null "$f";;
 esac
done
