#!/bin/bash
# All tests on the built ROM (out/rom.bin).  Needs the Genesis Plus GX
# libretro core: set GPGX_CORE=/path/to/genesis_plus_gx_libretro.so
set -e
cd "$(dirname "$0")/.."
[ -x tests/gpgx_drive ] || cc -O2 -o tests/gpgx_drive tests/gpgx_drive.c -I "${LIBRETRO_INC:-$(dirname "$GPGX_CORE")/libretro/libretro-common/include}" -ldl
python3 tests/rom_sanity.py out/rom.bin --elf out/release/rom.out
python3 tests/audio.py
python3 tests/play.py
python3 tests/shop_save.py
echo "ALL TESTS PASSED"
