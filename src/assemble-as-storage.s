%include "assemble-shell.inc"
%ifdef NATIVE_SHELL_NET
%include "net/shell-as-storage-imports.inc"
%else
%include "/usr/src/sys/kern/shell-as-storage-imports.inc"
%endif
as_storage_base equ CF_AS_STORAGE_ADDR
org as_storage_base
%include "as-storage.inc"
%include "as-symbol-storage.inc"
%include "as-relax.inc"
