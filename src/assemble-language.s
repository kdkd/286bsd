%include "assemble-shell.inc"
%ifdef NATIVE_SHELL_NET
%include "net/shell-language-imports.inc"
%else
%include "shell-language-imports.inc"
%endif
org shell_overlay_base
%include "path.inc"
%include "file-shell-commands.inc"
%include "make-options.inc"
%include "shell-basic.inc"
%include "source-mount.inc"
%include "language-overlay.inc"

%ifdef RESIDENT_SYMBOLS
%define RESIDENT_EXPORTS "resident-language-symbols.inc"
%include "resident-symbol-table.inc"
%endif
