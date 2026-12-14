NODE ?= node
NASM ?= nasm
IA16_CC ?= ia16-elf-gcc
IA16_LD ?= ia16-elf-ld

BUILD ?= build/ia16-logger
SHELL_IMAGE ?= build/shell-cf-split.bin
SOURCE = vendor/freebsd-2.2.8/usr.bin/logger/logger.c
FLAGS = -std=gnu89 -Dlint -include sys/cdefs.h -include strings.h -march=i286 -mcmodel=tiny \
	-mcdecl -mprotected-mode -Os -ffreestanding -ffunction-sections -fdata-sections

.PHONY: all
all: $(BUILD)/logger

$(BUILD)/logger: $(SOURCE) $(SHELL_IMAGE) ports/logger/Makefile tools/ia16.mjs \
	$(wildcard tools/ia16-* rootfs/usr/include/*.h rootfs/usr/include/sys/*.h)
	@mkdir -p "$(BUILD)"
	@set -e; work=$$(mktemp -d "$(BUILD)/logger.XXXXXX"); \
	    trap 'rm -rf "$$work"' EXIT; \
	    $(NODE) tools/ia16.mjs layout "$(SHELL_IMAGE)" "$$work/layout" --large-text; \
	    $(NASM) -I src/ -I "$$work/layout/" -f elf32 -o "$$work/crt.o" "$$work/layout/crt.asm"; \
	    $(IA16_CC) $(FLAGS) -I"$$work/layout/include" -Irootfs/usr/include \
	        -c "$(SOURCE)" -o "$$work/logger.o"; \
	    for unit in accounts ctype environment syslog; do \
	        $(IA16_CC) $(FLAGS) -I"$$work/layout/include" -Irootfs/usr/include \
	            -c "$$work/layout/$$unit.c" -o "$$work/$$unit.o"; \
	    done; \
	    $(IA16_LD) --gc-sections -T "$$work/layout/286bsd.ld" -o "$$work/logger.elf" \
	        "$$work/crt.o" "$$work/logger.o" "$$work/accounts.o" "$$work/ctype.o" \
	        "$$work/environment.o" "$$work/syslog.o"; \
	    $(NODE) tools/ia16.mjs pack "$(SHELL_IMAGE)" "$$work/logger.elf" "$$work/logger"; \
	    mv "$$work/logger" "$@"
