NODE ?= node
NASM ?= nasm
IA16_CC ?= ia16-elf-gcc
IA16_LD ?= ia16-elf-ld

BUILD ?= build/ia16-gunzip
SHELL_IMAGE ?= build/shell-cf-split.bin
SOURCE = ports/extra/gunzip.c
FLAGS = -std=gnu99 -DINFLATE_DISK_WINDOW -march=i286 -mcmodel=tiny -mcdecl \
	-mprotected-mode -Os -ffreestanding -ffunction-sections -fdata-sections \
	-fno-inline-functions-called-once

.PHONY: all
all: $(BUILD)/gunzip

$(BUILD)/gunzip: $(SOURCE) ports/extra/inflate.inc $(SHELL_IMAGE) ports/gunzip/Makefile \
	tools/ia16.mjs $(wildcard tools/ia16-* rootfs/usr/include/*.h rootfs/usr/include/sys/*.h)
	@mkdir -p "$(BUILD)"
	@set -e; work=$$(mktemp -d "$(BUILD)/gunzip.XXXXXX"); \
	    trap 'rm -rf "$$work"' EXIT; \
	    $(NODE) tools/ia16.mjs layout "$(SHELL_IMAGE)" "$$work/layout"; \
	    $(NASM) -I src/ -I "$$work/layout/" -f elf32 -o "$$work/crt.o" "$$work/layout/crt.asm"; \
	    $(IA16_CC) $(FLAGS) -Irootfs/usr/include -c "$(SOURCE)" -o "$$work/gunzip.o"; \
	    $(IA16_LD) --gc-sections -T "$$work/layout/286bsd.ld" -o "$$work/gunzip.elf" \
	        "$$work/crt.o" "$$work/gunzip.o"; \
	    $(NODE) tools/ia16.mjs pack "$(SHELL_IMAGE)" "$$work/gunzip.elf" "$$work/gunzip"; \
	    mv "$$work/gunzip" "$@"
