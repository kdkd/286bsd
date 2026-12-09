%include "assemble-shell.inc"
%include "cc-layout.inc"
%ifdef CC_LIBRARY_FROM_GUEST
%ifdef NATIVE_SHELL_NET
%include "/spool/net-obj/cc-library-link.inc"
%else
%include "/spool/cc-library-link.inc"
%endif
%else
%include "shell-cc-library-imports.inc"
%endif
cc_library_base equ CF_CC_LIBRARY_ADDR
org cc_library_base
%include "cc-library.inc"
