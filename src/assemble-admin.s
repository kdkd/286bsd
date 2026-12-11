%include "assemble-shell.inc"
%ifdef NATIVE_SHELL_NET
%include "shell-admin-net-imports.inc"
%else
%include "shell-admin-imports.inc"
%endif
org shell_overlay_base
%include "path.inc"
%include "source-mount.inc"
%include "system-entry.inc"
%include "storage-user.inc"
%include "net-command-tools.inc"
%include "make-options.inc"
%include "file-shell-commands.inc"
%include "admin-overlay.inc"

%ifdef RESIDENT_SYMBOLS
%define RESIDENT_EXPORTS "resident-admin-symbols.inc"
%include "resident-symbol-table.inc"
%endif
