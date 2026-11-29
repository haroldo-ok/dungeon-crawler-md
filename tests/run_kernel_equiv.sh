#!/bin/bash
# Build the asm and plain-C renderers (full detail) and compare them frame by
# frame (tests/kernel_equiv.py), then rebuild the normal release ROM.
set -e
cd "$(dirname "$0")/.."
T=$(mktemp -d)
make data >/dev/null
make -f sgdk.mk clean >/dev/null; make EXTRA_FLAGS=-DNO_HALF=1 -f sgdk.mk release >/dev/null
cp out/rom.bin $T/asm.bin; cp out/release/symbol.txt $T/asm.sym
make -f sgdk.mk clean >/dev/null; make EXTRA_FLAGS="-DC_KERNELS -DNO_HALF=1" -f sgdk.mk release >/dev/null
cp out/rom.bin $T/c.bin; cp out/release/symbol.txt $T/c.sym
make -f sgdk.mk clean >/dev/null; make >/dev/null
python3 tests/kernel_equiv.py $T/asm.bin $T/asm.sym $T/c.bin $T/c.sym
