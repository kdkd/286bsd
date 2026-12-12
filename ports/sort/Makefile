NODE ?= node
NASM ?= nasm
IA16_CC ?= ia16-elf-gcc
IA16_LD ?= ia16-elf-ld

BUILD ?= build/ia16-sort
SHELL_IMAGE ?= build/shell-cf-split.bin
HISTORICAL = vendor/freebsd-2.2.8/gnu/usr.bin/sort
MODULES = sort error long-options version
SOURCES = $(addprefix $(HISTORICAL)/,$(addsuffix .c,$(MODULES)) \
	config.h error.h long-options.h system.h version.h)
PATCH = ports/sort/286bsd.patch
FLAGS = -std=gnu99 -DHAVE_CONFIG_H -D_POSIX_SOURCE -DDEV_BSIZE=512 \
	-march=i286 -mcmodel=tiny -mcdecl -mprotected-mode \
	-Os -ffreestanding -ffunction-sections -fdata-sections
INCLUDES = -I$(BUILD)/src -I$(BUILD)/layout/include -Irootfs/usr/include
OBJECTS = $(addprefix $(BUILD)/,$(addsuffix .o,$(MODULES)) ctype.o getopt.o)

.PHONY: all prepare
all: $(BUILD)/sort
prepare: $(BUILD)/sources.stamp $(BUILD)/layout/crt.asm

$(BUILD)/sources.stamp: $(SOURCES) $(PATCH) ports/sort/Makefile
	mkdir -p "$(BUILD)/src"
	cp $(SOURCES) "$(BUILD)/src/"
	patch -s -t -p1 -d "$(BUILD)/src" < "$(PATCH)"
	touch "$@"

$(BUILD)/layout/crt.asm: $(SHELL_IMAGE) ports/sort/Makefile tools/ia16.mjs $(wildcard tools/ia16-*)
	@mkdir -p "$(BUILD)"
	@set -e; stage="$(BUILD)/layout.$$$$"; trap 'rm -rf "$$stage"' EXIT; \
	    $(NODE) tools/ia16.mjs layout "$(SHELL_IMAGE)" "$$stage" --large-text; \
	    rm -rf "$(BUILD)/layout"; mv "$$stage" "$(BUILD)/layout"

$(BUILD)/sort: $(BUILD)/sources.stamp $(BUILD)/layout/crt.asm ports/sort/Makefile \
	$(wildcard rootfs/usr/include/*.h rootfs/usr/include/sys/*.h)
	$(NASM) -I src/ -I "$(BUILD)/layout/" -f elf32 -o "$(BUILD)/crt.o" "$(BUILD)/layout/crt.asm"
	@set -e; for name in $(MODULES); do \
	    $(IA16_CC) $(FLAGS) $(INCLUDES) -c "$(BUILD)/src/$$name.c" -o "$(BUILD)/$$name.o"; \
	done
	$(IA16_CC) $(FLAGS) $(INCLUDES) -c "$(BUILD)/layout/ctype.c" -o "$(BUILD)/ctype.o"
	$(IA16_CC) $(FLAGS) $(INCLUDES) -c "$(BUILD)/layout/getopt.c" -o "$(BUILD)/getopt.o"
	$(IA16_LD) --gc-sections -T "$(BUILD)/layout/286bsd.ld" -o "$(BUILD)/sort.elf" \
	    "$(BUILD)/crt.o" $(OBJECTS) "$$($(IA16_CC) $(FLAGS) -print-libgcc-file-name)"
	@output="$@.$$$$"; trap 'rm -f "$$output"' EXIT; \
	    $(NODE) tools/ia16.mjs pack "$(SHELL_IMAGE)" "$(BUILD)/sort.elf" "$$output" && mv "$$output" "$@"
