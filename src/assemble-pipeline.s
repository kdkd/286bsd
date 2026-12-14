%include "assemble-shell.inc"
%ifdef NATIVE_SHELL_NET
%include "net/shell-pipeline-imports.inc"
%else
%include "shell-pipeline-imports.inc"
%endif
org shell_overlay_base
%include "path.inc"
%include "shell-group-defs.inc"
%include "shell-basic.inc"
%include "file-shell-commands.inc"
%include "pipeline-overlay.inc"

%ifdef RESIDENT_SYMBOLS
%define RESIDENT_EXPORTS "resident-pipeline-symbols.inc"
%include "resident-symbol-table.inc"
%endif
