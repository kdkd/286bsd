NASM ?= nasm
NODE ?= node
QEMU ?= qemu-system-i386
DOSBOX ?= dosbox-x
DOSBOX_BOOT_CYCLES ?= 18000
DOSBOX_BOOT_SECONDS ?= 25
DOSBOX_BUILD_SECONDS ?= 45
FREEBSD_SRC ?= ../freebsd-src-official
FREEDOS_IMG ?=
PORT ?= 2323
FTP_PORT ?= 2121
FTP_DATA_PORT ?= 2120
HTTP_PORT ?=
CGI_PORT ?=
NE2K_BASE ?= 0x300
NE2K_IRQ ?= 9
XTIDE_NE2K_BASE ?= 0x320
DOS_SPLIT_SUBC ?= 0
DOS_SPLIT_TOOLCHAIN ?= 0
RAM_KIB ?= 256
EMS_PORT ?= 0x260
EMS_FRAME ?= 0xe0000
EMS_KIB ?= 256
TFTP_PORT ?= 6969
TFTP_DATA_PORT ?= 1069
DISK ?=
CF_NET ?= 0
CF_VT_SWAP ?= 0
CF_DIRS ?= 1
CF_WIDE ?= 0
CF_SPLIT_SHELL ?= 1
CF_RAM ?= 1M
SOURCE_FILE ?= build/286SRC.NSK
AT_SOURCE_FILE ?= build/AT286SRC.NSK
TREE_FILE ?= build/286TREE.NSK
MINI_TREE_FILE ?= build/286MINI.NSK
FLOPPY_IMG ?= build/286AT144.IMG
ifeq ($(CF_SPLIT_SHELL),1)
CF_SUFFIX = -SPLIT
CF_LISTING_SUFFIX = -split
endif
ifeq ($(CF_VT_SWAP),1)
ifeq ($(CF_NET),1)
$(error CF_VT_SWAP requires the AT build)
endif
CF_COM = build/286ATVTCF$(CF_SUFFIX).COM
CF_LISTING = build/kernel-at-vt-cf$(CF_LISTING_SUFFIX).lst
CF_SHELL_PROFILE = at-cf
else ifeq ($(CF_NET),1)
CF_COM = build/286BSDCF$(CF_SUFFIX).COM
CF_LISTING = build/kernel-cf$(CF_LISTING_SUFFIX).lst
CF_SHELL_PROFILE = cf
else
CF_COM = build/286ATCF$(CF_SUFFIX).COM
CF_LISTING = build/kernel-at-cf$(CF_LISTING_SUFFIX).lst
CF_SHELL_PROFILE = at-cf
endif
CF_SHELL = $(if $(filter 1,$(CF_SPLIT_SHELL)),build/shell-$(CF_SHELL_PROFILE)-split.bin)
CF_SERVER_SOURCE = $(if $(filter 0,$(CF_NET)),$(if $(CF_SHELL),build/shell-cf-split.bin))
comma := ,
QEMU_DISK = $(if $(DISK),-drive file=$(DISK)$(comma)if=ide$(comma)index=2$(comma)format=raw)
CF_LAYOUT = $(if $(filter 1,$(CF_WIDE)),--cf-wide,$(if $(filter 1,$(CF_DIRS)),--cf-dirs,--cf))
CF_TEST_LAYOUT = $(if $(filter 1,$(CF_WIDE)),wide,$(if $(filter 1,$(CF_DIRS)),directories,flat))

QEMU_AT = -machine isapc -cpu 486 -m 9M -boot a -no-reboot -monitor none
QEMU_CF = -machine isapc -cpu 486 -m $(CF_RAM) -boot c -no-reboot -monitor none
QEMU_NET = -device ne2k_isa,netdev=lan,iobase=$(NE2K_BASE),irq=$(NE2K_IRQ) -netdev user,id=lan,hostfwd=tcp:127.0.0.1:$(PORT)-:23,hostfwd=tcp:127.0.0.1:$(FTP_PORT)-:21,hostfwd=tcp:127.0.0.1:$(FTP_DATA_PORT)-:2120,hostfwd=udp:127.0.0.1:$(TFTP_PORT)-:69,hostfwd=udp:127.0.0.1:$(TFTP_DATA_PORT)-:1069$(if $(HTTP_PORT),$(comma)hostfwd=tcp:127.0.0.1:$(HTTP_PORT)-:80)$(if $(CGI_PORT),$(comma)hostfwd=tcp:127.0.0.1:$(CGI_PORT)-:8080)

.PHONY: all release cf-partition cf-boot run-cf test-cf test-cf-boot test-cf-dirs test-cf-286 test-cf-server test-vt-swap source-disk source-file source-file-at source-tree source-tree-compact test-deep run run-freedos run-286 test test-console test-286 test-build test-guest-freedos test-freedos test-freedos-286 test-freedos-286-build test-freedos-source freedos-image freedos-test-image import-base
all: build/286BSD.COM build/286AT.COM build/boot-test.img

build/EMSINFO.COM: tools/emsinfo.asm
	mkdir -p build
	$(NASM) -f bin -o $@ $<

release:
	MAKE="$(MAKE)" QEMU="$(QEMU)" NE2K_BASE="$(NE2K_BASE)" $(NODE) tools/release.mjs

.PHONY: release-xtide
release-xtide:
	MAKE="$(MAKE)" QEMU="$(QEMU)" NE2K_BASE="$(XTIDE_NE2K_BASE)" DOS_SPLIT_SUBC="$(DOS_SPLIT_SUBC)" \
	    DOS_SPLIT_TOOLCHAIN="$(DOS_SPLIT_TOOLCHAIN)" \
	    $(NODE) tools/release.mjs --xtide

.PHONY: ia16-bc ia16-comm ia16-dc ia16-ee ia16-env ia16-gunzip ia16-logger ia16-lua ia16-m4 ia16-pathchk ia16-pr ia16-sort ia16-units ia16-wump test-ia16-ee test-ia16-gunzip test-ia16-lua test-ia16-m4 test-ia16-sort test-ia16-wump
.PHONY: ia16-indent test-ia16-indent
.PHONY: ia16-regex test-ia16-regex
.PHONY: ia16-grep ia16-sed test-ia16-grep test-ia16-sed
.PHONY: ia16-sed-split test-ia16-sed-split
.PHONY: ia16-ash cf-ash cf-ash-bin cf-ash-server test-ia16-ash
.PHONY: ia16-ash-split cf-ash-split test-ia16-ash-split
.PHONY: ia16-cat ia16-head ia16-pathname ia16-uname ia16-uniq ia16-wc test-ia16-head test-ia16-uniq test-ia16-wc
.PHONY: ia16-subc test-ia16-subc subc-self test-subc-self test-subcc-configure test-ia16-split
.PHONY: ia16-subc-driver cf-ash-toolchain test-ash-toolchain

ia16-ash: build/shell-cf-split.bin
	$(MAKE) -f ports/ash/Makefile NODE="$(NODE)" NASM="$(NASM)"

ia16-ash-split: build/shell-cf-split.bin
	$(MAKE) -f ports/ash/Makefile ASH_SPLIT=1 NODE="$(NODE)" NASM="$(NASM)"

ia16-subc: build/shell-cf-split.bin
	$(MAKE) -f ports/subc/Makefile NODE="$(NODE)" NASM="$(NASM)"

test-ia16-subc: ia16-subc
	@scratch=$$(mktemp -d) || exit 1; trap 'rm -r "$$scratch"' EXIT; \
	    $(MAKE) cf-boot CF_NET=1 CF_SPLIT_SHELL=1 CF_WIDE=1 DISK="$$scratch/subc.img" && \
	    QEMU="$(QEMU)" $(NODE) ports/subc/test.mjs "$$scratch" build/ia16-subc

test-ia16-split: IA16_CC ?= ia16-elf-gcc
test-ia16-split: IA16_LD ?= ia16-elf-ld
test-ia16-split: build/shell-cf-split.bin
	@set -e; work=$$(mktemp -d build/ia16-split.XXXXXX); trap 'rm -r "$$work"' EXIT; \
	    flags='-std=gnu89 -march=i286 -mcmodel=small -mcdecl -mprotected-mode -Os -ffreestanding -ffunction-sections -fdata-sections'; \
	    $(NODE) tools/ia16-split-test.mjs fixture "$$work"; \
	    $(NODE) tools/ia16.mjs layout "$<" "$$work/layout" --split-text --stack=4096; \
	    $(NASM) -I src/ -I "$$work/layout/" -f elf32 -o "$$work/crt.o" "$$work/layout/crt.asm"; \
	    $(NASM) -f elf32 -o "$$work/late.o" "$$work/late.asm"; \
	    $(IA16_CC) $$flags -I"$$work/layout/include" -Irootfs/usr/include -c "$$work/probe.c" -o "$$work/probe.o"; \
	    runtime=$$($(IA16_CC) $$flags -print-libgcc-file-name); \
	    $(IA16_LD) --gc-sections -T "$$work/layout/286bsd.ld" -o "$$work/probe.elf" "$$work/crt.o" "$$work/probe.o" "$$work/late.o" "$$runtime"; \
	    $(NODE) tools/ia16.mjs pack "$<" "$$work/probe.elf" "$$work/probe" --split-text; \
	    $(NASM) -DADDEND=58 -f elf32 -o "$$work/late.o" "$$work/late.asm"; \
	    $(IA16_LD) --gc-sections -T "$$work/layout/286bsd.ld" -o "$$work/replacement.elf" "$$work/crt.o" "$$work/probe.o" "$$work/late.o" "$$runtime"; \
	    $(NODE) tools/ia16.mjs pack "$<" "$$work/replacement.elf" "$$work/replacement" --split-text; \
	    $(MAKE) cf-update DISK="$$work/probe.img"; \
	    QEMU="$(QEMU)" $(NODE) tools/ia16-split-test.mjs guest "$$work"

