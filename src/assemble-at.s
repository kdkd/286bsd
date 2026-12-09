%define CF_ROOT 1
%define CF_SPLIT_SHELL 1
%define NO_NIC 1
%ifdef REBUILT_SHELL
%define SHELL_INCLUDE "/spool/linked-shell.inc"
%define REBUILT_STORE 1
%else
%define SHELL_INCLUDE "/usr/src/sys/kern/shell-at-cf-split.inc"
%endif
%define CLOCK_INCLUDE "/usr/src/sys/i286/clock.s"
%include "kernel.asm"
