NODE ?= node
NASM ?= nasm
IA16_CC ?= ia16-elf-gcc
IA16_LD ?= ia16-elf-ld

BUILD ?= build/ia16-dc
SHELL_IMAGE ?= build/shell-cf-split.bin
HISTORICAL = vendor/freebsd-2.2.8/gnu/usr.bin
DC_SOURCES = dc-array.c dc-eval.c dc-misc.c dc-number.c dc-stack.c dc-string.c
DC_HEADERS = dc.h dc-proto.h dc-regdef.h dc-version.h
BC_FILES = bcdefs.h config.h const.h global.h number.c number.h proto.h version.h
SOURCES = $(addprefix $(HISTORICAL)/dc/,$(DC_SOURCES) $(DC_HEADERS)) \
	$(addprefix $(HISTORICAL)/bc/,$(BC_FILES))
PATCH = ports/dc/286bsd.patch
NUMBER_PATCH = ports/ia16-number.patch
FLAGS = -std=gnu89 -march=i286 -mcmodel=tiny -mcdecl -mprotected-mode \
	-Os -ffreestanding -ffunction-sections -fdata-sections
INCLUDES = -I$(BUILD)/layout/include -Irootfs/usr/include
MODULES = $(DC_SOURCES) number.c
OBJECTS = $(addprefix $(BUILD)/,$(MODULES:.c=.o) ctype.o process.o)

.PHONY: all prepare
all: $(BUILD)/dc
prepare: $(BUILD)/sources.stamp $(BUILD)/layout/crt.asm

$(BUILD)/sources.stamp: $(SOURCES) $(PATCH) $(NUMBER_PATCH)
	mkdir -p "$(BUILD)/src"
	cp $(SOURCES) "$(BUILD)/src/"
	patch -s -t -p1 -d "$(BUILD)/src" < "$(NUMBER_PATCH)"
	patch -s -t -p1 -d "$(BUILD)/src" < "$(PATCH)"
	touch "$@"

$(BUILD)/layout/crt.asm: $(SHELL_IMAGE) tools/ia16.mjs $(wildcard tools/ia16-*)
	$(NODE) tools/ia16.mjs layout "$(SHELL_IMAGE)" "$(BUILD)/layout" --large-text --heap-bss

$(BUILD)/dc: $(BUILD)/sources.stamp $(BUILD)/layout/crt.asm ports/dc/Makefile \
	$(wildcard rootfs/usr/include/*.h rootfs/usr/include/sys/*.h)
	$(NASM) -I src/ -I "$(BUILD)/layout/" -f elf32 -o "$(BUILD)/crt.o" "$(BUILD)/layout/crt.asm"
	@set -e; for source in $(MODULES); do \
	    $(IA16_CC) $(FLAGS) $(INCLUDES) -c "$(BUILD)/src/$$source" -o "$(BUILD)/$${source%.c}.o"; \
	done
	$(IA16_CC) $(FLAGS) $(INCLUDES) -c "$(BUILD)/layout/ctype.c" -o "$(BUILD)/ctype.o"
	$(IA16_CC) $(FLAGS) $(INCLUDES) -c "$(BUILD)/layout/process.c" -o "$(BUILD)/process.o"
	$(IA16_LD) --gc-sections -T "$(BUILD)/layout/286bsd.ld" -o "$(BUILD)/dc.elf" \
	    "$(BUILD)/crt.o" $(OBJECTS) "$$($(IA16_CC) $(FLAGS) -print-libgcc-file-name)"
	@output="$@.$$$$"; trap 'rm -f "$$output"' EXIT; \
	    $(NODE) tools/ia16.mjs pack "$(SHELL_IMAGE)" "$(BUILD)/dc.elf" "$$output" && mv "$$output" "$@"
