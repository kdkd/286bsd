NODE ?= node
NASM ?= nasm
IA16_CC ?= ia16-elf-gcc
IA16_LD ?= ia16-elf-ld

BUILD ?= build/ia16-ls
SHELL_IMAGE ?= build/shell-cf-split.bin
FLAGS = -std=gnu89 -march=i286 -mcmodel=tiny -mcdecl -mprotected-mode \
    -Os -ffreestanding -ffunction-sections -fdata-sections

.PHONY: all
all: $(BUILD)/ls

$(BUILD)/ls: ports/ls/ls.c ports/ls/Makefile ports/extra/realpath.c $(SHELL_IMAGE) tools/ia16.mjs \
    $(wildcard tools/ia16-* rootfs/usr/include/*.h rootfs/usr/include/sys/*.h)
	@mkdir -p "$(BUILD)"
	@set -e; work=$$(mktemp -d "$(BUILD)/ls.XXXXXX"); \
	    trap 'rm -rf "$$work"' EXIT; \
	    $(NODE) tools/ia16.mjs layout "$(SHELL_IMAGE)" "$$work/layout" --large-text --heap-bss; \
	    $(NASM) -I src/ -I "$$work/layout/" -f elf32 -o "$$work/crt.o" "$$work/layout/crt.asm"; \
	    for source in ports/ls/ls.c "$$work/layout/path.c" "$$work/layout/scandir.c"; do \
	        object=$$(basename "$$source" .c).o; \
	        $(IA16_CC) $(FLAGS) -I"$$work/layout/include" -Irootfs/usr/include \
	            -c "$$source" -o "$$work/$$object"; \
	    done; \
	    runtime=$$($(IA16_CC) $(FLAGS) -print-libgcc-file-name); \
	    $(IA16_LD) --gc-sections -T "$$work/layout/286bsd.ld" -o "$$work/ls.elf" \
	        "$$work/"*.o "$$runtime"; \
	    $(NODE) tools/ia16.mjs pack "$(SHELL_IMAGE)" "$$work/ls.elf" "$$work/ls"; \
	    mv "$$work/ls" "$@"
