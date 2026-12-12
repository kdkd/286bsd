NODE ?= node
NASM ?= nasm
BISON ?= bison
IA16_CC ?= ia16-elf-gcc
IA16_LD ?= ia16-elf-ld

BUILD ?= build/ia16-bc
SHELL_IMAGE ?= build/shell-cf-split.bin
HISTORICAL = vendor/freebsd-2.2.8/gnu/usr.bin/bc
MODULES = execute global load main number storage util
SOURCES = $(addprefix $(HISTORICAL)/,$(addsuffix .c,$(MODULES)) \
	bc.y bcdefs.h config.h const.h global.h math.h number.h proto.h version.h)
PATCH = ports/bc/286bsd.patch
NUMBER_PATCH = ports/ia16-number.patch
FLAGS = -std=gnu89 -march=i286 -mcmodel=tiny -mcdecl -mprotected-mode \
	-Os -ffreestanding -ffunction-sections -fdata-sections
PARSER_FLAGS = -DYYINITDEPTH=32 -DYYMAXDEPTH=384 -DYYSTACK_USE_ALLOCA=0
INCLUDES = -I$(BUILD)/src -I$(BUILD)/layout/include -Irootfs/usr/include
OBJECTS = $(addprefix $(BUILD)/,$(addsuffix .o,$(MODULES)) parser.o lexer.o ctype.o getopt.o)

.PHONY: all prepare
all: $(BUILD)/bc
prepare: $(BUILD)/sources.stamp $(BUILD)/layout/crt.asm

$(BUILD)/sources.stamp: $(SOURCES) $(PATCH) $(NUMBER_PATCH) ports/bc/lex286.c
	mkdir -p "$(BUILD)/src"
	cp $(SOURCES) ports/bc/lex286.c "$(BUILD)/src/"
	patch -s -t -p1 -d "$(BUILD)/src" < "$(NUMBER_PATCH)"
	patch -s -t -p1 -d "$(BUILD)/src" < "$(PATCH)"
	cd "$(BUILD)/src" && $(BISON) -y -d bc.y
	touch "$@"

$(BUILD)/layout/crt.asm: $(SHELL_IMAGE) tools/ia16.mjs $(wildcard tools/ia16-*)
	$(NODE) tools/ia16.mjs layout "$(SHELL_IMAGE)" "$(BUILD)/layout" --large-text --heap-bss

$(BUILD)/bc: $(BUILD)/sources.stamp $(BUILD)/layout/crt.asm ports/bc/Makefile \
	$(wildcard rootfs/usr/include/*.h rootfs/usr/include/sys/*.h)
	$(NASM) -I src/ -I "$(BUILD)/layout/" -f elf32 -o "$(BUILD)/crt.o" "$(BUILD)/layout/crt.asm"
	@set -e; for name in $(MODULES); do \
	    $(IA16_CC) $(FLAGS) $(INCLUDES) -c "$(BUILD)/src/$$name.c" -o "$(BUILD)/$$name.o"; \
	done
	$(IA16_CC) $(FLAGS) $(PARSER_FLAGS) $(INCLUDES) -c "$(BUILD)/src/y.tab.c" -o "$(BUILD)/parser.o"
	$(IA16_CC) $(FLAGS) $(INCLUDES) -c "$(BUILD)/src/lex286.c" -o "$(BUILD)/lexer.o"
	$(IA16_CC) $(FLAGS) $(INCLUDES) -c "$(BUILD)/layout/ctype.c" -o "$(BUILD)/ctype.o"
	$(IA16_CC) $(FLAGS) $(INCLUDES) -c "$(BUILD)/layout/getopt.c" -o "$(BUILD)/getopt.o"
	$(IA16_LD) --gc-sections -T "$(BUILD)/layout/286bsd.ld" -o "$(BUILD)/bc.elf" \
	    "$(BUILD)/crt.o" $(OBJECTS) "$$($(IA16_CC) $(FLAGS) -print-libgcc-file-name)"
	@output="$@.$$$$"; trap 'rm -f "$$output"' EXIT; \
	    $(NODE) tools/ia16.mjs pack "$(SHELL_IMAGE)" "$(BUILD)/bc.elf" "$$output" && mv "$$output" "$@"