subc-self: build/shell-cf-split.bin
	$(MAKE) -f ports/subc/Makefile self NODE="$(NODE)" NASM="$(NASM)"

test-subc-self: subc-self
	@scratch=$$(mktemp -d) || exit 1; trap 'rm -r "$$scratch"' EXIT; \
	    $(MAKE) cf-update DISK="$$scratch/subc.img" && \
	    QEMU="$(QEMU)" $(NODE) ports/subc/self-test.mjs "$$scratch" build/subc-self

test-subcc-configure: subc-self
	@scratch=$$(mktemp -d) || exit 1; trap 'rm -r "$$scratch"' EXIT; \
	    BSD286_SUBC_DIR=build/subc-self $(MAKE) cf-update DISK="$$scratch/configure.img" && \
	    QEMU="$(QEMU)" $(NODE) ports/subc/configure-test.mjs "$$scratch/configure.img"

ASH_UTILS = ia16-cat ia16-ee ia16-env ia16-fscommands ia16-grep ia16-head ia16-ls ia16-pathname ia16-sort ia16-uname ia16-uniq ia16-wc

define stage_ash_utils
cp build/ia16-cat/cat build/ia16-env/env build/ia16-uname/uname "$(1)/"; \
cp build/ia16-grep/grep build/ia16-head/head build/ia16-wc/wc build/ia16-ls/ls "$(1)/"; \
cp build/ia16-fscommands/mkdir build/ia16-fscommands/rm build/ia16-fscommands/rmdir "$(1)/"; \
cp build/ia16-fscommands/mv build/ia16-fscommands/chmod build/ia16-fscommands/cmp "$(1)/"; \
cp build/ia16-pathname/basename build/ia16-pathname/dirname "$(1)/"; \
cp build/ia16-ee/ee build/ia16-sort/sort build/ia16-uniq/uniq "$(1)/"; \
cp ports/ash/man.sh "$(1)/man";
endef

cf-ash-bin: ia16-ash ia16-sed $(ASH_UTILS)
	mkdir -p build/ia16-ash-bin
	@set -e; $(call stage_ash_utils,build/ia16-ash-bin)
	cp build/ia16-ash/ash build/ia16-ash-bin/ash
	cp build/ia16-sed/bsdsed build/ia16-ash-bin/sed

cf-ash: cf-ash-bin ia16-sleep
	@set -e; scratch=$$(mktemp -d); trap 'rm -r "$$scratch"' EXIT; \
	    cp -R build/ia16-ash-bin/. "$$scratch/"; \
	    cp build/ia16-sleep/sleep "$$scratch/"; \
	    BSD286_EXEC_SHELL=build/ia16-ash/ash BSD286_PORT_BIN_DIR="$$scratch" \
	      $(MAKE) cf-boot CF_NET=1 CF_SPLIT_SHELL=1 CF_WIDE=1 \
	      DISK="$(or $(DISK),build/cf-ash.img)"

define stage_split_ash
$(call stage_ash_utils,$(1)) \
cp build/ia16-ash-split/ash "$(1)/ash"; \
cp build/ia16-sed-split/bsdsed "$(1)/sed"; \
cp build/ia16-sleep/sleep "$(1)/";
endef

cf-ash-split: $(ASH_UTILS) ia16-ash-split ia16-sed-split ia16-sleep
	@set -e; scratch=$$(mktemp -d); trap 'rm -r "$$scratch"' EXIT; \
	    $(call stage_split_ash,$$scratch) \
	    BSD286_EXEC_SHELL=build/ia16-ash-split/ash BSD286_PORT_BIN_DIR="$$scratch" \
	      $(MAKE) cf-update DISK="$(or $(DISK),build/cf-ash-split.img)"

ia16-subc-driver: build/shell-cf-split.bin
	$(MAKE) -f ports/subc/Makefile driver NODE="$(NODE)" NASM="$(NASM)"

ASH_TOOLCHAIN = $(ASH_UTILS) ia16-ash-split ia16-sed-split ia16-sleep subc-self ia16-subc-driver ia16-mininasm

define stage_ash_toolchain
$(call stage_split_ash,$(1)) \
cp ports/egrep.sh "$(1)/egrep"; \
cp ports/fgrep.sh "$(1)/fgrep"; \
cp build/ia16-subc/cc build/ia16-mininasm/mininasm "$(1)/"
endef

cf-ash-toolchain: $(ASH_TOOLCHAIN)
	@set -e; scratch=$$(mktemp -d); trap 'rm -rf "$$scratch"' EXIT; \
	    $(call stage_ash_toolchain,$$scratch); \
	    BSD286_EXEC_SHELL=build/ia16-ash-split/ash BSD286_PORT_BIN_DIR="$$scratch" \
	      BSD286_SUBC_DIR=build/subc-self $(MAKE) cf-update \
	      DISK="$(or $(DISK),build/cf-ash-toolchain.img)"

test-ash-toolchain:
	@set -e; scratch=$$(mktemp -d); trap 'rm -rf "$$scratch"' EXIT; \
	    $(MAKE) cf-ash-toolchain DISK="$$scratch/compiler.img"; \
	    QEMU="$(QEMU)" $(NODE) ports/subc/driver-test.mjs "$$scratch"

cf-ash-server: cf-ash-bin
	MAKE="$(MAKE)" QEMU="$(QEMU)" NE2K_BASE="$(NE2K_BASE)" \
	    BSD286_EXEC_SHELL=build/ia16-ash/ash BSD286_EXTRA_PORT_BIN_DIR=build/ia16-ash-bin \
	    $(NODE) tools/release.mjs --server "$(or $(DISK),build/cf-server-ash.img)"

test-ia16-ash:
	@scratch=$$(mktemp -d) || exit 1; trap 'rm -r "$$scratch"' EXIT; \
	    $(MAKE) cf-ash DISK="$$scratch/disk.img" && \
	    QEMU="$(QEMU)" $(NODE) ports/ash/test.mjs "$$scratch" build/ia16-ash/ash && \
	    $(NODE) ports/ee/test.mjs "$(QEMU)" "$$scratch/disk.img"

test-ia16-ash-split:
	@scratch=$$(mktemp -d) || exit 1; trap 'rm -r "$$scratch"' EXIT; \
	    $(MAKE) cf-ash-split DISK="$$scratch/disk.img" && \
	    QEMU="$(QEMU)" $(NODE) ports/ash/test.mjs "$$scratch" build/ia16-ash-split/ash --split
.PHONY: ia16-yacc test-ia16-yacc
.PHONY: ia16-mininasm test-ia16-mininasm
ia16-mininasm: build/shell-cf-split.bin
	$(MAKE) -f ports/mininasm/Makefile NODE="$(NODE)" NASM="$(NASM)"

test-ia16-mininasm: ia16-mininasm
	@scratch=$$(mktemp -d) || exit 1; trap 'rm -r "$$scratch"' EXIT; \
	    $(MAKE) cf-update DISK="$$scratch/assembler.img" && \
	    QEMU="$(QEMU)" NASM="$(NASM)" $(NODE) ports/mininasm/test.mjs "$$scratch" build/ia16-mininasm/mininasm

ia16-bc: build/shell-cf-split.bin
	$(MAKE) -f ports/bc/Makefile NODE="$(NODE)" NASM="$(NASM)"

ia16-cat: build/shell-cf-split.bin
	$(MAKE) -f ports/cat/Makefile NODE="$(NODE)" NASM="$(NASM)"

ia16-head: build/shell-cf-split.bin
	$(MAKE) -f ports/head/Makefile NODE="$(NODE)" NASM="$(NASM)"

.PHONY: ia16-ls
ia16-ls: build/shell-cf-split.bin
	$(MAKE) -f ports/ls/Makefile NODE="$(NODE)" NASM="$(NASM)"

.PHONY: ia16-fscommands
ia16-fscommands: build/shell-cf-split.bin
	$(MAKE) -f ports/fscommands/Makefile NODE="$(NODE)" NASM="$(NASM)"

.PHONY: ia16-sleep
ia16-sleep: build/shell-cf-split.bin
	$(MAKE) -f ports/extra/Makefile.sleep-ia16 NODE="$(NODE)" NASM="$(NASM)"

test-ia16-head: ia16-head
	@scratch=$$(mktemp -d) || exit 1; trap 'rm -r "$$scratch"' EXIT; \
	    $(MAKE) cf-boot CF_NET=0 CF_SPLIT_SHELL=1 CF_WIDE=1 DISK="$$scratch/disk.img" && \
	    QEMU="$(QEMU)" $(NODE) ports/head/test.mjs "$$scratch" build/ia16-head/head

ia16-pathname: build/shell-cf-split.bin
	$(MAKE) -f ports/pathname/Makefile NODE="$(NODE)" NASM="$(NASM)"

ia16-uniq: build/shell-cf-split.bin
	$(MAKE) -f ports/uniq/Makefile NODE="$(NODE)" NASM="$(NASM)"

test-ia16-uniq: ia16-uniq
	@scratch=$$(mktemp -d) || exit 1; trap 'rm -r "$$scratch"' EXIT; \
	    $(MAKE) cf-boot CF_NET=1 CF_SPLIT_SHELL=1 CF_WIDE=1 DISK="$$scratch/disk.img" && \
	    QEMU="$(QEMU)" $(NODE) ports/uniq/test.mjs "$$scratch" build/ia16-uniq/uniq

ia16-wc: build/shell-cf-split.bin
	$(MAKE) -f ports/wc/Makefile NODE="$(NODE)" NASM="$(NASM)"

