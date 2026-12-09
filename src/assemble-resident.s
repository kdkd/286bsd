bits 16
cpu 286
%define CF_ROOT 1
%define CF_SPLIT_SHELL 1
%ifndef NATIVE_SHELL_NET
%define NO_NIC 1
%endif
%define NATIVE_RESIDENT 1
%include "abi.inc"
%ifdef RESIDENT_FROM_GUEST
%ifdef NATIVE_SHELL_NET
%include "net/shell-resident-layout-imports.inc"
%include "/spool/net-obj/resident-link.inc"
%else
%include "shell-resident-layout-imports.inc"
%include "/spool/resident-link.inc"
%endif
%else
%ifdef NATIVE_SHELL_NET
%include "net/shell-resident-imports.inc"
%else
%include "shell-resident-imports.inc"
%endif
%endif
org 0
%include "path.inc"
%include "user.inc"
rootfs_data

%ifdef NATIVE_SHELL_NET
%if NATIVE_SHELL_NET = 2
resident_image_end:
%include "net/resident-exports.inc"
    dw resident_image_end-$$, 0x4d53
%endif
%endif
