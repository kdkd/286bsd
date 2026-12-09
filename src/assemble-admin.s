%include "assemble-shell.inc"
%ifdef NATIVE_SHELL_NET
%include "shell-admin-net-imports.inc"
%else
%include "shell-admin-imports.inc"
%endif
org shell_overlay_base
%include "path.inc"
%include "system-entry.inc"
%include "storage-user.inc"
%include "net-command-tools.inc"
%include "admin-overlay.inc"
