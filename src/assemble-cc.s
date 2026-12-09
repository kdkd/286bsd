%include "assemble-shell.inc"
%ifdef CC_FROM_GUEST
%ifdef NATIVE_SHELL_NET
%include "/spool/net-obj/cc-link.inc"
%else
%include "/spool/cc-link.inc"
%endif
%else
%include "shell-compiler-imports.inc"
%endif
%ifdef CC_LAYOUT_ONLY
; The library is at least 1 KiB past the compiler's limit. Using its
; base for all four targets keeps branches the same size in this pass.
%macro compiler_import 2
    %2 equ CF_CC_LIBRARY_ADDR
%endmacro
%include "compiler-library-symbols.inc"
%unmacro compiler_import 2
%endif
org shell_overlay_base
%define cmd_cc overlay_cc
%include "cc.inc"

%ifdef RESIDENT_SYMBOLS
%define RESIDENT_EXPORTS "resident-cc-symbols.inc"
%include "resident-symbol-table.inc"
%endif
