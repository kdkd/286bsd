%include "assemble-shell.inc"
%ifdef CC_FROM_GUEST
%include "/spool/cc-link.inc"
%else
%include "shell-compiler-imports.inc"
%endif
org shell_overlay_base
%define cmd_cc overlay_cc
%include "cc.inc"
