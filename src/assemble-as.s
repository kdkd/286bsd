%include "assemble-shell.inc"
%include "/usr/src/sys/kern/shell-assembler-imports.inc"
org shell_overlay_base
%include "assembler-overlay.inc"

%ifdef RESIDENT_SYMBOLS
%define RESIDENT_EXPORTS "resident-as-symbols.inc"
%include "resident-symbol-table.inc"
%endif
