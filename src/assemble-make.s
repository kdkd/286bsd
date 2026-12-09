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

%include "/usr/src/sys/kern/shell-make-imports.inc"
org shell_overlay_base
%include "make-recipe.inc"
%include "make-substitute.inc"
%include "make-normalize.inc"
