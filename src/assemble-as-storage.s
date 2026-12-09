%include "assemble-shell.inc"
%include "/usr/src/sys/kern/shell-as-storage-imports.inc"
as_storage_base equ CF_AS_STORAGE_ADDR
org as_storage_base
%include "as-storage.inc"
%include "as-symbol-storage.inc"
%include "as-relax.inc"
