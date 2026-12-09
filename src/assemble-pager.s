%include "assemble-shell.inc"
%ifdef NATIVE_SHELL_NET
%include "net/shell-pager-imports.inc"
%else
%include "shell-pager-imports.inc"
%endif
org shell_overlay_base
%include "path.inc"
%include "shell-basic.inc"
%include "pager-overlay.inc"

%ifdef RESIDENT_SYMBOLS
%define RESIDENT_EXPORTS "resident-pager-symbols.inc"
%include "resident-symbol-table.inc"
%endif
