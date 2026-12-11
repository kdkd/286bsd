%include "assemble-shell.inc"
%ifdef NATIVE_SHELL_NET
%include "net/shell-make-imports.inc"
%else
%include "shell-make-imports.inc"
%endif
org shell_overlay_base
%include "make-recipe.inc"
%include "make-substitute.inc"
%include "make-normalize.inc"
%include "make-options.inc"
%include "iostat.inc"

%ifdef RESIDENT_SYMBOLS
%define RESIDENT_EXPORTS "resident-make-symbols.inc"
%include "resident-symbol-table.inc"
%endif
