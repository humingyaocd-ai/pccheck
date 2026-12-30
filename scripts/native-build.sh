#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
test "$(uname -m)" = x86_64
gcc -static-pie -fPIE -O2 -Wall -Wextra -Werror -Wformat=2 -fstack-protector-strong -fstack-clash-protection -ftrivial-auto-var-init=zero -D_FORTIFY_SOURCE=3 -Wl,-z,noexecstack,-z,relro,-z,now -s src/native.c -lz -o USB/Linux/bin/pc-native-x64
