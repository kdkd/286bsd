NODE ?= node
NASM ?= nasm
IA16_CC ?= ia16-elf-gcc
IA16_LD ?= ia16-elf-ld

SED_SPLIT ?= 0
ifeq ($(SED_SPLIT),1)
BUILD ?= build/ia16-sed-split
REGEX_BUILD ?= build/ia16-regex-split
MODEL = small
LAYOUT_FLAGS = --split-text
PACK_FLAGS = --split-text
else
BUILD ?= build/ia16-sed
REGEX_BUILD ?= build/ia16-regex
MODEL = tiny
LAYOUT_FLAGS = --large-text --heap-bss
endif
SHELL_IMAGE ?= build/shell-cf-split.bin
HISTORICAL = vendor/freebsd-2.2.8/usr.bin/sed
SOURCES = $(wildcard $(HISTORICAL)/*.c $(HISTORICAL)/*.h)
PATCH = ports/sed/286bsd.patch
FLAGS = -std=gnu89 -Dlint -march=i286 -mcmodel=$(MODEL) -mcdecl -mprotected-mode \
	-Os -ffreestanding -ffunction-sections -fdata-sections

.PHONY: all
all: $(BUILD)/bsdsed

$(REGEX_BUILD)/libregex.a:
	$(MAKE) -f ports/regex/Makefile NODE="$(NODE)" MODEL="$(MODEL)" BUILD="$(REGEX_BUILD)"

$(BUILD)/bsdsed: $(SOURCES) $(PATCH) ports/sed/Makefile $(SHELL_IMAGE) $(REGEX_BUILD)/libregex.a \
	tools/ia16.mjs $(wildcard tools/ia16-* rootfs/usr/include/*.h rootfs/usr/include/sys/*.h)
	@mkdir -p "$(BUILD)"
	@set -e; work=$$(mktemp -d "$(BUILD)/sed.XXXXXX"); \
	    trap 'rm -rf "$$work"' EXIT; \
	    cp $(SOURCES) "$$work/"; \
	    patch -s -t -p1 -d "$$work" < "$(PATCH)"; \
	    $(NODE) tools/ia16.mjs layout "$(SHELL_IMAGE)" "$$work/layout" $(LAYOUT_FLAGS) --stack=8192; \
	    $(NASM) -I src/ -I "$$work/layout/" -f elf32 -o "$$work/crt.o" "$$work/layout/crt.asm"; \
	    for source in "$$work/"*.c "$$work/layout/ctype.c" "$$work/layout/locale.c"; do \
	        object=$$(basename "$$source" .c).o; \
	        $(IA16_CC) $(FLAGS) -I"$$work/layout/include" -I"$(REGEX_BUILD)/include" -Irootfs/usr/include \
	            -c "$$source" -o "$$work/$$object"; \
	    done; \
	    runtime=$$($(IA16_CC) $(FLAGS) -print-libgcc-file-name); \
	    $(IA16_LD) --gc-sections -T "$$work/layout/286bsd.ld" -o "$$work/bsdsed.elf" \
	        "$$work/"*.o "$(REGEX_BUILD)/libregex.a" "$$runtime"; \
	    $(NODE) tools/ia16.mjs pack "$(SHELL_IMAGE)" "$$work/bsdsed.elf" "$$work/bsdsed" $(PACK_FLAGS); \
	    mv "$$work/bsdsed" "$@"
