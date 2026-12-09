KERN=/usr/src/sys/kern
FLAGS=-I $(KERN) -b
SYMS=$(KERN)/assemble-compiler-symbols.s

native-link-cc:
	cc -o /spool/symdefs /usr/src/ports/extra/symdefs.c
	as -O $(FLAGS) -o /spool/resident.sym $(SYMS)
	as -O -DCC_LINK_RUNTIME=1 $(FLAGS) -o /spool/runtime.sym $(SYMS)
	/spool/symdefs /spool/resident.sym /spool/runtime.sym > /spool/cc-link.inc
	as -O -DCC_LINK_COMPILER=1 -DCC_FROM_GUEST=1 -DCC_LAYOUT_ONLY=1 $(FLAGS) -o /spool/cc-layout.sym $(SYMS)
	/spool/symdefs /spool/cc-layout.sym > /spool/cc-library-link.inc
	as -O -DCC_LINK_LIBRARY=1 -DCC_LIBRARY_FROM_GUEST=1 $(FLAGS) -o /spool/cc-library.sym $(SYMS)
	/spool/symdefs /spool/resident.sym /spool/runtime.sym /spool/cc-library.sym > /spool/cc-link.inc
	as -O -DCC_LIBRARY_FROM_GUEST=1 $(FLAGS) -o /spool/cc-lib.ovl $(KERN)/assemble-cc-library.s
	as -O -DCC_FROM_GUEST=1 -DRESIDENT_SYMBOLS=1 $(FLAGS) -o /spool/cc.sym $(KERN)/assemble-cc.s
	/spool/symdefs -x /spool/cc.sym > /spool/cc.ovl
