%include "assemble-shell.inc"
%include "cc-layout.inc"
%ifdef CC_LIBRARY_FROM_GUEST
%include "/spool/cc-library-link.inc"
%else
%include "shell-cc-library-imports.inc"
%endif
cc_library_base equ CF_CC_LIBRARY_ADDR
org cc_library_base
%include "cc-library.inc"
