# Genesis Dungeon - build:  make   (-> out/rom.bin)
#   needs GDK (SGDK 2.x), m68k-elf-gcc, Java, Python 3 + Pillow + NumPy
#   make test      headless emulator tests (tests/run_tests.sh)
GDK ?= /opt/sgdk
export GDK
CONTENT := tools/content.py tools/art.py tools/art_hd.py tools/art_spr.py tools/proj.py tools/screens.txt tools/gen.py tools/music.py
EXTRA :=

all: data
	$(MAKE) -f sgdk.mk release EXTRA_FLAGS="$(EXTRA)"
	@ls -l out/rom.bin

data: res/banks.bin src/kernels.s res/audio.res src/gen/audio_tab.c

res/audio.res: tools/mkaudio.py tools/mkvgm.py tools/mksfx.py tools/music.py tools/content.py
	python3 tools/mkaudio.py

# (written by mkaudio.py with res/audio.res; src/gen/ is not in git, so a
# fresh checkout - where res/audio.res is already up to date - needs this)
src/gen/audio_tab.c: res/audio.res
	test -f $@ || python3 tools/mkaudio.py

src/kernels.s: tools/mkkernels.py tools/proj.py
	python3 tools/mkkernels.py

res/banks.bin: $(CONTENT) tools/mdpack.py
	cd tools && python3 gen.py ../gen
	cd tools && python3 music.py ../gen
	python3 tools/mdpack.py gen

check:
	cd tools && python3 gen.py --check && python3 balance.py

test: all
	bash tests/run_tests.sh

clean:
	$(MAKE) -f sgdk.mk clean
	rm -f res/banks.bin

.PHONY: all data check test clean
