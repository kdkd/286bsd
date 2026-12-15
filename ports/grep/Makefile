NODE ?= node
NASM ?= nasm
IA16_CC ?= ia16-elf-gcc
IA16_LD ?= ia16-elf-ld

BUILD ?= build/ia16-grep
REGEX_BUILD ?= build/ia16-regex
SHELL_IMAGE ?= build/shell-cf-split.bin
FLAGS = -std=gnu89 -march=i286 -mcmodel=tiny -mcdecl -mprotected-mode \
	-Os -ffreestanding -ffunction-sections -fdata-sections

.PHONY: all
all: $(BUILD)/grep

$(REGEX_BUILD)/libregex.a:
	$(MAKE) -f ports/regex/Makefile NODE="$(NODE)" BUILD="$(REGEX_BUILD)"

$(BUILD)/grep: ports/grep/grep.c $(SHELL_IMAGE) ports/grep/Makefile $(REGEX_BUILD)/libregex.a \
	tools/ia16.mjs $(wildcard tools/ia16-* rootfs/usr/include/*.h rootfs/usr/include/sys/*.h)
	@mkdir -p "$(BUILD)"
	@set -e; work=$$(mktemp -d "$(BUILD)/grep.XXXXXX"); \
	    trap 'rm -rf "$$work"' EXIT; \
	    $(NODE) tools/ia16.mjs layout "$(SHELL_IMAGE)" "$$work/layout" --large-text --heap-bss --stack=8192; \
	    $(NASM) -I src/ -I "$$work/layout/" -f elf32 -o "$$work/crt.o" "$$work/layout/crt.asm"; \
	    for source in "$<" "$$work/layout/ctype.c" "$$work/layout/getline.c"; do \
	        object=$$(basename "$$source" .c).o; \
	        $(IA16_CC) $(FLAGS) -I"$$work/layout/include" -I"$(REGEX_BUILD)/include" -Irootfs/usr/include \
	            -c "$$source" -o "$$work/$$object"; \
	    done; \
	    runtime=$$($(IA16_CC) $(FLAGS) -print-libgcc-file-name); \
	    $(IA16_LD) --gc-sections -T "$$work/layout/286bsd.ld" -o "$$work/grep.elf" \
	        "$$work/"*.o "$(REGEX_BUILD)/libregex.a" "$$runtime"; \
	    $(NODE) tools/ia16.mjs pack "$(SHELL_IMAGE)" "$$work/grep.elf" "$$work/grep"; \
	    mv "$$work/grep" "$@"
