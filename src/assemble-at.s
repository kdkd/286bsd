%define CF_ROOT 1
%define CF_SPLIT_SHELL 1
%define CF_VT_SWAP 1
%define NO_NIC 1
%define SHELL_INCLUDE "/dos/SHELLAT.INC"
%define CLOCK_INCLUDE "/usr/src/sys/i286/clock.s"
%include "/usr/src/sys/kern/kernel.asm"
