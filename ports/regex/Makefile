NODE ?= node
NASM ?= nasm
IA16_CC ?= ia16-elf-gcc
IA16_LD ?= ia16-elf-ld
IA16_AR ?= ia16-elf-ar

MODEL ?= tiny
BUILD ?= build/ia16-regex$(if $(filter small,$(MODEL)),-split)
SHELL_IMAGE ?= build/shell-cf-split.bin
HISTORICAL = vendor/freebsd-2.2.8/lib/libc/regex
SOURCES = $(wildcard $(HISTORICAL)/*.c $(HISTORICAL)/*.h)
PATCH = ports/regex/286bsd.patch
HEADERS = $(wildcard rootfs/usr/include/*.h rootfs/usr/include/sys/*.h)
FLAGS = -std=gnu89 -Dlint -march=i286 -mcmodel=$(MODEL) -mcdecl -mprotected-mode \
	-Os -ffreestanding -ffunction-sections -fdata-sections

.PHONY: all check
all: $(BUILD)/libregex.a
check: $(BUILD)/regex-check

$(BUILD)/include/regex.h: ports/regex/regex.h
	@mkdir -p "$(BUILD)/include"
	cp "$<" "$@"

$(BUILD)/libregex.a: $(SOURCES) $(PATCH) ports/regex/Makefile $(BUILD)/include/regex.h tools/ia16-assert.h $(HEADERS)
	@set -e; work=$$(mktemp -d "$(BUILD)/regex.XXXXXX"); \
	    trap 'rm -rf "$$work"' EXIT; \
	    cp $(SOURCES) "$$work/"; \
	    cp tools/ia16-assert.h "$$work/assert.h"; \
	    patch -s -t -p1 -d "$$work" < "$(PATCH)"; \
	    for name in regcomp regexec regerror regfree; do \
	        $(IA16_CC) $(FLAGS) -I"$$work" -I"$(BUILD)/include" -Irootfs/usr/include \
	            -c "$$work/$$name.c" -o "$$work/$$name.o"; \
	    done; \
	    $(IA16_AR) rcs "$$work/libregex.a" "$$work/"*.o; \
	    mv "$$work/libregex.a" "$@"

$(BUILD)/regex-check: ports/regex/check.c $(BUILD)/libregex.a $(SHELL_IMAGE) tools/ia16.mjs \
	$(wildcard tools/ia16-*)
	@set -e; work=$$(mktemp -d "$(BUILD)/check.XXXXXX"); \
	    trap 'rm -rf "$$work"' EXIT; \
	    $(NODE) tools/ia16.mjs layout "$(SHELL_IMAGE)" "$$work/layout" --large-text --heap-bss --stack=8192; \
	    $(NASM) -I src/ -I "$$work/layout/" -f elf32 -o "$$work/crt.o" "$$work/layout/crt.asm"; \
	    $(IA16_CC) $(FLAGS) -I"$(BUILD)/include" -Irootfs/usr/include \
	        -c ports/regex/check.c -o "$$work/check.o"; \
	    $(IA16_CC) $(FLAGS) -Irootfs/usr/include -c "$$work/layout/ctype.c" -o "$$work/ctype.o"; \
	    runtime=$$($(IA16_CC) $(FLAGS) -print-libgcc-file-name); \
	    $(IA16_LD) --gc-sections -T "$$work/layout/286bsd.ld" -o "$$work/check.elf" \
	        "$$work/crt.o" "$$work/check.o" "$$work/ctype.o" "$(BUILD)/libregex.a" "$$runtime"; \
	    $(NODE) tools/ia16.mjs pack "$(SHELL_IMAGE)" "$$work/check.elf" "$$work/regex-check"; \
	    mv "$$work/regex-check" "$@"
