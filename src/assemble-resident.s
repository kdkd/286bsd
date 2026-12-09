bits 16
cpu 286
%define CF_ROOT 1
%define CF_SPLIT_SHELL 1
%define NO_NIC 1
%define NATIVE_RESIDENT 1
%include "abi.inc"
%include "shell-resident-imports.inc"
org 0
%include "path.inc"
%include "user.inc"
rootfs_data
