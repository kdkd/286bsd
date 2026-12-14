NODE ?= node
NASM ?= nasm
IA16_CC ?= ia16-elf-gcc
IA16_LD ?= ia16-elf-ld

BUILD ?= build/ia16-comm
SHELL_IMAGE ?= build/shell-cf-split.bin
SOURCE = vendor/freebsd-2.2.8/usr.bin/comm/comm.c
FLAGS = -std=gnu89 -Dlint -DLINE_MAX=2048 -include sys/cdefs.h \
	-march=i286 -mcmodel=tiny -mcdecl -mprotected-mode \
	-Os -ffreestanding -ffunction-sections -fdata-sections

.PHONY: all
all: $(BUILD)/comm

$(BUILD)/comm: $(SOURCE) $(SHELL_IMAGE) ports/comm/Makefile tools/ia16.mjs \
	$(wildcard tools/ia16-* rootfs/usr/include/*.h rootfs/usr/include/sys/*.h)
	@mkdir -p "$(BUILD)"
	@set -e; work=$$(mktemp -d "$(BUILD)/comm.XXXXXX"); \
	    trap 'rm -rf "$$work"' EXIT; \
	    $(NODE) tools/ia16.mjs layout "$(SHELL_IMAGE)" "$$work/layout" --large-text --stack=6144; \
	    $(NASM) -I src/ -I "$$work/layout/" -f elf32 -o "$$work/crt.o" "$$work/layout/crt.asm"; \
	    $(IA16_CC) $(FLAGS) -I"$$work/layout/include" -Irootfs/usr/include \
	        -c "$(SOURCE)" -o "$$work/comm.o"; \
	    $(IA16_LD) --gc-sections -T "$$work/layout/286bsd.ld" -o "$$work/comm.elf" \
	        "$$work/crt.o" "$$work/comm.o"; \
	    $(NODE) tools/ia16.mjs pack "$(SHELL_IMAGE)" "$$work/comm.elf" "$$work/comm"; \
	    mv "$$work/comm" "$@"