test-ia16-wc: ia16-wc
	@scratch=$$(mktemp -d) || exit 1; trap 'rm -r "$$scratch"' EXIT; \
	    $(MAKE) cf-boot CF_NET=1 CF_SPLIT_SHELL=1 CF_WIDE=1 DISK="$$scratch/disk.img" && \
	    QEMU="$(QEMU)" $(NODE) ports/wc/test.mjs "$$scratch" build/ia16-wc/wc

ia16-comm: build/shell-cf-split.bin
	$(MAKE) -f ports/comm/Makefile NODE="$(NODE)" NASM="$(NASM)"

ia16-dc: build/shell-cf-split.bin
	$(MAKE) -f ports/dc/Makefile NODE="$(NODE)" NASM="$(NASM)"

ia16-ee: build/shell-cf-split.bin
	$(MAKE) -f ports/ee/Makefile NODE="$(NODE)" NASM="$(NASM)"

ia16-env: build/shell-cf-split.bin
	$(MAKE) -f ports/env/Makefile NODE="$(NODE)" NASM="$(NASM)"

ia16-uname: build/shell-cf-split.bin
	$(MAKE) -f ports/uname/Makefile NODE="$(NODE)" NASM="$(NASM)"

ia16-gunzip: build/shell-cf-split.bin
	$(MAKE) -f ports/gunzip/Makefile NODE="$(NODE)" NASM="$(NASM)"

test-ia16-gunzip: ia16-gunzip
	@scratch=$$(mktemp -d) || exit 1; trap 'rm -r "$$scratch"' EXIT; \
	    $(MAKE) cf-boot CF_NET=1 CF_SPLIT_SHELL=1 CF_WIDE=1 DISK="$$scratch/disk.img" && \
	    QEMU="$(QEMU)" $(NODE) ports/gunzip/test.mjs "$$scratch" build/ia16-gunzip/gunzip

ia16-indent: build/shell-cf-split.bin
	$(MAKE) -f ports/indent/Makefile NODE="$(NODE)" NASM="$(NASM)"

test-ia16-indent: ia16-indent
	@scratch=$$(mktemp -d) || exit 1; trap 'rm -r "$$scratch"' EXIT; \
	    $(MAKE) cf-boot CF_NET=1 CF_SPLIT_SHELL=1 CF_WIDE=1 DISK="$$scratch/disk.img" && \
	    QEMU="$(QEMU)" $(NODE) ports/indent/test.mjs "$$scratch" build/ia16-indent/indent

ia16-logger: build/shell-cf-split.bin
	$(MAKE) -f ports/logger/Makefile NODE="$(NODE)" NASM="$(NASM)"

test-ia16-ee: ia16-ee
	@scratch=$$(mktemp -d) || exit 1; trap 'rm -r "$$scratch"' EXIT; \
	    $(MAKE) cf-boot CF_NET=1 CF_SPLIT_SHELL=1 CF_WIDE=1 DISK="$$scratch/ee.img" && \
	    $(NODE) ports/ee/test.mjs "$(QEMU)" "$$scratch/ee.img" build/ia16-ee/ee

ia16-pathchk: build/shell-cf-split.bin
	$(MAKE) -f ports/pathchk/Makefile NODE="$(NODE)" NASM="$(NASM)"

ia16-lua: build/shell-cf-split.bin
	$(MAKE) -f ports/lua10/Makefile NODE="$(NODE)" NASM="$(NASM)"

test-ia16-lua: ia16-lua
	@scratch=$$(mktemp -d) || exit 1; trap 'rm -r "$$scratch"' EXIT; \
	    $(MAKE) cf-boot CF_NET=1 CF_SPLIT_SHELL=1 CF_WIDE=1 NE2K_BASE=0x300 DISK="$$scratch/disk.img" && \
	    $(NODE) tools/cfspool.mjs put "$$scratch/disk.img" lua-test build/ia16-lua/lua10 && \
	    BSD286_TEST_LUA=1 $(NODE) tools/httpd-test.mjs "$$scratch/disk.img" "$(QEMU)"

ia16-m4: build/shell-cf-split.bin
	$(MAKE) -f ports/m4/Makefile NODE="$(NODE)" NASM="$(NASM)"

test-ia16-m4: ia16-m4
	@scratch=$$(mktemp -d) || exit 1; trap 'rm -r "$$scratch"' EXIT; \
	    $(MAKE) cf-boot CF_NET=1 CF_SPLIT_SHELL=1 CF_WIDE=1 DISK="$$scratch/disk.img" && \
	    QEMU="$(QEMU)" $(NODE) ports/m4/test.mjs "$$scratch" build/ia16-m4/bsdm4

ia16-pr: build/shell-cf-split.bin
	$(MAKE) -f ports/pr/Makefile NODE="$(NODE)" NASM="$(NASM)"

ia16-regex:
	$(MAKE) -f ports/regex/Makefile NODE="$(NODE)"

test-ia16-regex: build/shell-cf-split.bin
	$(MAKE) -f ports/regex/Makefile NODE="$(NODE)" NASM="$(NASM)" check
	@scratch=$$(mktemp -d) || exit 1; trap 'rm -r "$$scratch"' EXIT; \
	    $(MAKE) cf-boot CF_NET=1 CF_SPLIT_SHELL=1 CF_WIDE=1 DISK="$$scratch/disk.img" && \
	    QEMU="$(QEMU)" $(NODE) ports/regex/test.mjs "$$scratch/disk.img" build/ia16-regex/regex-check

ia16-sed: ia16-regex build/shell-cf-split.bin
	$(MAKE) -f ports/sed/Makefile NODE="$(NODE)" NASM="$(NASM)"

ia16-sed-split: build/shell-cf-split.bin
	$(MAKE) -f ports/sed/Makefile SED_SPLIT=1 NODE="$(NODE)" NASM="$(NASM)"

ia16-grep: ia16-regex build/shell-cf-split.bin
	$(MAKE) -f ports/grep/Makefile NODE="$(NODE)" NASM="$(NASM)"

test-ia16-grep: ia16-grep
	@scratch=$$(mktemp -d) || exit 1; trap 'rm -r "$$scratch"' EXIT; \
	    $(MAKE) cf-boot CF_NET=1 CF_SPLIT_SHELL=1 CF_WIDE=1 DISK="$$scratch/disk.img" && \
	    QEMU="$(QEMU)" $(NODE) ports/grep/test.mjs "$$scratch" build/ia16-grep/grep

test-ia16-sed: ia16-sed
	@scratch=$$(mktemp -d) || exit 1; trap 'rm -r "$$scratch"' EXIT; \
	    $(MAKE) cf-boot CF_NET=1 CF_SPLIT_SHELL=1 CF_WIDE=1 DISK="$$scratch/disk.img" && \
	    QEMU="$(QEMU)" $(NODE) ports/sed/test.mjs "$$scratch" build/ia16-sed/bsdsed

test-ia16-sed-split: ia16-sed-split
	@scratch=$$(mktemp -d) || exit 1; trap 'rm -r "$$scratch"' EXIT; \
	    $(MAKE) cf-update DISK="$$scratch/disk.img" && \
	    QEMU="$(QEMU)" $(NODE) ports/sed/test.mjs "$$scratch" build/ia16-sed-split/bsdsed --split

ia16-sort: build/shell-cf-split.bin
	$(MAKE) -f ports/sort/Makefile NODE="$(NODE)" NASM="$(NASM)"

ia16-units: build/shell-cf-split.bin
	$(MAKE) -f ports/units/Makefile NODE="$(NODE)" NASM="$(NASM)"

ia16-wump: build/shell-cf-split.bin
	$(MAKE) -f ports/wump/Makefile NODE="$(NODE)" NASM="$(NASM)"

ia16-yacc: build/shell-cf-split.bin
	$(MAKE) -f ports/yacc/Makefile NODE="$(NODE)" NASM="$(NASM)"

test-ia16-yacc: ia16-yacc
	@scratch=$$(mktemp -d) || exit 1; trap 'rm -r "$$scratch"' EXIT; \
	    $(MAKE) cf-boot CF_NET=1 CF_SPLIT_SHELL=1 CF_WIDE=1 DISK="$$scratch/disk.img" && \
	    QEMU="$(QEMU)" $(NODE) ports/yacc/test.mjs "$$scratch" build/ia16-yacc/yacc

test-ia16-wump: ia16-wump
	@scratch=$$(mktemp -d) || exit 1; trap 'rm -r "$$scratch"' EXIT; \
	    $(MAKE) cf-boot CF_NET=1 CF_SPLIT_SHELL=1 CF_WIDE=1 DISK="$$scratch/wump.img" && \
	    $(NODE) ports/wump/test.mjs "$(QEMU)" "$$scratch/wump.img" build/ia16-wump/wump

test-ia16-sort: ia16-sort
	@scratch=$$(mktemp -d) || exit 1; trap 'rm -r "$$scratch"' EXIT; \
	    $(MAKE) cf-boot CF_NET=1 CF_SPLIT_SHELL=1 CF_WIDE=1 DISK="$$scratch/sort.img" && \
	    $(NODE) ports/sort/test.mjs "$(QEMU)" "$$scratch/sort.img" build/ia16-sort/sort

