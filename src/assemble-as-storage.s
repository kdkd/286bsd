bits 16
cpu 286
%define CF_ROOT 1
%define CF_SPLIT_SHELL 1
%define NO_NIC 1
%include "abi.inc"
%include "user-asm.inc"
%define U(x) (x)
%macro say 1
    mov si, U(%1)
    call print
%endmacro

%include "/usr/src/sys/kern/shell-as-storage-imports.inc"
as_storage_base equ CF_AS_STORAGE_ADDR
org as_storage_base
%include "as-storage.inc"
%include "as-symbol-storage.inc"
%include "as-relax.inc"
