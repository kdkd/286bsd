NODE ?= node
NASM ?= nasm
IA16_CC ?= ia16-elf-gcc
IA16_LD ?= ia16-elf-ld

BUILD ?= build/ia16-head
SHELL_IMAGE ?= build/shell-cf-split.bin
SOURCE = vendor/freebsd-2.2.8/usr.bin/head/head.c
PORT = ports/head
FLAGS = -std=gnu89 -Dlint -march=i286 -mcmodel=tiny -mcdecl -mprotected-mode \
	-Os -ffreestanding -ffunction-sections -fdata-sections

.PHONY: all
all: $(BUILD)/head

$(BUILD)/head: $(SOURCE) $(SHELL_IMAGE) $(PORT)/Makefile $(PORT)/286bsd.patch tools/ia16.mjs \
	$(wildcard tools/ia16-* rootfs/usr/include/*.h rootfs/usr/include/sys/*.h)
	@mkdir -p "$(BUILD)"
	@set -e; work=$$(mktemp -d "$(BUILD)/head.XXXXXX"); \
	    trap 'rm -rf "$$work"' EXIT; \
	    cp "$(SOURCE)" "$$work/head.c"; \
	    patch -s -t -p1 -d "$$work" < "$(PORT)/286bsd.patch"; \
	    $(NODE) tools/ia16.mjs layout "$(SHELL_IMAGE)" "$$work/layout"; \
	    $(NASM) -I src/ -I "$$work/layout/" -f elf32 -o "$$work/crt.o" "$$work/layout/crt.asm"; \
	    for source in "$$work/head.c" "$$work/layout/ctype.c"; do \
	        object=$$(basename "$$source" .c).o; \
	        $(IA16_CC) $(FLAGS) -I"$$work/layout/include" -Irootfs/usr/include -include sys/cdefs.h \
	            -c "$$source" -o "$$work/$$object"; \
	    done; \
	    runtime=$$($(IA16_CC) $(FLAGS) -print-libgcc-file-name); \
	    $(IA16_LD) --gc-sections -T "$$work/layout/286bsd.ld" -o "$$work/head.elf" \
	        "$$work/"*.o "$$runtime"; \
	    $(NODE) tools/ia16.mjs pack "$(SHELL_IMAGE)" "$$work/head.elf" "$$work/head"; \
	    mv "$$work/head" "$@"
