%ifdef CC_LINK_RUNTIME
%include "assemble-runtime.s"
%define CC_SYMBOLS "compiler-runtime-symbols.inc"
%elifdef CC_LINK_LIBRARY
%include "assemble-cc-library.s"
%define CC_SYMBOLS "compiler-library-symbols.inc"
%elifdef CC_LINK_COMPILER
%include "assemble-cc.s"
%define CC_SYMBOLS "cc-library-imports.inc"
%else
%include "assemble-resident.s"
shell_cc_workspace
%define CC_SYMBOLS "compiler-resident-symbols.inc"
%endif

; Each record is a NUL-terminated name and a little-endian word.
%macro compiler_import 2
    db %1, 0
    dw %2
%endmacro
%macro cc_library_import 2
    compiler_import %1, %2
%endmacro
compiler_symbol_table:
%include CC_SYMBOLS
    dw compiler_symbol_table-$$, 0x4d53
