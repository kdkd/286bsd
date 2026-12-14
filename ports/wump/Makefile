NODE ?= node
NASM ?= nasm
IA16_CC ?= ia16-elf-gcc
IA16_LD ?= ia16-elf-ld

BUILD ?= build/ia16-wump
SHELL_IMAGE ?= build/shell-cf-split.bin
SOURCE = vendor/freebsd-2.2.8/games/wump
PORT = ports/wump
FLAGS = -std=gnu89 -Dlint -march=i286 -mcmodel=tiny -mcdecl -mprotected-mode \
	-Os -ffreestanding -ffunction-sections -fdata-sections

.PHONY: all
all: $(BUILD)/wump

$(BUILD)/wump: $(SOURCE)/wump.c $(SOURCE)/pathnames.h $(PORT)/286bsd.patch \
	$(PORT)/Makefile $(SHELL_IMAGE) tools/ia16.mjs \
	$(wildcard tools/ia16-* rootfs/usr/include/*.h rootfs/usr/include/sys/*.h)
	@mkdir -p "$(BUILD)"
	@set -e; work=$$(mktemp -d "$(BUILD)/wump.XXXXXX"); \
	    trap 'rm -rf "$$work"' EXIT; \
	    cp "$(SOURCE)/wump.c" "$(SOURCE)/pathnames.h" "$$work/"; \
	    patch -s -t -p1 -d "$$work" < "$(PORT)/286bsd.patch"; \
	    $(NODE) tools/ia16.mjs layout "$(SHELL_IMAGE)" "$$work/layout" --large-text --heap-bss; \
	    $(NASM) -I src/ -I "$$work/layout/" -f elf32 -o "$$work/crt.o" "$$work/layout/crt.asm"; \
	    for source in "$$work/wump.c" "$$work/layout/random.c" "$$work/layout/sort.c"; do \
	        object=$$(basename "$$source" .c).o; \
	        $(IA16_CC) $(FLAGS) -I"$$work/layout/include" -Irootfs/usr/include \
	            -c "$$source" -o "$$work/$$object"; \
	    done; \
	    runtime=$$($(IA16_CC) $(FLAGS) -print-libgcc-file-name); \
	    $(IA16_LD) --gc-sections -T "$$work/layout/286bsd.ld" -o "$$work/wump.elf" \
	        "$$work/crt.o" "$$work/wump.o" "$$work/random.o" "$$work/sort.o" "$$runtime"; \
	    $(NODE) tools/ia16.mjs pack "$(SHELL_IMAGE)" "$$work/wump.elf" "$$work/wump"; \
	    mv "$$work/wump" "$@"
