%define CF_ROOT 1
%define CF_SPLIT_SHELL 1
%define SHELL_INCLUDE "/usr/src/sys/kern/shell-cf-split.inc"
%define CLOCK_INCLUDE "/usr/src/sys/i286/clock.s"
%ifdef REBUILT_NET_ADMIN
%include "/spool/admin-net.inc"
%endif
%include "kernel.asm"
