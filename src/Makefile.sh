KERN=/usr/src/sys/kern
ASM=as -O -I $(KERN) -b
AT_FLAGS=

native-filters:
	$(ASM) -o /spool/filters.ovl $(KERN)/assemble-filters.s
native-admin:
	$(ASM) -o /spool/admin.ovl $(KERN)/assemble-admin.s
native-admin-net:
	as -O -DNATIVE_SHELL_NET=1 -I $(KERN) -b -o /spool/admin-net.ovl $(KERN)/assemble-admin.s
native-language:
	$(ASM) -o /spool/language.ovl $(KERN)/assemble-language.s
native-pager:
	$(ASM) -o /spool/pager.ovl $(KERN)/assemble-pager.s

.PHONY: linked-store
linked-store:
	as -O -DSTORE_TAIL=1 -I $(KERN) -b -o /spool/store.bin $(KERN)/assemble-store.s
	cc -o /spool/cfpack /usr/src/ports/extra/cfpack.c
	/spool/cfpack < /spool/store.bin > /spool/store.pak

linked-shell-config: linked-store
	cc -o /spool/shellcfg /usr/src/ports/extra/shellcfg.c
	/spool/shellcfg $(KERN)/shell-at-cf-split.inc > /spool/linked-shell.inc

native-linked-kernel: linked-shell-config
	as -L -DREBUILT_SHELL=1 $(AT_FLAGS) -I $(KERN) -b -o /spool/linked-kernel.com $(KERN)/assemble-at.s
native-linked-kernel-vt: linked-shell-config
	as -L -DREBUILT_SHELL=1 -DCF_VT_SWAP=1 $(AT_FLAGS) -I $(KERN) -b -o /spool/linked-kernel.com $(KERN)/assemble-at.s
