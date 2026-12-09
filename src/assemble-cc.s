%include "assemble-shell.inc"
%include "shell-compiler-imports.inc"
org shell_overlay_base
%define cmd_cc overlay_cc
%include "cc.inc"
