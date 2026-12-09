%include "assemble-shell.inc"
%ifdef NATIVE_SHELL_NET
%include "net/shell-filters-imports.inc"
%else
%include "shell-filters-imports.inc"
%endif
org shell_overlay_base
%include "path.inc"
%include "disk-commands.inc"
%include "filters-overlay.inc"

%ifdef RESIDENT_SYMBOLS
%define RESIDENT_EXPORTS "resident-filters-symbols.inc"
%include "resident-symbol-table.inc"
%endif
