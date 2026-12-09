%include "assemble-shell.inc"
%include "shell-filters-imports.inc"
org shell_overlay_base
%include "path.inc"
%include "disk-commands.inc"
%include "filters-overlay.inc"

%ifdef RESIDENT_SYMBOLS
%define RESIDENT_EXPORTS "resident-filters-symbols.inc"
%include "resident-symbol-table.inc"
%endif
