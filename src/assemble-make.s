%include "assemble-shell.inc"
%include "/usr/src/sys/kern/shell-make-imports.inc"
org shell_overlay_base
%include "make-recipe.inc"
%include "make-substitute.inc"
%include "make-normalize.inc"

%ifdef RESIDENT_SYMBOLS
%define RESIDENT_EXPORTS "resident-make-symbols.inc"
%include "resident-symbol-table.inc"
%endif
