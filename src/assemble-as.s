%include "assemble-shell.inc"
%ifdef NATIVE_SHELL_NET
%include "net/shell-assembler-imports.inc"
%else
%include "shell-assembler-imports.inc"
%endif
org shell_overlay_base
%include "assembler-overlay.inc"

%ifdef RESIDENT_SYMBOLS
%define RESIDENT_EXPORTS "resident-as-symbols.inc"
%include "resident-symbol-table.inc"
%endif
