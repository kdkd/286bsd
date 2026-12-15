NODE ?= node
NASM ?= nasm
IA16_CC ?= ia16-elf-gcc
IA16_LD ?= ia16-elf-ld

BUILD ?= build/ia16-m4
SHELL_IMAGE ?= build/shell-cf-split.bin
HISTORICAL = vendor/freebsd-2.2.8/usr.bin/m4
SOURCES = $(wildcard $(HISTORICAL)/*.c $(HISTORICAL)/*.h)
PATCH = ports/m4/286bsd.patch
FLAGS = -std=gnu89 -Dlint -DEXTENDED -Dunix -march=i286 -mcmodel=tiny -mcdecl -mprotected-mode \
	-Os -ffreestanding -ffunction-sections -fdata-sections

.PHONY: all
all: $(BUILD)/bsdm4

$(BUILD)/bsdm4: $(SOURCES) $(PATCH) ports/m4/Makefile $(SHELL_IMAGE) tools/ia16.mjs \
	$(wildcard tools/ia16-* rootfs/usr/include/*.h rootfs/usr/include/sys/*.h)
	@mkdir -p "$(BUILD)"
	@set -e; work=$$(mktemp -d "$(BUILD)/m4.XXXXXX"); \
	    trap 'rm -rf "$$work"' EXIT; \
	    cp $(SOURCES) "$$work/"; \
	    patch -s -t -p1 -d "$$work" < "$(PATCH)"; \
	    $(NODE) tools/ia16.mjs layout "$(SHELL_IMAGE)" "$$work/layout" --large-text --heap-bss --stack=8192; \
	    for object in crt setjmp; do \
	        $(NASM) -I src/ -I "$$work/layout/" -f elf32 -o "$$work/$$object.o" "$$work/layout/$$object.asm"; \
	    done; \
	    for source in "$$work/"*.c "$$work/layout/ctype.c" "$$work/layout/getopt.c" "$$work/layout/process.c"; do \
	        object=$$(basename "$$source" .c).o; \
	        $(IA16_CC) $(FLAGS) -I"$$work/layout/include" -Irootfs/usr/include -c "$$source" -o "$$work/$$object"; \
	    done; \
	    runtime=$$($(IA16_CC) $(FLAGS) -print-libgcc-file-name); \
	    $(IA16_LD) --gc-sections -T "$$work/layout/286bsd.ld" -o "$$work/m4.elf" "$$work/"*.o "$$runtime"; \
	    $(NODE) tools/ia16.mjs pack "$(SHELL_IMAGE)" "$$work/m4.elf" "$$work/bsdm4"; \
	    mv "$$work/bsdm4" "$@"
