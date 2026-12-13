NODE ?= node
NASM ?= nasm
IA16_CC ?= ia16-elf-gcc
IA16_LD ?= ia16-elf-ld
CURL ?= curl

BUILD ?= build/ia16-lua
SHELL_IMAGE ?= build/shell-cf-split.bin
LUA_ARCHIVE ?= $(BUILD)/lua-1.0.tar.gz
PORT = ports/lua10
FLAGS = -std=gnu89 -march=i286 -mcmodel=tiny -mcdecl -mprotected-mode \
	-Os -ffreestanding -ffunction-sections -fdata-sections -fno-strict-aliasing
INCLUDES = -I$(PORT) -I$(BUILD)/src -I$(BUILD)/layout/include -Irootfs/usr/include
MODULES = hash inout lex_yy opcode table y_tab
OBJECTS = $(addprefix $(BUILD)/,$(addsuffix .o,$(MODULES))) \
	$(BUILD)/run.o $(BUILD)/port.o $(BUILD)/io.o $(BUILD)/ctype.o
HEADERS = $(wildcard rootfs/usr/include/*.h rootfs/usr/include/sys/*.h)

.PHONY: all prepare
all: $(BUILD)/lua10
prepare: $(BUILD)/sources.stamp $(BUILD)/layout/crt.asm

ifeq ($(LUA_ARCHIVE),$(BUILD)/lua-1.0.tar.gz)
$(LUA_ARCHIVE):
	mkdir -p "$(BUILD)"
	@output="$@.$$$$"; trap 'rm -f "$$output"' EXIT; \
	    $(CURL) -fsSL https://www.lua.org/ftp/lua-1.0.tar.gz -o "$$output" && mv "$$output" "$@"
endif

$(BUILD)/sources.stamp: $(LUA_ARCHIVE) $(PORT)/prepare.mjs $(PORT)/286bsd.patch
	$(NODE) $(PORT)/prepare.mjs "$(LUA_ARCHIVE)" "$(BUILD)/src"
	touch "$@"

$(BUILD)/layout/crt.asm: $(SHELL_IMAGE) $(PORT)/Makefile tools/ia16.mjs $(wildcard tools/ia16-*)
	@mkdir -p "$(BUILD)"
	@set -e; stage="$(BUILD)/layout.$$$$"; trap 'rm -rf "$$stage"' EXIT; \
	    $(NODE) tools/ia16.mjs layout "$(SHELL_IMAGE)" "$$stage" --large-text --heap-bss; \
	    rm -rf "$(BUILD)/layout"; mv "$$stage" "$(BUILD)/layout"

$(BUILD)/crt.o: $(BUILD)/layout/crt.asm
	$(NASM) -I "$(BUILD)/layout/" -f elf32 -o "$@" "$<"

$(BUILD)/run.o: $(PORT)/run.c $(PORT)/port.h $(BUILD)/sources.stamp $(BUILD)/layout/crt.asm $(HEADERS)
	$(IA16_CC) $(FLAGS) $(INCLUDES) -c "$<" -o "$@"

$(BUILD)/port.o: $(PORT)/port.c $(PORT)/port.h $(BUILD)/layout/crt.asm $(HEADERS)
	$(IA16_CC) $(FLAGS) $(INCLUDES) -c "$<" -o "$@"

$(BUILD)/io.o: $(PORT)/io.c $(PORT)/port.h $(BUILD)/sources.stamp $(BUILD)/layout/crt.asm $(HEADERS)
	$(IA16_CC) $(FLAGS) $(INCLUDES) -c "$<" -o "$@"

$(BUILD)/ctype.o: $(BUILD)/layout/crt.asm $(HEADERS)
	$(IA16_CC) $(FLAGS) $(INCLUDES) -c "$(BUILD)/layout/ctype.c" -o "$@"

$(BUILD)/%.o: $(BUILD)/sources.stamp $(BUILD)/layout/crt.asm $(PORT)/port.h $(HEADERS)
	$(IA16_CC) $(FLAGS) $(INCLUDES) -c "$(BUILD)/src/$*.c" -o "$@"

$(BUILD)/lua10.elf: $(BUILD)/crt.o $(OBJECTS)
	$(IA16_LD) --gc-sections -T "$(BUILD)/layout/286bsd.ld" -o "$@" \
	    $(BUILD)/crt.o $(OBJECTS) "$$($(IA16_CC) $(FLAGS) -print-libgcc-file-name)"

$(BUILD)/lua10: $(BUILD)/lua10.elf $(SHELL_IMAGE)
	@output="$@.$$$$"; trap 'rm -f "$$output"' EXIT; \
	    $(NODE) tools/ia16.mjs pack "$(SHELL_IMAGE)" "$<" "$$output" && mv "$$output" "$@"
