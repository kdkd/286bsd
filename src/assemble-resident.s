bits 16
cpu 286
%define CF_ROOT 1
%define CF_SPLIT_SHELL 1
%define NO_NIC 1
%define NATIVE_RESIDENT 1
%include "abi.inc"
%ifdef RESIDENT_FROM_GUEST
%include "shell-resident-layout-imports.inc"
%include "/spool/resident-link.inc"
%else
%include "shell-resident-imports.inc"
%endif
org 0
%include "path.inc"
%include "user.inc"
rootfs_data
