NODE ?= node
NASM ?= nasm
IA16_CC ?= ia16-elf-gcc
IA16_LD ?= ia16-elf-ld

BUILD ?= build/ia16-ee
SHELL_IMAGE ?= build/shell-cf-split.bin
HISTORICAL = vendor/freebsd-2.2.8/usr.bin/ee
PORT = ports/ee
FLAGS = -std=gnu89 -Dlint -DNO_CATGETS -DCAP -DHAS_UNISTD -DHAS_STDARG \
	-DHAS_STDLIB -DHAS_CTYPE -DEACCES=13 -DEROFS=30 -DETXTBSY=26 \
	-march=i286 -mcmodel=tiny -mcdecl -mprotected-mode \
	-Os -ffreestanding -ffunction-sections -fdata-sections

.PHONY: all
all: $(BUILD)/ee

$(BUILD)/ee: $(HISTORICAL)/ee.c $(PORT)/286bsd.patch $(PORT)/terminal.c \
	$(PORT)/curses.h $(PORT)/Makefile $(SHELL_IMAGE) tools/ia16.mjs \
	$(wildcard tools/ia16-* rootfs/usr/include/*.h rootfs/usr/include/sys/*.h)
	@mkdir -p "$(BUILD)"
	@set -e; work=$$(mktemp -d "$(BUILD)/ee.XXXXXX"); \
	    trap 'rm -rf "$$work"' EXIT; \
	    cp "$(HISTORICAL)/ee.c" "$$work/"; \
	    patch -s -t -p1 -d "$$work" < "$(PORT)/286bsd.patch"; \
	    $(NODE) tools/ia16.mjs layout "$(SHELL_IMAGE)" "$$work/layout" --large-text --heap-bss; \
	    $(NASM) -I src/ -I "$$work/layout/" -f elf32 -o "$$work/crt.o" "$$work/layout/crt.asm"; \
	    for source in "$$work/ee.c" "$(PORT)/terminal.c" "$$work/layout/ctype.c" \
	        "$$work/layout/accounts.c"; do \
	        object=$$(basename "$$source" .c).o; \
	        $(IA16_CC) $(FLAGS) -I"$(PORT)" -I"$$work/layout/include" -Irootfs/usr/include \
	            -c "$$source" -o "$$work/$$object"; \
	    done; \
	    runtime=$$($(IA16_CC) $(FLAGS) -print-libgcc-file-name); \
	    $(IA16_LD) --gc-sections -T "$$work/layout/286bsd.ld" -o "$$work/ee.elf" \
	        "$$work/crt.o" "$$work/ee.o" "$$work/terminal.o" "$$work/ctype.o" \
	        "$$work/accounts.o" "$$runtime"; \
	    $(NODE) tools/ia16.mjs pack "$(SHELL_IMAGE)" "$$work/ee.elf" "$$work/ee"; \
	    mv "$$work/ee" "$@"
