KERN=/usr/src/sys/kern
ASM=as -O -I $(KERN) -b

native-filters:
	$(ASM) -o /spool/filters.ovl $(KERN)/assemble-filters.s
