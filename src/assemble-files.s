%include "assemble-shell.inc"
%ifdef NATIVE_SHELL_NET
%include "net/shell-files-imports.inc"
%else
%include "shell-files-imports.inc"
%endif
org shell_overlay_base
%include "files-overlay.inc"

%ifdef RESIDENT_SYMBOLS
%define RESIDENT_EXPORTS "resident-files-symbols.inc"
%include "resident-symbol-table.inc"
%endif
