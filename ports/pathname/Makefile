NODE ?= node
NASM ?= nasm
IA16_CC ?= ia16-elf-gcc
IA16_LD ?= ia16-elf-ld

BUILD ?= build/ia16-pathname
SHELL_IMAGE ?= build/shell-cf-split.bin
SOURCE = vendor/freebsd-2.2.8/usr.bin
FLAGS = -std=gnu89 -Dlint -march=i286 -mcmodel=tiny -mcdecl -mprotected-mode \
	-Os -ffreestanding -ffunction-sections -fdata-sections

.PHONY: all
all: $(BUILD)/basename $(BUILD)/dirname

$(BUILD)/basename: $(SOURCE)/basename/basename.c
$(BUILD)/dirname: $(SOURCE)/dirname/dirname.c

$(BUILD)/basename $(BUILD)/dirname: $(SHELL_IMAGE) ports/pathname/Makefile tools/ia16.mjs \
	$(wildcard tools/ia16-* rootfs/usr/include/*.h rootfs/usr/include/sys/*.h)
	@mkdir -p "$(BUILD)"
	@set -e; work=$$(mktemp -d "$(BUILD)/$(@F).XXXXXX"); \
	    trap 'rm -rf "$$work"' EXIT; \
	    $(NODE) tools/ia16.mjs layout "$(SHELL_IMAGE)" "$$work/layout"; \
	    $(NASM) -I src/ -I "$$work/layout/" -f elf32 -o "$$work/crt.o" "$$work/layout/crt.asm"; \
	    $(IA16_CC) $(FLAGS) -I"$$work/layout/include" -Irootfs/usr/include -include sys/cdefs.h \
	        -c "$(SOURCE)/$(@F)/$(@F).c" -o "$$work/main.o"; \
	    runtime=$$($(IA16_CC) $(FLAGS) -print-libgcc-file-name); \
	    $(IA16_LD) --gc-sections -T "$$work/layout/286bsd.ld" -o "$$work/$(@F).elf" \
	        "$$work/crt.o" "$$work/main.o" "$$runtime"; \
	    $(NODE) tools/ia16.mjs pack "$(SHELL_IMAGE)" "$$work/$(@F).elf" "$$work/$(@F)"; \
	    mv "$$work/$(@F)" "$@"
