%include "assemble-shell.inc"
%include "shell-pager-imports.inc"
org shell_overlay_base
%include "path.inc"
%include "shell-basic.inc"
%include "pager-overlay.inc"

%ifdef RESIDENT_SYMBOLS
%define RESIDENT_EXPORTS "resident-pager-symbols.inc"
%include "resident-symbol-table.inc"
%endif
