KERN=/usr/src/sys/kern
FLAGS=-I $(KERN) -b
SYMS=$(KERN)/assemble-compiler-symbols.s

native-link-cc:
	cc -o /spool/symdefs /usr/src/ports/extra/symdefs.c
	as -O $(FLAGS) -o /spool/resident.sym $(SYMS)
	as -O -DCC_LINK_RUNTIME=1 $(FLAGS) -o /spool/runtime.sym $(SYMS)
	as -O -DCC_LINK_LIBRARY=1 $(FLAGS) -o /spool/cc-library.sym $(SYMS)
	/spool/symdefs /spool/resident.sym /spool/runtime.sym /spool/cc-library.sym > /spool/cc-link.inc
	as -O -DCC_FROM_GUEST=1 $(FLAGS) -o /spool/cc.ovl $(KERN)/assemble-cc.s