.PHONY: dos-cf dos-cf-xtide dos-cf-xtide-workstation dos-cf-xtide-vga-cache dos-cf-xtide-ram-cache dos-cf-xtide-ems-cache rebuild-xtide-kernel test-dos-cf test-dos-reclaim-286 test-dos-spoolget test-dos-spoolpack test-native-kernel test-native-server test-native-xtide
.PHONY: test-native-server-runtime test-native-xtide-runtime test-native-server-admin test-native-xtide-admin
.PHONY: test-native-server-shell test-native-server-selfhost
.PHONY: dos-cf-split dos-cf-split-xtide test-dos-cf-split test-native-dos-cf-split
ifeq ($(CF_NET),1)
DOS_KERNEL = build/286BSDCF-SPLIT.COM
DOS_LISTING = build/kernel-cf-split.lst
DOS_SHELL = build/shell-cf-split.bin
DOS_LOADER = build/286NET.COM
DOS_IMAGE = build/286NET.IMG
else
DOS_KERNEL = build/286ATVTCF-SPLIT.COM
DOS_LISTING = build/kernel-at-vt-cf-split.lst
DOS_SHELL = build/shell-at-cf-split.bin
DOS_SERVER_SOURCE = build/shell-cf-split.bin
DOS_LOADER = build/286DOS.COM
DOS_IMAGE = build/286BSD.IMG
endif

dos-cf: $(DOS_KERNEL) $(DOS_SERVER_SOURCE)
	$(NODE) tools/mkbuilddisk.mjs --cf-wide "$(or $(DISK),$(DOS_IMAGE))" \
	    $(DOS_KERNEL) $(DOS_LISTING) $(DOS_SHELL) $(DOS_SERVER_SOURCE)
	cp $(DOS_KERNEL) $(DOS_LOADER)

dos-cf-split: DOS_SPLIT_DIR = build/dos-split$(if $(filter 1,$(DOS_SPLIT_TOOLCHAIN)),-toolchain)
dos-cf-split: DOS_SPLIT_IO = -DNE2K_BASE=$(NE2K_BASE)
dos-cf-split-xtide: DOS_SPLIT_DIR = build/dos-split-xtide$(if $(filter 1,$(DOS_SPLIT_TOOLCHAIN)),-toolchain)
dos-cf-split-xtide: DOS_SPLIT_IO = -DNE2K_BASE=$(XTIDE_NE2K_BASE) -DCF_XTIDE=1
dos-cf-split dos-cf-split-xtide: build/shell-cf-split.inc $(if $(filter 1,$(DOS_SPLIT_TOOLCHAIN)),$(ASH_TOOLCHAIN),$(if $(filter 1,$(DOS_SPLIT_SUBC)),subc-self))
	mkdir -p "$(DOS_SPLIT_DIR)"
	@set -e; scratch=$$(mktemp -d "$(DOS_SPLIT_DIR)/pack.XXXXXX"); trap 'rm -r "$$scratch"' EXIT; \
	    $(NASM) $(DOS_SPLIT_IO) -DCF_ROOT=1 -DCF_SPLIT_SHELL=1 -DCF_SPLIT_EXEC=1 \
	        '-DSHELL_INCLUDE="shell-cf-split.inc"' -I src/ -I build/ -f bin -o "$$scratch/286NET.COM" src/kernel.asm; \
	    $(NASM) $(DOS_SPLIT_IO) -DCF_ROOT=1 -DCF_SPLIT_SHELL=1 -DCF_RAW_INSTALL=1 \
	        '-DSHELL_INCLUDE="shell-cf-split.inc"' -I src/ -I build/ -f bin \
	        -l "$$scratch/cf-bootstrap.lst" -o "$$scratch/cf-bootstrap.bin" src/kernel.asm; \
	    if [ "$(DOS_SPLIT_TOOLCHAIN)" = 1 ]; then \
	        mkdir "$$scratch/programs"; \
	        if [ -n "$$BSD286_PORT_BIN_DIR" ]; then \
	            cp -R "$$BSD286_PORT_BIN_DIR/." "$$scratch/programs/"; \
	        fi; \
	        $(call stage_ash_toolchain,$$scratch/programs); \
	        export BSD286_EXEC_SHELL=build/ia16-ash-split/ash; \
	        export BSD286_PORT_BIN_DIR="$$scratch/programs"; \
	    fi; \
	    BSD286_SUBC_DIR="$(if $(filter 1,$(DOS_SPLIT_SUBC) $(DOS_SPLIT_TOOLCHAIN)),build/subc-self)" \
	    $(NODE) tools/mkbuilddisk.mjs --cf-wide "$(or $(DISK),$(DOS_SPLIT_DIR)/286NET.IMG)" \
	        "$$scratch/cf-bootstrap.bin" "$$scratch/cf-bootstrap.lst" build/shell-cf-split.bin; \
	    mv "$$scratch/286NET.COM" "$(DOS_SPLIT_DIR)/286NET.COM"

test-dos-cf-split:
	test -n "$(FREEDOS_IMG)"
	@scratch=$$(mktemp -d) || exit 1; trap 'rm -r "$$scratch"' EXIT; \
	    $(MAKE) dos-cf-split DOS_SPLIT_DIR="$$scratch" DOS_SPLIT_SUBC=1 && \
	    BSD286_TEST_DOS_SPLIT=1 BSD286_TEST_DOS_TOOLCHAIN="$(DOS_SPLIT_TOOLCHAIN)" \
	        NE2K_BASE="$(NE2K_BASE)" NE2K_IRQ="$(NE2K_IRQ)" \
	        $(NODE) tools/dos-cf-test.mjs "$(FREEDOS_IMG)" "$(QEMU)" 1 "$$scratch"

test-native-dos-cf-split: subc-self build/cf-mbr.bin
	test -n "$(FREEDOS_IMG)"
	@scratch=$$(mktemp -d) || exit 1; trap 'rm -r "$$scratch"' EXIT; \
	    $(MAKE) dos-cf-split DOS_SPLIT_DIR="$$scratch" && \
	    BSD286_TEST_DOS_SPLIT=build/subc-self BSD286_TEST_NATIVE_DOS_SPLIT=1 BSD286_TEST_NATIVE_SERVER_SHELL=1 \
	        NE2K_BASE="$(NE2K_BASE)" NE2K_IRQ="$(NE2K_IRQ)" \
	        $(NODE) tools/dos-cf-test.mjs "$(FREEDOS_IMG)" "$(QEMU)" 1 "$$scratch"

test-dos-cf: $(if $(DOS_RELEASE_DIR),,$(DOS_KERNEL) $(DOS_SERVER_SOURCE))
	test -n "$(FREEDOS_IMG)"
	NE2K_BASE="$(NE2K_BASE)" NE2K_IRQ="$(NE2K_IRQ)" $(NODE) tools/dos-cf-test.mjs "$(FREEDOS_IMG)" "$(QEMU)" $(CF_NET) "$(DOS_RELEASE_DIR)"

test-dos-reclaim-286:
	BSD286_BOOT_DOSBOX="$(DOSBOX)" $(MAKE) test-dos-cf CF_NET=0

test-dos-spoolget:
	BSD286_TEST_SPOOLGET=1 $(MAKE) test-dos-cf CF_NET=0

test-dos-spoolpack:
	BSD286_TEST_SPOOLPACK=1 $(MAKE) test-dos-cf CF_NET=0

test-native-kernel:
	BSD286_TEST_NATIVE_KERNEL=1 $(MAKE) test-dos-cf CF_NET=0

test-native-server: $(if $(DOS_RELEASE_DIR),,build/286BSDCF-SPLIT.COM)
	BSD286_TEST_NATIVE_KERNEL=1 BSD286_TEST_NATIVE_SERVER=1 $(MAKE) test-dos-cf CF_NET=1

test-native-xtide:
	BSD286_TEST_NATIVE_KERNEL=1 BSD286_TEST_NATIVE_XTIDE=1 $(MAKE) test-dos-cf CF_NET=0

test-native-server-runtime:
	BSD286_TEST_NATIVE_NET_STORE=1 $(MAKE) test-native-server

test-native-xtide-runtime:
	BSD286_TEST_NATIVE_NET_STORE=1 $(MAKE) test-native-xtide

test-native-server-admin:
	BSD286_TEST_NATIVE_NET_ADMIN=1 $(MAKE) test-native-server

test-native-xtide-admin:
	BSD286_TEST_NATIVE_NET_ADMIN=1 $(MAKE) test-native-xtide

test-native-server-shell: build/cf-mbr.bin build/shell-cf-split.bin $(if $(DOS_RELEASE_DIR),,build/286BSDCF-SPLIT.COM)
	BSD286_TEST_NATIVE_SERVER_SHELL=1 $(MAKE) test-dos-cf CF_NET=0

test-native-server-selfhost: build/cf-mbr.bin build/shell-cf-split.bin $(if $(DOS_RELEASE_DIR),,build/286BSDCF-SPLIT.COM)
	BSD286_TEST_NATIVE_SERVER_SHELL=1 $(MAKE) test-dos-cf CF_NET=1

dos-cf-xtide: build/xtide/286NET.COM build/shell-cf-split.bin
	$(NODE) tools/mkbuilddisk.mjs --cf-wide "$(or $(DISK),build/xtide/286NET.IMG)" \
	    $< build/xtide/kernel.lst build/shell-cf-split.bin

dos-cf-xtide-workstation: build/xtide/286DOS.COM build/shell-cf-split.bin
dos-cf-xtide-vga-cache: build/xtide-vga/286DOS.COM build/shell-cf-split.bin
dos-cf-xtide-ram-cache: build/xtide-ram/286DOS.COM build/shell-cf-split.bin
dos-cf-xtide-ems-cache: build/xtide-ems/286DOS.COM build/shell-cf-split.bin
dos-cf-xtide-workstation dos-cf-xtide-vga-cache dos-cf-xtide-ram-cache dos-cf-xtide-ems-cache:
	$(NODE) tools/mkbuilddisk.mjs --cf-wide "$(or $(DISK),$(<D)/286BSD.IMG)" \
	    $< $(<D)/kernel-at.lst build/shell-at-cf-split.bin build/shell-cf-split.bin

