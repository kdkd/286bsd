NODE ?= node
NASM ?= nasm
HOST_CC ?= cc
IA16_CC ?= ia16-elf-gcc
IA16_LD ?= ia16-elf-ld

ASH_SPLIT ?= 0
ifeq ($(ASH_SPLIT),1)
BUILD ?= build/ia16-ash-split
MODEL = small
LAYOUT_FLAGS = --split-text
PACK_FLAGS = --split-text
STACK_BYTES = 8192
PACKED_VAR_FILES = $(PORT)/packed-vars.patch $(PORT)/packvar.c $(PORT)/packvar.h
PACKED_VAR_SOURCE = packvar.c
else
BUILD ?= build/ia16-ash
MODEL = tiny
LAYOUT_FLAGS = --large-text --heap-bss
STACK_BYTES = 6144
endif
SHELL_IMAGE ?= build/shell-cf-split.bin
UPSTREAM = vendor/elks-0.9.2/ash
PORT = ports/ash
FLAGS = -std=gnu89 -DSHELL -D_MINIX -D_POSIX_SOURCE -Dlint \
	-march=i286 -mcmodel=$(MODEL) -mcdecl -mprotected-mode \
	-Os -ffreestanding -ffunction-sections -fdata-sections
SOURCES = builtins.c cd.c dirent.c error.c eval.c exec.c expand.c input.c \
	jobs.c mail.c main.c memalloc.c miscbltin.c mystring.c nodes.c \
	options.c parser.c redir.c show.c signames.c syntax.c trap.c output.c var.c $(PACKED_VAR_SOURCE)

.PHONY: all
all: $(BUILD)/ash $(BUILD)/LICENSE

$(BUILD)/LICENSE: $(UPSTREAM)/bltin/LICENSE
	@mkdir -p "$(BUILD)"
	cp "$<" "$@"

# Keep generated include paths short for the DOS-hosted cross compiler.
$(BUILD)/ash: $(SHELL_IMAGE) $(PORT)/Makefile $(PORT)/286bsd.patch $(PORT)/compat.c ports/extra/printf.c $(PACKED_VAR_FILES) \
	$(wildcard $(PORT)/include/*.h $(PORT)/include/sys/*.h $(UPSTREAM)/* $(UPSTREAM)/bltin/*) \
	tools/ia16.mjs $(wildcard tools/ia16-* rootfs/usr/include/*.h rootfs/usr/include/sys/*.h)
	@mkdir -p "$(BUILD)" build
	@set -e; work=$$(mktemp -d build/ashXXXXXX); \
	    trap 'rm -rf "$$work"' EXIT; \
	    cp -R "$(UPSTREAM)/." "$$work/"; \
	    patch -s -t -p1 -d "$$work" < "$(PORT)/286bsd.patch"; \
	    if test -n "$(PACKED_VAR_SOURCE)"; then \
	        patch -s -t -p1 -d "$$work" < "$(PORT)/packed-vars.patch"; \
	        cp "$(PORT)/packvar.c" "$(PORT)/packvar.h" "$$work/"; \
	    fi; \
	    (cd "$$work" && \
	        $(HOST_CC) -std=gnu89 -O2 -o mkinit mkinit.c && \
	        $(HOST_CC) -std=gnu89 -O2 -o mknodes mknodes.c && \
	        $(HOST_CC) -std=gnu89 -O2 -fsigned-char -o mksyntax mksyntax.c && \
	        sh mktokens && sh mkbuiltins shell.h builtins.table && \
	        ./mknodes nodetypes nodes.c.pat && ./mksyntax && \
	        ./mkinit true $(SOURCES) && (cd bltin && sh mkexpr)); \
	    $(NODE) tools/ia16.mjs layout "$(SHELL_IMAGE)" "$$work/layout" $(LAYOUT_FLAGS) --stack=$(STACK_BYTES); \
	    $(NASM) -I src/ -I "$$work/layout/" -f elf32 -o "$$work/crt.o" "$$work/layout/crt.asm"; \
	    $(NASM) -I src/ -I "$$work/layout/" -f elf32 -o "$$work/setjmp.o" "$$work/layout/setjmp.asm"; \
	    for source in $(SOURCES) init.c bltin/echo.c bltin/expr.c bltin/regexp.c bltin/operators.c \
	            layout/environment.c layout/ctype.c layout/assert.c; do \
	        object=$$(basename "$$source" .c).o; \
	        $(IA16_CC) $(FLAGS) -I"$$work" -I"$(PORT)/include" -I"$$work/layout/include" \
	            -Irootfs/usr/include -include "$(PORT)/include/compat.h" \
	            -c "$$work/$$source" -o "$$work/$$object"; \
	    done; \
	    $(IA16_CC) $(FLAGS) -I"$(PORT)/include" -I"$$work/layout/include" -Irootfs/usr/include \
	        -c "$(PORT)/compat.c" -o "$$work/compat.o"; \
	    $(IA16_CC) $(FLAGS) -DASHPRTF -I"$$work" -I"$$work/layout/include" -Irootfs/usr/include \
	        -c ports/extra/printf.c -o "$$work/printf.o"; \
	    runtime=$$($(IA16_CC) $(FLAGS) -print-libgcc-file-name); \
	    $(IA16_LD) --gc-sections -u ash_copyright -T "$$work/layout/286bsd.ld" \
	        -o "$$work/ash.elf" "$$work/"*.o "$$runtime"; \
	    $(NODE) tools/ia16.mjs pack "$(SHELL_IMAGE)" "$$work/ash.elf" "$$work/ash" $(PACK_FLAGS); \
	    mv "$$work/ash" "$@"
