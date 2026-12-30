#!/bin/sh
set -eu
here=$(cd "$(dirname "$0")" && pwd)
cd "${1:-$here/..}"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
# No 8051 instructions are exercised by the GPIO fixture.
touch "$tmp/8051.h"
sed -n '/^void parse_sfp(void)$/,/^}$/p' cmd_parser.c > "$tmp/speed_command.inc"
cc -std=gnu11 -O1 -g -Wall -Wextra -Werror -Wno-unknown-pragmas \
    -Wno-pointer-sign -Wno-builtin-declaration-mismatch -DRTLP_HOST_TEST \
    -DMACHINE_CHIPSET=RTL8372 -DFRIENDLY_NAME='"Hasivo"' \
    -include test/sdcc_shim.h -I"$tmp" -Itest/stub -I. -Imachine -Ihttpd -Iuip \
    -fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer \
    -ffunction-sections -fdata-sections -Wl,--gc-sections -no-pie \
    "$here/sfp_speed.c" sfp.c timer.c machine/pcb/S600P-4G-1XTG-1SX.c -o "$tmp/test"
"$tmp/test"
