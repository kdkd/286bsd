NODE ?= node
NASM ?= nasm
IA16_CC ?= ia16-elf-gcc
IA16_LD ?= ia16-elf-ld

BUILD ?= build/ia16-pr
SHELL_IMAGE ?= build/shell-cf-split.bin
HISTORICAL = vendor/freebsd-2.2.8/usr.bin/pr
SOURCES = $(addprefix $(HISTORICAL)/,pr.c pr.h egetopt.c extern.h)
PATCH = ports/pr/286bsd.patch
FLAGS = -std=gnu89 -Dlint -march=i286 -mcmodel=tiny -mcdecl -mprotected-mode \
	-Os -ffreestanding -ffunction-sections -fdata-sections
INCLUDES = -I$(BUILD)/layout/include -Irootfs/usr/include
OBJECTS = $(addprefix $(BUILD)/,pr.o egetopt.o ctype.o strftime.o)

.PHONY: all prepare
all: $(BUILD)/pr
prepare: $(BUILD)/sources.stamp $(BUILD)/layout/crt.asm

$(BUILD)/sources.stamp: $(SOURCES) $(PATCH)
	mkdir -p "$(BUILD)/src"
	cp $(SOURCES) "$(BUILD)/src/"
	patch -s -t -p1 -d "$(BUILD)/src" < "$(PATCH)"
	touch "$@"

$(BUILD)/layout/crt.asm: $(SHELL_IMAGE) ports/pr/Makefile tools/ia16.mjs $(wildcard tools/ia16-*)
	@mkdir -p "$(BUILD)"
	@set -e; stage="$(BUILD)/layout.$$$$"; trap 'rm -rf "$$stage"' EXIT; \
	    $(NODE) tools/ia16.mjs layout "$(SHELL_IMAGE)" "$$stage" --large-text; \
	    rm -rf "$(BUILD)/layout"; mv "$$stage" "$(BUILD)/layout"

$(BUILD)/pr: $(BUILD)/sources.stamp $(BUILD)/layout/crt.asm ports/pr/Makefile \
	$(wildcard rootfs/usr/include/*.h rootfs/usr/include/sys/*.h)
	$(NASM) -I src/ -I "$(BUILD)/layout/" -f elf32 -o "$(BUILD)/crt.o" "$(BUILD)/layout/crt.asm"
	$(IA16_CC) $(FLAGS) $(INCLUDES) -c "$(BUILD)/src/pr.c" -o "$(BUILD)/pr.o"
	$(IA16_CC) $(FLAGS) $(INCLUDES) -c "$(BUILD)/src/egetopt.c" -o "$(BUILD)/egetopt.o"
	$(IA16_CC) $(FLAGS) $(INCLUDES) -c "$(BUILD)/layout/ctype.c" -o "$(BUILD)/ctype.o"
	$(IA16_CC) $(FLAGS) $(INCLUDES) -c "$(BUILD)/layout/strftime.c" -o "$(BUILD)/strftime.o"
	$(IA16_LD) --gc-sections -T "$(BUILD)/layout/286bsd.ld" -o "$(BUILD)/pr.elf" \
	    "$(BUILD)/crt.o" $(OBJECTS) "$$($(IA16_CC) $(FLAGS) -print-libgcc-file-name)"
	@output="$@.$$$$"; trap 'rm -f "$$output"' EXIT; \
	    $(NODE) tools/ia16.mjs pack "$(SHELL_IMAGE)" "$(BUILD)/pr.elf" "$$output" && mv "$$output" "$@"
