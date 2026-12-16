NODE ?= node
NASM ?= nasm
IA16_CC ?= ia16-elf-gcc
IA16_LD ?= ia16-elf-ld

BUILD ?= build/ia16-mininasm
SHELL_IMAGE ?= build/shell-cf-split.bin
PORT = ports/mininasm
UPSTREAM = vendor/mininasm-5141e2c5
MININASM = $(UPSTREAM)/mininasm.c
FLAGS = -std=gnu89 -march=i286 -mcmodel=tiny -mcdecl -mprotected-mode \
	-Os -ffreestanding -ffunction-sections -fdata-sections -U__MSDOS__ -UMSDOS

.PHONY: all
all: $(BUILD)/mininasm

$(BUILD)/mininasm: $(MININASM) $(UPSTREAM)/bbprintf.c $(UPSTREAM)/bbprintf.h \
	$(PORT)/compat.h $(PORT)/Makefile \
	$(SHELL_IMAGE) tools/ia16.mjs \
	$(wildcard tools/ia16-* rootfs/usr/include/*.h rootfs/usr/include/sys/*.h)
	@mkdir -p "$(BUILD)"
	@set -e; work=$$(mktemp -d "$(BUILD)/mininasm.XXXXXX"); \
	    trap 'rm -rf "$$work"' EXIT; \
	    $(NODE) tools/ia16.mjs layout "$(SHELL_IMAGE)" "$$work/layout" --split-text --stack=4096; \
	    $(NASM) -I src/ -I "$$work/layout/" -f elf32 -o "$$work/crt.o" "$$work/layout/crt.asm"; \
	    $(IA16_CC) $(FLAGS) -I"$$work/layout/include" -Irootfs/usr/include \
	        -include "$(PORT)/compat.h" -c "$(MININASM)" -o "$$work/mininasm.o"; \
	    $(IA16_CC) $(FLAGS) -I"$$work/layout/include" -Irootfs/usr/include \
	        -c "$$work/layout/ctype.c" -o "$$work/ctype.o"; \
	    runtime=$$($(IA16_CC) $(FLAGS) -print-libgcc-file-name); \
	    $(IA16_LD) --gc-sections -T "$$work/layout/286bsd.ld" -o "$$work/mininasm.elf" \
	        "$$work/crt.o" "$$work/mininasm.o" "$$work/ctype.o" "$$runtime"; \
	    $(NODE) tools/ia16.mjs pack "$(SHELL_IMAGE)" "$$work/mininasm.elf" "$$work/mininasm" --split-text; \
	    mv "$$work/mininasm" "$@"
