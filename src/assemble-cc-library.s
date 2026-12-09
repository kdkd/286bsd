%include "assemble-shell.inc"
%include "cc-layout.inc"
%include "shell-cc-library-imports.inc"
cc_library_base equ CF_CC_LIBRARY_ADDR
org cc_library_base
%include "cc-library.inc"
