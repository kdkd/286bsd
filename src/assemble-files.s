%include "assemble-shell.inc"
%include "shell-files-imports.inc"
org shell_overlay_base
%include "files-overlay.inc"

%ifdef RESIDENT_SYMBOLS
%define RESIDENT_EXPORTS "resident-files-symbols.inc"
%include "resident-symbol-table.inc"
%endif
