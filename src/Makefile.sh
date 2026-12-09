KERN=/usr/src/sys/kern
ASM=as -O -I $(KERN) -b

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
