NODE ?= node
NASM ?= nasm
IA16_CC ?= ia16-elf-gcc
IA16_LD ?= ia16-elf-ld

BUILD ?= build/ia16-units
SHELL_IMAGE ?= build/shell-cf-split.bin
HISTORICAL = vendor/freebsd-2.2.8/usr.bin/units
PORT = ports/units
FLAGS = -std=gnu89 -Dlint -march=i286 -mcmodel=tiny -mcdecl -mprotected-mode \
	-Os -ffreestanding -ffunction-sections -fdata-sections

.PHONY: all
all: $(BUILD)/units $(BUILD)/units.lib

$(BUILD)/units: $(HISTORICAL)/units.c $(HISTORICAL)/pathnames.h $(PORT)/286bsd.patch \
	$(PORT)/number.c $(PORT)/number.h $(PORT)/Makefile $(SHELL_IMAGE) tools/ia16.mjs \
	$(wildcard tools/ia16-* rootfs/usr/include/*.h rootfs/usr/include/sys/*.h)
	@mkdir -p "$(BUILD)"
	@set -e; work=$$(mktemp -d "$(BUILD)/units.XXXXXX"); \
	    trap 'rm -rf "$$work"' EXIT; \
	    cp "$(HISTORICAL)/units.c" "$(HISTORICAL)/pathnames.h" "$$work/"; \
	    patch -s -t -p1 -d "$$work" < "$(PORT)/286bsd.patch"; \
	    $(NODE) tools/ia16.mjs layout "$(SHELL_IMAGE)" "$$work/layout" --large-text --heap-bss; \
	    $(NASM) -I src/ -I "$$work/layout/" -f elf32 -o "$$work/crt.o" "$$work/layout/crt.asm"; \
	    for source in "$$work/units.c" "$(PORT)/number.c" "$$work/layout/ctype.c" \
	        "$$work/layout/getopt.c" "$$work/layout/sort.c"; do \
	        object=$$(basename "$$source" .c).o; \
	        $(IA16_CC) $(FLAGS) -I"$(PORT)" -I"$$work/layout/include" -Irootfs/usr/include \
	            -c "$$source" -o "$$work/$$object"; \
	    done; \
	    runtime=$$($(IA16_CC) $(FLAGS) -print-libgcc-file-name); \
	    $(IA16_LD) --gc-sections -T "$$work/layout/286bsd.ld" -o "$$work/units.elf" \
	        "$$work/crt.o" "$$work/units.o" "$$work/number.o" "$$work/ctype.o" \
	        "$$work/getopt.o" "$$work/sort.o" "$$runtime"; \
	    $(NODE) tools/ia16.mjs pack "$(SHELL_IMAGE)" "$$work/units.elf" "$$work/units"; \
	    mv "$$work/units" "$@"

$(BUILD)/units.lib: $(HISTORICAL)/units.lib
	@mkdir -p "$(BUILD)"
	cp "$<" "$@"
