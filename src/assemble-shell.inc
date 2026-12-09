bits 16
cpu 286
%define CF_ROOT 1
%define CF_SPLIT_SHELL 1
%ifndef NATIVE_SHELL_NET
%define NO_NIC 1
%endif
%include "abi.inc"
%include "user-asm.inc"
%define U(x) (x)
%macro say 1
    mov si, U(%1)
    call print
%endmacro
