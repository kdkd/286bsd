NODE ?= node
NASM ?= nasm
IA16_CC ?= ia16-elf-gcc
IA16_LD ?= ia16-elf-ld

BUILD ?= build/ia16-fscommands
SHELL_IMAGE ?= build/shell-cf-split.bin
FLAGS = -std=gnu89 -march=i286 -mcmodel=tiny -mcdecl -mprotected-mode \
    -Os -ffreestanding -ffunction-sections -fdata-sections

.PHONY: all
all: $(BUILD)/chmod $(BUILD)/cmp $(BUILD)/mkdir $(BUILD)/mv $(BUILD)/rmdir $(BUILD)/rm

$(BUILD)/rmdir: $(BUILD)/mkdir
	cp "$<" "$@"

$(BUILD)/mkdir: ports/fscommands/dir.c
$(BUILD)/chmod: ports/fscommands/chmod.c
$(BUILD)/cmp: ports/fscommands/cmp.c
$(BUILD)/mv: ports/fscommands/mv.c
$(BUILD)/rm: ports/fscommands/rm.c
$(BUILD)/rm: LAYOUT_FLAGS = --large-text --heap-bss

$(BUILD)/chmod $(BUILD)/cmp $(BUILD)/mkdir $(BUILD)/mv $(BUILD)/rm: ports/fscommands/Makefile $(SHELL_IMAGE) tools/ia16.mjs \
    $(wildcard tools/ia16-* rootfs/usr/include/*.h rootfs/usr/include/sys/*.h)
	@mkdir -p "$(BUILD)"
	@set -e; work=$$(mktemp -d "$(BUILD)/$(@F).XXXXXX"); \
	    trap 'rm -rf "$$work"' EXIT; \
	    $(NODE) tools/ia16.mjs layout "$(SHELL_IMAGE)" "$$work/layout" $(LAYOUT_FLAGS); \
	    $(NASM) -I src/ -I "$$work/layout/" -f elf32 -o "$$work/crt.o" "$$work/layout/crt.asm"; \
	    sources="$(filter ports/fscommands/%.c,$^)"; \
	    if test "$(@F)" = rm; then sources="$$sources $$work/layout/fts.c"; fi; \
	    for source in $$sources; do \
	        object=$$(basename "$$source" .c).o; \
	        $(IA16_CC) $(FLAGS) -I"$$work/layout/include" -Irootfs/usr/include \
	            -c "$$source" -o "$$work/$$object"; \
	    done; \
	    runtime=$$($(IA16_CC) $(FLAGS) -print-libgcc-file-name); \
	    $(IA16_LD) --gc-sections -T "$$work/layout/286bsd.ld" -o "$$work/$(@F).elf" \
	        "$$work/"*.o "$$runtime"; \
	    $(NODE) tools/ia16.mjs pack "$(SHELL_IMAGE)" "$$work/$(@F).elf" "$$work/$(@F)"; \
	    mv "$$work/$(@F)" "$@"
