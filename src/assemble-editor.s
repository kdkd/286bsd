%include "assemble-shell.inc"
%ifdef NATIVE_SHELL_NET
%include "net/shell-editor-imports.inc"
%else
%include "shell-editor-imports.inc"
%endif
org shell_overlay_base
%include "path.inc"
%include "editor-overlay.inc"

%ifdef RESIDENT_SYMBOLS
%define RESIDENT_EXPORTS "resident-editor-symbols.inc"
%include "resident-symbol-table.inc"
%endif
