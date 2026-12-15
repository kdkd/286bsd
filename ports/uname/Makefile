NODE ?= node
NASM ?= nasm
IA16_CC ?= ia16-elf-gcc
IA16_LD ?= ia16-elf-ld

BUILD ?= build/ia16-uname
SHELL_IMAGE ?= build/shell-cf-split.bin
SOURCE = vendor/freebsd-2.2.8/usr.bin/uname/uname.c
FLAGS = -std=gnu89 -Dlint -march=i286 -mcmodel=tiny -mcdecl -mprotected-mode \
	-Os -ffreestanding -ffunction-sections -fdata-sections

.PHONY: all
all: $(BUILD)/uname

$(BUILD)/uname: $(SOURCE) $(SHELL_IMAGE) ports/uname/Makefile tools/ia16.mjs \
	$(wildcard tools/ia16-* rootfs/usr/include/*.h rootfs/usr/include/sys/*.h)
	@mkdir -p "$(BUILD)"
	@set -e; work=$$(mktemp -d "$(BUILD)/uname.XXXXXX"); \
	    trap 'rm -rf "$$work"' EXIT; \
	    $(NODE) tools/ia16.mjs layout "$(SHELL_IMAGE)" "$$work/layout"; \
	    $(NASM) -I src/ -I "$$work/layout/" -f elf32 -o "$$work/crt.o" "$$work/layout/crt.asm"; \
	    $(IA16_CC) $(FLAGS) -I"$$work/layout/include" -Irootfs/usr/include -include sys/cdefs.h \
	        -c "$(SOURCE)" -o "$$work/uname.o"; \
	    $(IA16_CC) $(FLAGS) -I"$$work/layout/include" -Irootfs/usr/include \
	        -c "$$work/layout/sysctl.c" -o "$$work/sysctl.o"; \
	    runtime=$$($(IA16_CC) $(FLAGS) -print-libgcc-file-name); \
	    $(IA16_LD) --gc-sections -T "$$work/layout/286bsd.ld" -o "$$work/uname.elf" \
	        "$$work/crt.o" "$$work/uname.o" "$$work/sysctl.o" "$$runtime"; \
	    $(NODE) tools/ia16.mjs pack "$(SHELL_IMAGE)" "$$work/uname.elf" "$$work/uname"; \
	    mv "$$work/uname" "$@"
