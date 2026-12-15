NODE ?= node
NASM ?= nasm
IA16_CC ?= ia16-elf-gcc
IA16_LD ?= ia16-elf-ld

BUILD ?= build/ia16-indent
SHELL_IMAGE ?= build/shell-cf-split.bin
HISTORICAL = vendor/freebsd-2.2.8/usr.bin/indent
SOURCES = $(wildcard $(HISTORICAL)/*.c $(HISTORICAL)/*.h)
PATCH = ports/indent/286bsd.patch
NUMBER = ports/units/number
FLAGS = -std=gnu89 -fcommon -Dlint -march=i286 -mcmodel=tiny -mcdecl -mprotected-mode \
	-Os -ffreestanding -ffunction-sections -fdata-sections

.PHONY: all
all: $(BUILD)/indent

$(BUILD)/indent: $(SOURCES) $(PATCH) $(NUMBER).c $(NUMBER).h ports/indent/Makefile $(SHELL_IMAGE) tools/ia16.mjs \
	$(wildcard tools/ia16-* rootfs/usr/include/*.h rootfs/usr/include/sys/*.h)
	@mkdir -p "$(BUILD)"
	@set -e; work=$$(mktemp -d "$(BUILD)/indent.XXXXXX"); \
	    trap 'rm -rf "$$work"' EXIT; \
	    cp $(SOURCES) "$$work/"; \
	    patch -s -t -p1 -d "$$work" < "$(PATCH)"; \
	    $(NODE) tools/ia16.mjs layout "$(SHELL_IMAGE)" "$$work/layout" --large-text --heap-bss --stack=4096; \
	    $(NASM) -I src/ -I "$$work/layout/" -f elf32 -o "$$work/crt.o" "$$work/layout/crt.asm"; \
	    for source in "$$work/"*.c "$$work/layout/ctype.c" "$$work/layout/atexit.c" "$(NUMBER).c"; do \
	        object=$$(basename "$$source" .c).o; \
	        $(IA16_CC) $(FLAGS) -I"$$work/layout/include" -Irootfs/usr/include -Iports/units \
	            -c "$$source" -o "$$work/$$object"; \
	    done; \
	    runtime=$$($(IA16_CC) $(FLAGS) -print-libgcc-file-name); \
	    $(IA16_LD) --gc-sections -T "$$work/layout/286bsd.ld" -o "$$work/indent.elf" "$$work/"*.o "$$runtime"; \
	    $(NODE) tools/ia16.mjs pack "$(SHELL_IMAGE)" "$$work/indent.elf" "$$work/indent"; \
	    mv "$$work/indent" "$@"
