#!/bin/sh
# Run after building the project compiler in toolchain/. No board required.
set -eu
root=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
key=$(cat "$root"/sdcc/* | cksum | cut -d' ' -f1)
compiler="$root/toolchain/sdcc-$key"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cd "$tmp"
mkdir tools sdcc toolchain
cp "$root/tools/sdcc-local" tools/
cp "$root"/sdcc/* sdcc/
ln -s "$compiler" "toolchain/sdcc-$key"
cat >sample.c <<'C'
#include <stdint.h>
volatile uint32_t input, result;
void main(void) { result = input / 333UL; }
C
"$compiler/bin/sdcc" -mmcs51 -c sample.c -o sample.rel
"$compiler/bin/sdcc" -mmcs51 -o reference.ihx sample.rel
rm sample.rel
tools/sdcc-local -mmcs51 -c sample.c -o sample.rel
tools/sdcc-local -mmcs51 -o local.ihx sample.rel
cmp reference.ihx local.ihx
test "$(grep -c '^-k ' local.lk)" = 1
grep -Fx -- "-k $tmp/toolchain/sdcc-$key/share/sdcc/lib/small" local.lk
if tools/sdcc-local -mmcs51 --model-large -o large.ihx sample.rel; then exit 1; fi
test ! -e large.ihx
# Replace only the fixture symlink with a directory lacking the libraries.
rm "toolchain/sdcc-$key"
mkdir "toolchain/sdcc-$key"
ln -s "$compiler/bin" "toolchain/sdcc-$key/bin"
if tools/sdcc-local -mmcs51 -o missing.ihx sample.rel 2>error; then exit 1; fi
grep -F 'Missing project library' error
test ! -e missing.ihx
echo 'PASS local SDCC runtime matches default, one search path, missing library and incompatible model rejected'
