#!/bin/bash
# Build the asm and plain-C renderers and compare them frame by frame
# (tests/kernel_equiv.py): full detail only (-DNO_HALF=1), then with the
# half-detail motion frames (the column-pair kernels); then rebuild the
# normal release ROM.
set -e
cd "$(dirname "$0")/.."
T=$(mktemp -d)
make data >/dev/null
for MODE in "-DNO_HALF=1" ""; do
    make -f sgdk.mk clean >/dev/null; make EXTRA_FLAGS="$MODE" -f sgdk.mk release >/dev/null
    cp out/rom.bin $T/asm.bin; cp out/release/symbol.txt $T/asm.sym
    make -f sgdk.mk clean >/dev/null; make EXTRA_FLAGS="-DC_KERNELS $MODE" -f sgdk.mk release >/dev/null
    cp out/rom.bin $T/c.bin; cp out/release/symbol.txt $T/c.sym
    echo "renderer equivalence (${MODE:-with half detail}):"
    python3 tests/kernel_equiv.py $T/asm.bin $T/asm.sym $T/c.bin $T/c.sym
done
make -f sgdk.mk clean >/dev/null; make >/dev/null
