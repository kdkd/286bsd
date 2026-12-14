NODE ?= node
NASM ?= nasm
IA16_CC ?= ia16-elf-gcc
IA16_LD ?= ia16-elf-ld

BUILD ?= build/ia16-env
SHELL_IMAGE ?= build/shell-cf-split.bin
SOURCE = vendor/freebsd-2.2.8/usr.bin/env/env.c
PORT = ports/env
FLAGS = -std=gnu89 -Dlint -march=i286 -mcmodel=tiny -mcdecl -mprotected-mode \
	-Os -ffreestanding -ffunction-sections -fdata-sections

.PHONY: all
all: $(BUILD)/env

$(BUILD)/env: $(SOURCE) $(SHELL_IMAGE) $(PORT)/286bsd.patch $(PORT)/Makefile \
	tools/ia16.mjs $(wildcard tools/ia16-* rootfs/usr/include/*.h rootfs/usr/include/sys/*.h)
	@mkdir -p "$(BUILD)"
	@set -e; work=$$(mktemp -d "$(BUILD)/env.XXXXXX"); \
	    trap 'rm -rf "$$work"' EXIT; \
	    cp "$(SOURCE)" "$$work/env.c"; \
	    patch -s -t -p1 -d "$$work" < "$(PORT)/286bsd.patch"; \
	    $(NODE) tools/ia16.mjs layout "$(SHELL_IMAGE)" "$$work/layout"; \
	    $(NASM) -I src/ -I "$$work/layout/" -f elf32 -o "$$work/crt.o" "$$work/layout/crt.asm"; \
	    $(IA16_CC) $(FLAGS) -I"$$work/layout/include" -Irootfs/usr/include \
	        -c "$$work/env.c" -o "$$work/env.o"; \
	    $(IA16_CC) $(FLAGS) -I"$$work/layout/include" -Irootfs/usr/include \
	        -c "$$work/layout/environment.c" -o "$$work/environment.o"; \
	    $(IA16_LD) --gc-sections -T "$$work/layout/286bsd.ld" -o "$$work/env.elf" \
	        "$$work/crt.o" "$$work/env.o" "$$work/environment.o"; \
	    $(NODE) tools/ia16.mjs pack "$(SHELL_IMAGE)" "$$work/env.elf" "$$work/env"; \
	    mv "$$work/env" "$@"
