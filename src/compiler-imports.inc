; The stock image carries the same compiler interface as the native link.
%macro compiler_import 2
    db 4, "compiler_", %1, 0
    dw %2
%endmacro
%include "compiler-resident-symbols.inc"
%include "compiler-runtime-symbols.inc"
%include "compiler-library-symbols.inc"
%unmacro compiler_import 2
