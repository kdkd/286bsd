NODE ?= node
NASM ?= nasm
IA16_CC ?= ia16-elf-gcc
IA16_LD ?= ia16-elf-ld
HOST_CC ?= cc

BUILD ?= build/ia16-subc
SELF_BUILD ?= build/subc-self
SHELL_IMAGE ?= build/shell-cf-split.bin
UPSTREAM = vendor/subc-20220127/src
PORT = ports/subc
FLAGS = -std=gnu89 -march=i286 -mcmodel=tiny -mcdecl -mprotected-mode \
	-Os -ffreestanding -ffunction-sections -fdata-sections
SOURCES = cg.c decl.c error.c expr.c gen.c main.c misc.c opt.c prep.c scan.c stmt.c sym.c tree.c
HEADERS = $(wildcard $(PORT)/include/*.h $(PORT)/include/sys/*.h)
SOURCE_INPUTS = $(PORT)/286bsd.patch $(PORT)/main.c $(PORT)/sys.h $(PORT)/condition.h \
	$(wildcard $(UPSTREAM)/*.c $(UPSTREAM)/*.h $(UPSTREAM)/targets/cg/*)

define prepare_sources
cp "$(UPSTREAM)"/*.c "$(UPSTREAM)"/*.h "$(PORT)/main.c" "$(PORT)/sys.h" "$(PORT)/condition.h" "$(1)/"; \
cp "$(UPSTREAM)/targets/cg/cg8086.c" "$(1)/cg.c"; \
cp "$(UPSTREAM)/targets/cg/cg8086.h" "$(1)/cg.h"; \
patch -s -t -p1 -d "$(1)" < "$(PORT)/286bsd.patch"
endef

.PHONY: all driver
all: $(BUILD)/subc $(BUILD)/subc-286.inc $(patsubst $(PORT)/%,$(BUILD)/%,$(HEADERS))

driver: $(BUILD)/cc

$(BUILD)/cc: $(SHELL_IMAGE) $(PORT)/driver.c $(PORT)/symbols.c $(PORT)/symbols.h $(PORT)/Makefile tools/ia16.mjs \
	$(wildcard tools/ia16-* rootfs/usr/include/*.h rootfs/usr/include/sys/*.h)
	@mkdir -p "$(BUILD)"
	@set -e; work=$$(mktemp -d "$(BUILD)/driver.XXXXXX"); \
	    trap 'rm -rf "$$work"' EXIT; \
	    $(NODE) tools/ia16.mjs layout "$(SHELL_IMAGE)" "$$work/layout" --split-text --stack=4096; \
	    $(NASM) -I src/ -I "$$work/layout/" -f elf32 -o "$$work/crt.o" "$$work/layout/crt.asm"; \
	    for source in driver symbols; do \
	        $(IA16_CC) $(FLAGS) -I"$$work/layout/include" -Irootfs/usr/include \
	            -c "$(PORT)/$$source.c" -o "$$work/$$source.o"; \
	    done; \
	    $(IA16_CC) $(FLAGS) -I"$$work/layout/include" -Irootfs/usr/include \
	        -c "$$work/layout/path.c" -o "$$work/path.o"; \
	    runtime=$$($(IA16_CC) $(FLAGS) -print-libgcc-file-name); \
	    $(IA16_LD) --gc-sections -T "$$work/layout/286bsd.ld" -o "$$work/cc.elf" \
	        "$$work/crt.o" "$$work/driver.o" "$$work/symbols.o" "$$work/path.o" "$$runtime"; \
	    $(NODE) tools/ia16.mjs pack "$(SHELL_IMAGE)" "$$work/cc.elf" "$$work/cc" --split-text; \
	    mv "$$work/cc" "$@"

$(BUILD)/subc: $(SHELL_IMAGE) $(PORT)/Makefile $(SOURCE_INPUTS) \
	tools/ia16.mjs $(wildcard tools/ia16-* rootfs/usr/include/*.h rootfs/usr/include/sys/*.h)
	@mkdir -p "$(BUILD)"
	@set -e; work=$$(mktemp -d "$(BUILD)/subc.XXXXXX"); \
	    trap 'rm -rf "$$work"' EXIT; \
	    $(call prepare_sources,$$work); \
	    $(NODE) tools/ia16.mjs layout "$(SHELL_IMAGE)" "$$work/layout" --large-text --heap-bss --stack=4096; \
	    $(NASM) -I src/ -I "$$work/layout/" -f elf32 -o "$$work/crt.o" "$$work/layout/crt.asm"; \
	    for source in $(SOURCES) layout/ctype.c; do \
	        object=$$(basename "$$source" .c).o; \
	        $(IA16_CC) $(FLAGS) -I"$$work/layout/include" -Irootfs/usr/include -I"$$work" \
	            -c "$$work/$$source" -o "$$work/$$object"; \
	    done; \
	    runtime=$$($(IA16_CC) $(FLAGS) -print-libgcc-file-name); \
	    $(IA16_LD) --gc-sections -T "$$work/layout/286bsd.ld" -o "$$work/subc.elf" "$$work/"*.o "$$runtime"; \
	    $(NODE) tools/ia16.mjs pack "$(SHELL_IMAGE)" "$$work/subc.elf" "$$work/subc"; \
	    mv "$$work/subc" "$@"

$(BUILD)/subc-286.inc: $(SHELL_IMAGE) $(PORT)/runtime.mjs $(PORT)/runtime.asm tools/cf-layout.mjs src/cc-layout.inc src/abi.inc src/worker-memory.inc
	@mkdir -p "$(BUILD)"
	@set -e; work=$$(mktemp "$(BUILD)/runtime.XXXXXX"); \
	    trap 'rm -f "$$work"' EXIT; \
	    $(NODE) $(PORT)/runtime.mjs "$(SHELL_IMAGE)" > "$$work"; \
	    chmod 644 "$$work"; \
	    mv "$$work" "$@"

$(BUILD)/include/%.h: $(PORT)/include/%.h
	@mkdir -p "$(@D)"
	cp "$<" "$@"

.PHONY: self
self: $(SELF_BUILD)/subc

$(SELF_BUILD)/subc: $(SHELL_IMAGE) $(SOURCE_INPUTS) $(PORT)/Makefile $(PORT)/self.mjs \
	$(PORT)/runtime.mjs $(PORT)/runtime.asm $(HEADERS) \
	tools/cf-layout.mjs src/cc-layout.inc src/abi.inc src/worker-memory.inc
	@mkdir -p "$(SELF_BUILD)"
	@set -e; work=$$(mktemp -d "$(SELF_BUILD)/host.XXXXXX"); \
	    trap 'rm -rf "$$work"' EXIT; \
	    $(call prepare_sources,$$work); \
	    HOST_CC="$(HOST_CC)" NASM="$(NASM)" $(NODE) $(PORT)/self.mjs \
	        "$(SHELL_IMAGE)" "$$work" "$(SELF_BUILD)" $(SOURCES)