build/xtide/286NET.COM: src/kernel.asm $(wildcard src/*.inc) build/shell-cf-split.inc | build
	@mkdir -p "$(@D)"
	$(NASM) -DNE2K_BASE=$(XTIDE_NE2K_BASE) -DCF_ROOT=1 -DCF_SPLIT_SHELL=1 -DCF_XTIDE=1 \
	    '-DSHELL_INCLUDE="shell-cf-split.inc"' -I src/ -I build/ -f bin -l build/xtide/kernel.lst -o $@ $<
	@printf '%s\n' "$(XTIDE_NE2K_BASE)" > "$@.ne2k-base"

build/xtide-vga/286DOS.COM: XTIDE_WORKSTATION_FLAGS = -DCF_VGA_CACHE=1
build/xtide-ram/286DOS.COM: XTIDE_WORKSTATION_FLAGS = -DCF_RAM_CACHE=1 '-DRAM_CACHE_KIB=$(RAM_KIB)'
build/xtide-ems/286DOS.COM: XTIDE_WORKSTATION_FLAGS = -DCF_EMS_CACHE=1 '-DEMS_PAGE_PORT=$(EMS_PORT)' '-DEMS_PAGE_FRAME=$(EMS_FRAME)' '-DEMS_CACHE_KIB=$(EMS_KIB)'
build/xtide/286DOS.COM build/xtide-vga/286DOS.COM build/xtide-ram/286DOS.COM build/xtide-ems/286DOS.COM: src/kernel.asm $(wildcard src/*.inc) build/shell-at-cf-split.inc | build
	@mkdir -p "$(@D)"
	$(NASM) -DCF_ROOT=1 -DNO_NIC=1 -DCF_SPLIT_SHELL=1 -DCF_VT_SWAP=1 -DCF_XTIDE=1 $(XTIDE_WORKSTATION_FLAGS) \
	    '-DSHELL_INCLUDE="shell-at-cf-split.inc"' -I src/ -I build/ -f bin -l "$(@D)/kernel-at.lst" -o $@ $<
	@if test "$@" = build/xtide-ram/286DOS.COM; then printf '%s\n' "$(RAM_KIB)" > "$@.ram-kib"; fi

build/xtide-ems/286DOS.COM: rebuild-xtide-kernel

ifneq ($(RAM_KIB),$(shell cat build/xtide-ram/286DOS.COM.ram-kib 2>/dev/null))
build/xtide-ram/286DOS.COM: rebuild-xtide-kernel
endif

ifneq ($(XTIDE_NE2K_BASE),$(shell cat build/xtide/286NET.COM.ne2k-base 2>/dev/null))
build/xtide/286NET.COM: rebuild-xtide-kernel
endif

build:
	mkdir -p build

build/rootfs.inc: tools/rootfs.mjs tools/cf-layout.mjs tools/generated-file.mjs src/commands.def $(wildcard src/*-rom.h) $(shell find rootfs -type f) | build
	$(NODE) tools/rootfs.mjs $@ --rom

build/libworker.o: src/worker-library.asm src/worker-alloc.asm src/worker-stdio.asm src/worker-format.asm src/worker-memory.inc src/format-spec.inc src/abi.inc src/user-asm.inc | build
	$(NASM) -I src/ -f bin -o $@ $<

build/rootfs-cf.inc: tools/rootfs.mjs tools/cf-layout.mjs tools/generated-file.mjs $(wildcard src/*) build/libworker.o $(shell find rootfs -type f) | build
	$(NODE) tools/rootfs.mjs $@

build/shell-at.bin: SHELL_DEFINES = -DNO_NIC=1
build/shell-cf.bin: SHELL_DEFINES = -DCF_ROOT=1
build/shell-at-cf.bin: SHELL_DEFINES = -DCF_ROOT=1 -DNO_NIC=1
build/shell-at-test.bin: SHELL_DEFINES = -DNO_NIC=1 -DSELFTEST_BOOT=1
build/shell-cf-split.bin: SHELL_DEFINES = -DCF_ROOT=1 -DCF_SPLIT_SHELL=1
build/shell-at-cf-split.bin: SHELL_DEFINES = -DCF_ROOT=1 -DNO_NIC=1 -DCF_SPLIT_SHELL=1
build/shell-cf-split.inc: SHELL_SOURCE_FLAGS = --disk-net-store

build/shell-%.bin: src/shell.asm $(wildcard src/*.inc) build/rootfs.inc build/rootfs-cf.inc | build
	$(NASM) $(SHELL_DEFINES) -I src/ -I build/ -f bin -o $@ $<

build/shell-%.inc: build/shell-%.bin tools/mkshell.mjs tools/pack.mjs tools/cf-layout.mjs tools/generated-file.mjs | build
	$(NODE) tools/mkshell.mjs $< $@ $(SHELL_SOURCE_FLAGS)

build/286BSD.COM: src/kernel.asm $(wildcard src/*.inc) build/shell-net.inc | build
	$(NASM) -DNE2K_BASE=$(NE2K_BASE) -I src/ -I build/ -f bin -l build/kernel.lst -o $@ $<
	@printf '%s\n' "$(NE2K_BASE)" > "$@.ne2k-base"

build/286AT.COM: src/kernel.asm $(wildcard src/*.inc) build/shell-at.inc | build
	$(NASM) -DNO_NIC=1 '-DSHELL_INCLUDE="shell-at.inc"' -I src/ -I build/ -f bin -l build/kernel-at.lst -o $@ $<

build/286ATCF.COM: src/kernel.asm $(wildcard src/*.inc) build/shell-at-cf.inc | build
	$(NASM) -DCF_ROOT=1 -DNO_NIC=1 '-DSHELL_INCLUDE="shell-at-cf.inc"' -I src/ -I build/ -f bin -l build/kernel-at-cf.lst -o $@ $<

build/286ATVTCF.COM: src/kernel.asm $(wildcard src/*.inc) build/shell-at-cf.inc | build
	$(NASM) -DCF_ROOT=1 -DNO_NIC=1 -DCF_VT_SWAP=1 '-DSHELL_INCLUDE="shell-at-cf.inc"' -I src/ -I build/ -f bin -l build/kernel-at-vt-cf.lst -o $@ $<

build/286ATCF-SPLIT.COM: src/kernel.asm $(wildcard src/*.inc) build/shell-at-cf-split.inc | build
	$(NASM) -DCF_ROOT=1 -DNO_NIC=1 -DCF_SPLIT_SHELL=1 '-DSHELL_INCLUDE="shell-at-cf-split.inc"' -I src/ -I build/ -f bin -l build/kernel-at-cf-split.lst -o $@ $<

build/286ATVTCF-SPLIT.COM: src/kernel.asm $(wildcard src/*.inc) build/shell-at-cf-split.inc | build
	$(NASM) -DCF_ROOT=1 -DNO_NIC=1 -DCF_VT_SWAP=1 -DCF_SPLIT_SHELL=1 '-DSHELL_INCLUDE="shell-at-cf-split.inc"' -I src/ -I build/ -f bin -l build/kernel-at-vt-cf-split.lst -o $@ $<

cf-partition: $(CF_COM) $(CF_SHELL) $(CF_SERVER_SOURCE)
	$(NODE) tools/mkbuilddisk.mjs $(CF_LAYOUT) "$(or $(DISK),build/cf-partition.img)" $(CF_COM) $(CF_LISTING) $(CF_SHELL) $(CF_SERVER_SOURCE)

build/cf-mbr.bin: src/boot-cf.asm src/cf-boot-defs.inc | build
	$(NASM) -I src/ -f bin -o $@ $<

cf-boot: $(CF_COM) $(CF_SHELL) $(CF_SERVER_SOURCE) build/cf-mbr.bin
	@scratch=$$(mktemp -d) || exit 1; trap 'rm -r "$$scratch"' EXIT; \
	    $(NODE) tools/mkbuilddisk.mjs $(CF_LAYOUT) "$$scratch/partition.img" $(CF_COM) $(CF_LISTING) $(CF_SHELL) $(CF_SERVER_SOURCE) && \
	    $(NODE) tools/mkcfboot.mjs "$(or $(DISK),build/cf-boot.img)" build/cf-mbr.bin "$$scratch/partition.img"

.PHONY: cf-update test-cf-update
cf-update: build/286RAWCF.COM build/shell-cf-split.bin build/cf-mbr.bin
	@scratch=$$(mktemp -d) || exit 1; trap 'rm -r "$$scratch"' EXIT; \
	    $(NODE) tools/mkbuilddisk.mjs --cf-wide "$$scratch/partition.img" $< build/kernel-raw-cf.lst build/shell-cf-split.bin && \
	    $(NODE) tools/mkcfboot.mjs "$(or $(DISK),build/cf-update.img)" build/cf-mbr.bin "$$scratch/partition.img" --slots

test-cf-update:
	@scratch=$$(mktemp -d) || exit 1; \
	    if $(MAKE) cf-update DISK="$$scratch/stock.img" && \
	        $(NODE) tools/cf-update-test.mjs "$(QEMU)" "$$scratch/stock.img" "$$scratch/test.img"; then \
	        rm -r "$$scratch"; \
	    else \
	        echo "Raw CF test images retained in $$scratch" >&2; exit 1; \
	    fi

build/286RAWCF.COM: src/kernel.asm $(wildcard src/*.inc) build/shell-cf-split.inc | build
	$(NASM) -DNE2K_BASE=$(NE2K_BASE) -DCF_ROOT=1 -DCF_SPLIT_SHELL=1 -DCF_RAW_INSTALL=1 \
	    '-DSHELL_INCLUDE="shell-cf-split.inc"' -I src/ -I build/ -f bin -l build/kernel-raw-cf.lst -o $@ $<
	@printf '%s\n' "$(NE2K_BASE)" > "$@.ne2k-base"

.PHONY: cf-vga-cache test-vga-cache
cf-vga-cache:
	$(MAKE) cf-boot CF_NET=0 CF_SPLIT_SHELL=1 CF_WIDE=1 CF_VT_SWAP=0 \
	    CF_COM=build/286ATVGACF.COM CF_LISTING=build/kernel-at-vga-cf.lst \
	    DISK="$(or $(DISK),build/cf-vga-cache.img)"

build/286ATVGACF.COM: src/kernel.asm $(wildcard src/*.inc) build/shell-at-cf-split.inc | build
	$(NASM) -DCF_ROOT=1 -DNO_NIC=1 -DCF_SPLIT_SHELL=1 -DCF_VGA_CACHE=1 \
	    '-DSHELL_INCLUDE="shell-at-cf-split.inc"' -I src/ -I build/ -f bin -l build/kernel-at-vga-cf.lst -o $@ $<

test-vga-cache:
	@scratch=$$(mktemp -d) || exit 1; trap 'rm -r "$$scratch"' EXIT; \
	    $(MAKE) cf-vga-cache DISK="$$scratch/disk.img" && \
	    $(NODE) tools/vga-cache-test.mjs "$(QEMU)" "$$scratch/disk.img"

.PHONY: cf-ram-cache test-ram-cache
cf-ram-cache:
	$(MAKE) cf-boot CF_NET=0 CF_SPLIT_SHELL=1 CF_WIDE=1 CF_VT_SWAP=0 \
	    CF_COM=build/286ATRAMCF.COM CF_LISTING=build/kernel-at-ram-cf.lst \
	    DISK="$(or $(DISK),build/cf-ram-cache.img)"

build/286ATRAMCF.COM: src/kernel.asm $(wildcard src/*.inc) build/shell-at-cf-split.inc | build
	$(NASM) -DCF_ROOT=1 -DNO_NIC=1 -DCF_SPLIT_SHELL=1 -DCF_RAM_CACHE=1 '-DRAM_CACHE_KIB=$(RAM_KIB)' \
	    '-DSHELL_INCLUDE="shell-at-cf-split.inc"' -I src/ -I build/ -f bin -l build/kernel-at-ram-cf.lst -o $@ $<
	@printf '%s\n' "$(RAM_KIB)" > "$@.ram-kib"

ifneq ($(RAM_KIB),$(shell cat build/286ATRAMCF.COM.ram-kib 2>/dev/null))
build/286ATRAMCF.COM: rebuild-xtide-kernel
endif

test-ram-cache:
	@scratch=$$(mktemp -d) || exit 1; trap 'rm -r "$$scratch"' EXIT; \
	    $(MAKE) cf-ram-cache DISK="$$scratch/disk.img" && \
	    $(NODE) tools/ram-cache-test.mjs "$(QEMU)" "$$scratch/disk.img" "$(RAM_KIB)"


.PHONY: test-source-cache test-source-catalog dos-cf-source-cache dos-cf-xtide-source-cache

build/286SRCCF.COM: src/kernel.asm $(wildcard src/*.inc) build/shell-cf-split.inc | build
	$(NASM) -DNE2K_BASE=$(NE2K_BASE) -DCF_ROOT=1 -DCF_SPLIT_SHELL=1 -DCF_SRC_CACHE=1 \
	    '-DSHELL_INCLUDE="shell-cf-split.inc"' -I src/ -I build/ -f bin -l build/kernel-src-cache.lst -o $@ $<
	@printf '%s\n' "$(NE2K_BASE)" > "$@.ne2k-base"

dos-cf-source-cache: build/286BSDCF-SPLIT.COM build/286SRCCF.COM build/shell-cf-split.bin
	@test "$$(wc -c < build/286SRCCF.COM)" -le 65280
	@mkdir -p build/dos-src-cache
	$(NODE) tools/mkbuilddisk.mjs --cf-wide "$(or $(DISK),build/dos-src-cache/286NET.IMG)" \
	    $< build/kernel-cf-split.lst build/shell-cf-split.bin
	cp build/286SRCCF.COM build/dos-src-cache/286NET.COM

dos-cf-xtide-source-cache: build/xtide/286NET.COM build/xtide-src-cache/286NET.COM build/shell-cf-split.bin
	@test "$$(wc -c < build/xtide-src-cache/286NET.COM)" -le 65280
	$(NODE) tools/mkbuilddisk.mjs --cf-wide "$(or $(DISK),build/xtide-src-cache/286NET.IMG)" \
	    $< build/xtide/kernel.lst build/shell-cf-split.bin

build/xtide-src-cache/286NET.COM: src/kernel.asm $(wildcard src/*.inc) build/shell-cf-split.inc | build
	@mkdir -p "$(@D)"
	$(NASM) -DNE2K_BASE=$(XTIDE_NE2K_BASE) -DCF_ROOT=1 -DCF_SPLIT_SHELL=1 -DCF_XTIDE=1 -DCF_SRC_CACHE=1 \
	    '-DSHELL_INCLUDE="shell-cf-split.inc"' -I src/ -I build/ -f bin -l "$(@D)/kernel.lst" -o $@ $<
	@printf '%s\n' "$(XTIDE_NE2K_BASE)" > "$@.ne2k-base"

ifneq ($(XTIDE_NE2K_BASE),$(shell cat build/xtide-src-cache/286NET.COM.ne2k-base 2>/dev/null))
build/xtide-src-cache/286NET.COM: rebuild-xtide-kernel
endif

test-source-cache:
	@test -n "$(FREEDOS_IMG)" || { echo "Set FREEDOS_IMG to a bootable FreeDOS floppy image."; exit 1; }
	@scratch=$$(mktemp -d) || exit 1; trap 'rm -r "$$scratch"' EXIT; \
	    $(MAKE) dos-cf-source-cache DISK="$$scratch/286NET.IMG" && \
	    cp build/dos-src-cache/286NET.COM "$$scratch/286NET.COM" && \
	    BSD286_TEST_SOURCE_CACHE=1 $(MAKE) test-dos-cf CF_NET=1 DOS_RELEASE_DIR="$$scratch"

test-source-catalog:
	@test -n "$(FREEDOS_IMG)" || { echo "Set FREEDOS_IMG to a bootable FreeDOS floppy image."; exit 1; }
	$(NODE) tools/source-catalog-test.mjs "$(FREEDOS_IMG)" "$(QEMU)" "$(MAKE)"

run-cf:
	$(QEMU) $(QEMU_CF) $(if $(filter 1,$(CF_NET)),$(QEMU_NET)) \
	    -drive "file=$(or $(DISK),build/cf-boot.img),if=ide,format=raw" -serial stdio

.PHONY: run-server
SERVER_IMAGE = build/cf-server$(if $(filter-out 0x300,$(NE2K_BASE)),-ne$(NE2K_BASE)).img
run-server: $(if $(DISK),,$(SERVER_IMAGE))
	$(MAKE) run-cf CF_NET=1 DISK="$(or $(DISK),$(SERVER_IMAGE))" HTTP_PORT="$(or $(HTTP_PORT),8080)"

$(SERVER_IMAGE): | build
	MAKE="$(MAKE)" QEMU="$(QEMU)" NE2K_BASE="$(NE2K_BASE)" $(NODE) tools/release.mjs --server "$@"

build/286BSDCF.COM: src/kernel.asm $(wildcard src/*.inc) build/shell-cf.inc | build
	$(NASM) -DNE2K_BASE=$(NE2K_BASE) -DCF_ROOT=1 '-DSHELL_INCLUDE="shell-cf.inc"' -I src/ -I build/ -f bin -l build/kernel-cf.lst -o $@ $<
	@printf '%s\n' "$(NE2K_BASE)" > "$@.ne2k-base"

build/286BSDCF-SPLIT.COM: src/kernel.asm $(wildcard src/*.inc) build/shell-cf-split.inc | build
	$(NASM) -DNE2K_BASE=$(NE2K_BASE) -DCF_ROOT=1 -DCF_SPLIT_SHELL=1 '-DSHELL_INCLUDE="shell-cf-split.inc"' -I src/ -I build/ -f bin -l build/kernel-cf-split.lst -o $@ $<
	@printf '%s\n' "$(NE2K_BASE)" > "$@.ne2k-base"

NE2K_KERNELS = build/286BSD.COM build/286BSDCF.COM build/286BSDCF-SPLIT.COM build/286SRCCF.COM build/286RAWCF.COM
.PHONY: rebuild-ne2k-kernel
$(foreach kernel,$(NE2K_KERNELS),$(if $(filter $(NE2K_BASE),$(shell cat "$(kernel).ne2k-base" 2>/dev/null)),,$(eval $(kernel): rebuild-ne2k-kernel)))

build/boot-cf.img: src/boot-test.asm build/286BSDCF.COM
	$(NASM) -f bin '-DCOM_PAYLOAD="build/286BSDCF.COM"' -o $@ $<

test-cf: build/boot-cf.img build/286ATCF$(CF_SUFFIX).COM
	$(NODE) tools/storage-test.mjs $(QEMU)
	BSD286_CF_SPLIT=$(CF_SPLIT_SHELL) $(NODE) tools/fat-test.mjs $(QEMU) $(NASM)

test-cf-boot: CF_DIRS = 0
test-cf-dirs: CF_DIRS = 1
test-cf-boot test-cf-dirs: build/286ATCF$(CF_SUFFIX).COM build/cf-mbr.bin
	$(NODE) tools/cf-boot-test.mjs $(QEMU) $(CF_TEST_LAYOUT) \
	    build/286ATCF$(CF_SUFFIX).COM build/kernel-at-cf$(CF_LISTING_SUFFIX).lst \
	    $(if $(filter 1,$(CF_SPLIT_SHELL)),build/shell-at-cf-split.bin build/shell-cf-split.bin)

ifeq ($(CF_SPLIT_SHELL),1)
test-cf-boot test-cf-dirs: build/shell-at-cf-split.bin build/shell-cf-split.bin build/boot-at-test.img build/boot-at-1200.img
endif

.PHONY: test-native-boot-286
test-native-boot-286:
	BSD286_BOOT_DOSBOX="$(DOSBOX)" $(MAKE) test-cf-dirs CF_SPLIT_SHELL=1 CF_WIDE=1

test-cf-server:
	@scratch=$$(mktemp -d) || exit 1; trap 'rm -r "$$scratch"' EXIT; \
	    $(MAKE) cf-boot CF_NET=1 CF_VT_SWAP=0 DISK="$$scratch/disk.img" && \
	    BSD286_CF_BOOT=1 BSD286_CF_SPLIT=$(CF_SPLIT_SHELL) BSD286_CF_DIRS=$(if $(filter 1,$(CF_WIDE)),1,$(CF_DIRS)) \
	      BSD286_CF="$$scratch/disk.img" BSD286_RAM=1M $(NODE) tools/smoke.mjs $(QEMU)

.PHONY: test-cf-telnet-capacity
test-cf-telnet-capacity:
	@scratch=$$(mktemp -d) || exit 1; trap 'rm -r "$$scratch"' EXIT; \
	    $(MAKE) cf-boot CF_NET=1 CF_SPLIT_SHELL=1 CF_WIDE=1 DISK="$$scratch/low.img" && \
	    cp "$$scratch/low.img" "$$scratch/high.img" && \
	    BSD286_TEST_TELNET_CAPACITY=3 BSD286_CF_BOOT=1 BSD286_CF_SPLIT=1 \
	      BSD286_CF="$$scratch/low.img" BSD286_RAM=1M $(NODE) tools/smoke.mjs $(QEMU) && \
	    BSD286_TEST_TELNET_CAPACITY=7 BSD286_CF_BOOT=1 BSD286_CF_SPLIT=1 \
	      BSD286_CF="$$scratch/high.img" BSD286_RAM=8M $(NODE) tools/smoke.mjs $(QEMU)

test-cf-286: $(CF_COM) build/cf-mbr.bin
	@scratch=$$(mktemp -d) || exit 1; trap 'rm -r "$$scratch"' EXIT; \
	    $(MAKE) cf-boot DISK="$$scratch/disk.img" && \
	    cylinders=$$(( $$(wc -c < "$$scratch/disk.img") / (512 * 16 * 16) )) && \
	    SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy $(DOSBOX) -defaultconf -nogui -nomenu -fastlaunch \
	      -set 'cputype=286' -set 'core=normal' -set 'memsize=1' -set 'cycles=fixed $(DOSBOX_BOOT_CYCLES)' \
	      -set 'sbtype=none' -set 'mididevice=none' -set "serial1=file file:$$scratch/serial.log" \
	      -c "imgmount 2 \"$$scratch/disk.img\" -t hdd -fs none -size 512,16,16,$$cylinders -ide 1m" \
	      -c 'boot -l c' -time-limit $(DOSBOX_BOOT_SECONDS) > "$$scratch/dosbox.log" 2>&1 && \
	    grep -q 'rootfs: CF partition, read-only files loaded on demand' "$$scratch/serial.log" && \
	    grep -q 'cpu0: 80286' "$$scratch/serial.log" && \
	    grep -q 'at286%' "$$scratch/serial.log" && cat "$$scratch/serial.log" || \
	    { cat "$$scratch/dosbox.log" "$$scratch/serial.log"; exit 1; }

test-vt-swap:
	@scratch=$$(mktemp -d) || exit 1; trap 'rm -r "$$scratch"' EXIT; \
	    $(MAKE) cf-boot CF_NET=0 CF_VT_SWAP=1 DISK="$$scratch/disk.img" && \
	    BSD286_CF_SPLIT=$(CF_SPLIT_SHELL) $(NODE) tools/console.mjs $(QEMU) virtual-cf "$$scratch/disk.img"

.PHONY: test-ata-recovery
test-ata-recovery:
	@scratch=$$(mktemp -d) || exit 1; trap 'rm -r "$$scratch"' EXIT; \
	    $(MAKE) cf-boot CF_NET=0 CF_VT_SWAP=1 CF_SPLIT_SHELL=1 CF_WIDE=1 DISK="$$scratch/disk.img" && \
	    $(NODE) tools/ata-recovery-test.mjs "$(QEMU)" "$$scratch/disk.img"

.PHONY: test-bmp
test-bmp:
	@scratch=$$(mktemp -d) || exit 1; trap 'rm -r "$$scratch"' EXIT; \
	    $(MAKE) cf-boot CF_NET=0 CF_SPLIT_SHELL=1 CF_WIDE=1 DISK="$$scratch/disk.img" && \
	    $(NODE) tools/bmp-test.mjs "$$scratch/disk.img" $(QEMU)

.PHONY: test-ntpdate
test-ntpdate:
	@scratch=$$(mktemp -d) || exit 1; trap 'rm -r "$$scratch"' EXIT; \
	    $(MAKE) cf-boot CF_NET=1 CF_SPLIT_SHELL=1 CF_WIDE=1 NE2K_BASE=0x300 DISK="$$scratch/disk.img" && \
	    $(NODE) tools/ntpdate-test.mjs "$$scratch/disk.img" "$(QEMU)"

.PHONY: test-dig
test-dig:
	@scratch=$$(mktemp -d) || exit 1; trap 'rm -r "$$scratch"' EXIT; \
	    $(MAKE) cf-boot CF_NET=1 CF_SPLIT_SHELL=1 CF_WIDE=1 NE2K_BASE=0x300 DISK="$$scratch/disk.img" && \
	    $(NODE) tools/dig-test.mjs "$$scratch/disk.img" "$(QEMU)"

.PHONY: test-httpd
test-httpd:
	@scratch=$$(mktemp -d) || exit 1; trap 'rm -r "$$scratch"' EXIT; \
	    $(MAKE) cf-boot CF_NET=1 CF_SPLIT_SHELL=1 CF_WIDE=1 NE2K_BASE=0x300 DISK="$$scratch/disk.img" && \
	    $(NODE) tools/httpd-test.mjs "$$scratch/disk.img" "$(QEMU)"

.PHONY: test-tftpd
test-tftpd:
	@scratch=$$(mktemp -d) || exit 1; trap 'rm -r "$$scratch"' EXIT; \
	    $(MAKE) cf-boot CF_NET=1 CF_SPLIT_SHELL=1 CF_WIDE=1 NE2K_BASE=0x300 DISK="$$scratch/disk.img" && \
	    $(NODE) -e 'const bytes = Buffer.alloc(1024); for (let i = 0; i < bytes.length; i++) bytes[i] = i + (i >> 8); process.stdout.write(bytes);' > "$$scratch/fixture.bin" && \
	    $(NODE) tools/cfspool.mjs put "$$scratch/disk.img" tftp.bin "$$scratch/fixture.bin" && \
	    BSD286_CF_BOOT=1 BSD286_CF_SPLIT=1 BSD286_CF_DIRS=1 BSD286_RAM=4M NE2K_BASE=0x300 \
	      BSD286_CF="$$scratch/disk.img" BSD286_TEST_TFTPD="$$scratch/fixture.bin" $(NODE) tools/smoke.mjs $(QEMU)

.PHONY: test-irc
test-irc:
	@scratch=$$(mktemp -d) || exit 1; trap 'rm -r "$$scratch"' EXIT; \
	    $(MAKE) cf-boot CF_NET=1 CF_SPLIT_SHELL=1 CF_WIDE=1 NE2K_BASE=0x300 NE2K_IRQ=9 DISK="$$scratch/disk.img" && \
	    $(NODE) tools/irc-test.mjs "$$scratch/disk.img" "$(QEMU)"

.PHONY: test-gopher
test-gopher:
	@scratch=$$(mktemp -d) || exit 1; trap 'rm -r "$$scratch"' EXIT; \
	    $(MAKE) cf-boot CF_NET=1 CF_SPLIT_SHELL=1 CF_WIDE=1 NE2K_BASE=0x300 DISK="$$scratch/disk.img" && \
	    $(NODE) tools/gopher-test.mjs "$$scratch/disk.img" "$(QEMU)"

.PHONY: test-gopherd test-fingerd
test-gopherd test-fingerd:
	@scratch=$$(mktemp -d) || exit 1; trap 'rm -r "$$scratch"' EXIT; \
	    $(MAKE) cf-boot CF_NET=1 CF_SPLIT_SHELL=1 CF_WIDE=1 NE2K_BASE=0x300 DISK="$$scratch/disk.img" && \
	    $(NODE) tools/gopherd-test.mjs "$$scratch/disk.img" "$(QEMU)" $(if $(filter test-fingerd,$@),finger)

build/boot-test.img: src/boot-test.asm build/286BSD.COM
	$(NASM) -f bin -o $@ $<

build/boot-at-test.img: src/boot-test.asm build/286AT.COM
	$(NASM) -f bin '-DCOM_PAYLOAD="build/286AT.COM"' -o $@ $<

build/boot-at-1200.img: src/boot-test.asm build/286AT.COM
	$(NASM) -f bin -DFLOPPY_1200=1 '-DCOM_PAYLOAD="build/286AT.COM"' -o $@ $<

.PHONY: floppy-images run-floppy test-floppy-store
floppy-images: build/286AT120.IMG build/286AT144.IMG

build/286ATFD120.COM: FLOPPY_SECTORS_PER_TRACK = 15
build/286ATFD144.COM: FLOPPY_SECTORS_PER_TRACK = 18
build/286ATFD120.COM build/286ATFD144.COM: src/kernel.asm $(wildcard src/*.inc) build/shell-at.inc | build
	$(NASM) -DNO_NIC=1 -DFLOPPY_STORE=$(FLOPPY_SECTORS_PER_TRACK) '-DSHELL_INCLUDE="shell-at.inc"' -I src/ -I build/ -f bin -o $@ $<

build/floppy-tree.nsk: tools/mkbuilddisk.mjs tools/cf-layout.mjs src/abi.inc src/cf-boot-defs.inc $(wildcard ports/* manuals/* vendor/freebsd-2.2.8/bin/*/* vendor/freebsd-2.2.8/usr.bin/*/*) | build
	@scratch=$$(mktemp -d) || exit 1; trap 'rm -r "$$scratch"' EXIT; \
	    $(NODE) tools/mkbuilddisk.mjs --tree "$$scratch/tree.nsk" && mv "$$scratch/tree.nsk" $@

build/286AT120.IMG: src/boot-test.asm src/abi.inc src/floppy-defs.inc build/286ATFD120.COM build/floppy-tree.nsk
	$(NASM) -I src/ -f bin -DFLOPPY_STORE=1 -DFLOPPY_1200=1 '-DFLOPPY_SOURCE="build/floppy-tree.nsk"' '-DCOM_PAYLOAD="build/286ATFD120.COM"' -o $@ $<

build/286AT144.IMG: src/boot-test.asm src/abi.inc src/floppy-defs.inc build/286ATFD144.COM build/floppy-tree.nsk
	$(NASM) -I src/ -f bin -DFLOPPY_STORE=1 '-DFLOPPY_SOURCE="build/floppy-tree.nsk"' '-DCOM_PAYLOAD="build/286ATFD144.COM"' -o $@ $<

test-floppy-store: floppy-images
	$(NODE) tools/floppy-store-test.mjs "$(QEMU)" build/286AT120.IMG build/286AT144.IMG

run-floppy: $(FLOPPY_IMG)
	$(QEMU) -machine isapc -cpu 486 -m 1M -boot a -no-reboot -monitor none \
	    -drive 'file=$(FLOPPY_IMG),if=floppy,format=raw' -serial stdio

run: all
	$(QEMU) $(QEMU_AT) $(QEMU_NET) $(QEMU_DISK) -drive file=build/boot-test.img,if=floppy,format=raw,readonly=on -serial stdio

freedos-image: build/286BSD.COM
	@test -n "$(FREEDOS_IMG)" || { echo "Set FREEDOS_IMG to a bootable FreeDOS floppy image."; exit 1; }
	cp "$(FREEDOS_IMG)" build/freedos-run.img
	mcopy -o -i build/freedos-run.img build/286BSD.COM ::286BSD.COM

run-freedos: freedos-image
	$(QEMU) $(QEMU_AT) $(QEMU_NET) $(QEMU_DISK) -drive file=build/freedos-run.img,if=floppy,format=raw -serial stdio

run-286: build/286BSD.COM
	$(DOSBOX) -defaultconf -set 'cputype=286' -set 'core=normal' -set 'cycles=fixed 3500' -c 'mount c build' -c 'c:' -c '286BSD.COM'

source-disk: all
	$(NODE) tools/mkbuilddisk.mjs "$(or $(DISK),build/source-disk.img)"

source-file: all
	$(NODE) tools/mkbuilddisk.mjs --companion "$(SOURCE_FILE)"

source-file-at: build/286AT.COM
	$(NODE) tools/mkbuilddisk.mjs --companion "$(AT_SOURCE_FILE)" build/286AT.COM build/kernel-at.lst

source-tree: | build
	$(NODE) tools/mkbuilddisk.mjs --tree "$(TREE_FILE)"

source-tree-compact: | build
	$(NODE) tools/mkbuilddisk.mjs --tree-compact "$(MINI_TREE_FILE)"

test-deep: all
	$(NODE) tools/deep.mjs $(QEMU) $(NASM)

test: all
	$(NODE) tools/smoke.mjs $(QEMU)

test-console: all build/boot-at-test.img
	$(NODE) tools/console.mjs $(QEMU)
	$(NODE) tools/console.mjs $(QEMU) virtual

test-build: all
	BSD286_TEST_BUILD=1 $(NODE) tools/smoke.mjs $(QEMU)
	$(NASM) -f bin '-DCOM_PAYLOAD="build/guest-kernel.com"' -o build/guest-kernel.img src/boot-test.asm
	$(NODE) tools/smoke.mjs $(QEMU) build/guest-kernel.img

test-guest-freedos: test-build freedos-test-image
	cp build/freedos-test.img build/guest-freedos.img
	mcopy -o -i build/guest-freedos.img build/guest-kernel.com ::286BSD.COM
	$(NODE) tools/smoke.mjs $(QEMU) build/guest-freedos.img

freedos-test-image: build/286BSD.COM
	@test -n "$(FREEDOS_IMG)" || { echo "Set FREEDOS_IMG to the FreeDOS 1.4 x86BOOT.img."; exit 1; }
	cp "$(FREEDOS_IMG)" build/freedos-test.img
	printf '%s\r\n' 'SHELL=\FREEDOS\BIN\COMMAND.COM \FREEDOS\BIN /E:2048 /P=\FDAUTO.BAT' >build/FDCONFIG.SYS
	printf '%s\r\n' '@echo off' 'A:\286BSD.COM' >build/FDAUTO.BAT
	mcopy -o -i build/freedos-test.img build/FDCONFIG.SYS build/FDAUTO.BAT build/286BSD.COM ::

test-freedos: freedos-test-image
	$(NODE) tools/smoke.mjs $(QEMU) build/freedos-test.img

test-freedos-source: freedos-test-image
	@scratch=$$(mktemp -d); trap 'rm -r "$$scratch"' EXIT; \
	    $(NODE) tools/mkbuilddisk.mjs --companion "$$scratch/286SRC.NSK" && \
	    $(NODE) tools/mkbuilddisk.mjs --tree "$$scratch/286TREE.NSK" && \
	    cp build/freedos-test.img "$$scratch/dos.img" && \
	    mcopy -o -i "$$scratch/dos.img" "$$scratch/286SRC.NSK" "$$scratch/286TREE.NSK" :: && \
	    BSD286_DOS_SOURCE=1 $(NODE) tools/smoke.mjs $(QEMU) "$$scratch/dos.img"

test-286: build/286BSD.COM
	rm -f build/286-serial.log
	SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy $(DOSBOX) -defaultconf -nogui -nomenu -fastlaunch -set 'cputype=286' -set 'core=normal' -set 'sbtype=none' -set 'mididevice=none' -set 'serial1=file file:build/286-serial.log' -c 'mount c build' -c 'c:' -c '286BSD.COM' -time-limit 3 >build/dosbox.log 2>&1
	@grep -q 'at286%' build/286-serial.log
	@cat build/286-serial.log

test-freedos-286: freedos-test-image
	rm -f build/freedos-286-serial.log
	SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy $(DOSBOX) -defaultconf -nogui -nomenu -fastlaunch -set 'cputype=286' -set 'core=normal' -set 'cycles=fixed $(DOSBOX_BOOT_CYCLES)' -set 'sbtype=none' -set 'mididevice=none' -set 'serial1=file file:build/freedos-286-serial.log' -c 'imgmount a build/freedos-test.img -t floppy' -c 'boot -l a' -time-limit $(DOSBOX_BOOT_SECONDS) >build/freedos-286-dosbox.log 2>&1
	@grep -q 'at286%' build/freedos-286-serial.log
	@cat build/freedos-286-serial.log

test-freedos-286-build: freedos-test-image build/286AT.COM build/shell-at-test.inc
	@scratch=$$(mktemp -d) || exit 1; trap 'rm -r "$$scratch"' EXIT; \
	    $(NODE) tools/mkbuilddisk.mjs --companion "$$scratch/286SRC.NSK" build/286AT.COM build/kernel-at.lst && \
	    $(NODE) tools/mkbuilddisk.mjs --tree "$$scratch/286TREE.NSK" && \
	    $(NASM) -DNO_NIC=1 '-DSHELL_INCLUDE="shell-at-test.inc"' -I src/ -I build/ -f bin -o "$$scratch/test.com" src/kernel.asm && \
	    cp build/freedos-test.img "$$scratch/dos.img" && \
	    mcopy -o -i "$$scratch/dos.img" "$$scratch/test.com" ::286BSD.COM && \
	    mcopy -o -i "$$scratch/dos.img" "$$scratch/286SRC.NSK" "$$scratch/286TREE.NSK" :: && \
	    rm -f build/freedos-286-build-serial.log && \
	    SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy $(DOSBOX) -defaultconf -nogui -nomenu -fastlaunch \
	      -set 'cputype=286' -set 'core=normal' -set 'cycles=fixed $(DOSBOX_BOOT_CYCLES)' \
	      -set 'sbtype=none' -set 'mididevice=none' -set 'serial1=file file:build/freedos-286-build-serial.log' \
	      -c "imgmount a \"$$scratch/dos.img\" -t floppy" -c 'boot -l a' \
	      -time-limit $(DOSBOX_BUILD_SECONDS) >build/freedos-286-build-dosbox.log 2>&1 && \
	    $(NODE) tools/check-286-rebuild.mjs build/freedos-286-build-serial.log build/286AT.COM

import-base:
	$(NODE) tools/import-base.mjs "$(FREEBSD_SRC)" src/base.inc
	$(NODE) tools/import-historical.mjs "$(FREEBSD_SRC)"
