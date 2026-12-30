#!/bin/sh
set -eu
root=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd)
if [ "$#" -gt 0 ]; then dest=$1; else dest="$root/rebuilt"; fi
src="$root/src"
mkdir -p -- "$dest"
dest=$(CDPATH='' cd -- "$dest" && pwd)

python3 "$src/build.py" "$dest/电脑基础信息核查软件-v2.5.2-x64.exe" desktop-x64
python3 "$src/build.py" "$dest/电脑基础信息核查软件-v2.5.2-x86.exe" desktop-x86
python3 "$src/build.py" "$dest/电脑基础信息核查软件-Core-v2.5.2-x64.exe" core-x64

gcc -shared -fPIC -O2 -fshort-wchar -pthread "$src/test/mock.c" -o "$src/test/mock.so"
python3 "$src/test/test_exe.py" "$dest/电脑基础信息核查软件-v2.5.2-x64.exe"
python3 "$src/test/test_x86.py" "$dest/电脑基础信息核查软件-v2.5.2-x86.exe"
python3 "$src/test/test_exe.py" "$dest/电脑基础信息核查软件-Core-v2.5.2-x64.exe" core
python3 "$src/test/test_security.py" "$dest"
