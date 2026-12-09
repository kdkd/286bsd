%define CF_ROOT 1
%define CF_SPLIT_SHELL 1
%ifdef REBUILT_SHELL
%define SHELL_INCLUDE "/spool/net-obj/linked-shell.inc"
%define REBUILT_NET_STORE 1
%define RELOCATE_RESIDENT 1
%include "/spool/net-obj/kernel-relocs.inc"
%else
%define SHELL_INCLUDE "/usr/src/sys/kern/shell-cf-split.inc"
%endif
%define CLOCK_INCLUDE "/usr/src/sys/i286/clock.s"
%ifdef REBUILT_NET_ADMIN
%include "/spool/admin-net.inc"
%endif
%include "kernel.asm"
