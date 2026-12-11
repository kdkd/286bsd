KERN=/usr/src/sys/kern
OBJ=/spool
FLAGS=-I $(KERN) -b
SYMS=$(KERN)/assemble-compiler-symbols.s

native-link-cc:
	cc -o /spool/symdefs /usr/src/ports/extra/symdefs.c
	as -O $(FLAGS) -o $(OBJ)/resident.sym $(SYMS)
	as -O -DCC_LINK_RUNTIME=1 $(FLAGS) -o $(OBJ)/runtime.sym $(SYMS)
	/spool/symdefs $(OBJ)/resident.sym $(OBJ)/runtime.sym > $(OBJ)/cc-link.inc
	as -O -DCC_LINK_COMPILER=1 $(FLAGS) -o $(OBJ)/cc-layout.sym $(SYMS)
	/spool/symdefs $(OBJ)/cc-layout.sym > $(OBJ)/cc-library-link.inc
	rm $(OBJ)/cc-layout.sym
	as -O -DCC_LINK_LIBRARY=1 $(FLAGS) -o $(OBJ)/cc-library.sym $(SYMS)
	/spool/symdefs $(OBJ)/resident.sym $(OBJ)/runtime.sym $(OBJ)/cc-library.sym > $(OBJ)/cc-link.inc
	rm $(OBJ)/resident.sym $(OBJ)/runtime.sym $(OBJ)/cc-library.sym
	as -O -DCC_LIBRARY_FROM_GUEST=1 $(FLAGS) -o $(OBJ)/cc-lib.ovl $(KERN)/assemble-cc-library.s
	as -O -DCC_FROM_GUEST=1 -DRESIDENT_SYMBOLS=1 $(FLAGS) -o $(OBJ)/cc.sym $(KERN)/assemble-cc.s
	/spool/symdefs -x $(OBJ)/cc.sym > $(OBJ)/cc.ovl
