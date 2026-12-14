NODE ?= node
NASM ?= nasm
IA16_CC ?= ia16-elf-gcc
IA16_LD ?= ia16-elf-ld

BUILD ?= build/ia16-pathchk
SHELL_IMAGE ?= build/shell-cf-split.bin
SOURCE = vendor/freebsd/usr.bin/pathchk/pathchk.c
PATCH = ports/pathchk/286bsd.patch
FLAGS = -std=gnu89 -march=i286 -mcmodel=tiny -mcdecl -mprotected-mode \
	-Os -ffreestanding -ffunction-sections -fdata-sections

.PHONY: all
all: $(BUILD)/pathchk

$(BUILD)/pathchk: $(SOURCE) $(PATCH) $(SHELL_IMAGE) ports/pathchk/Makefile tools/ia16.mjs \
	$(wildcard tools/ia16-* rootfs/usr/include/*.h rootfs/usr/include/sys/*.h)
	mkdir -p "$(BUILD)"
	@set -e; work=$$(mktemp -d "$(BUILD)/pathchk.XXXXXX"); \
	    trap 'rm -rf "$$work"' EXIT; \
	    cp "$(SOURCE)" "$$work/pathchk.c"; \
	    patch -s -t -p1 -d "$$work" < "$(PATCH)"; \
	    $(NODE) tools/ia16.mjs layout "$(SHELL_IMAGE)" "$$work/layout" --large-text; \
	    $(NASM) -I src/ -I "$$work/layout/" -f elf32 -o "$$work/crt.o" "$$work/layout/crt.asm"; \
	    $(IA16_CC) $(FLAGS) -I"$$work/layout/include" -Irootfs/usr/include -c "$$work/pathchk.c" -o "$$work/pathchk.o"; \
	    $(IA16_CC) $(FLAGS) -I"$$work/layout/include" -Irootfs/usr/include -c "$$work/layout/sysconf.c" -o "$$work/sysconf.o"; \
	    $(IA16_LD) --gc-sections -T "$$work/layout/286bsd.ld" -o "$$work/pathchk.elf" \
	        "$$work/crt.o" "$$work/pathchk.o" "$$work/sysconf.o" "$$($(IA16_CC) $(FLAGS) -print-libgcc-file-name)"; \
	    $(NODE) tools/ia16.mjs pack "$(SHELL_IMAGE)" "$$work/pathchk.elf" "$$work/pathchk"; \
	    mv "$$work/pathchk" "$@"
