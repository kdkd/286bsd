; Packed lookup entries and the worker's getopt state are shared by cc.
%macro cc_table_entry 2
    db %1,0
    dw %2
%endmacro

%ifdef CF_COMMAND_OVERLAYS
; Argument types use low bits in source order, with a final 1 bit.
; N is an integer and P is a pointer. Bit 7 selects inline code.
%define CC_ARGS_NONE 1
%define CC_ARGS_N 0x02
%define CC_ARGS_P 0x03
%define CC_ARGS_NN 0x04
%define CC_ARGS_NP 0x06
%define CC_ARGS_PN 0x05
%define CC_ARGS_PP 0x07
%define CC_ARGS_NNN 0x08
%define CC_ARGS_NNP 0x0c
%define CC_ARGS_NPN 0x0a
%define CC_ARGS_NPP 0x0e
%define CC_ARGS_PNN 0x09
%define CC_ARGS_PPN 0x0b
%define CC_ARGS_NPNP 0x1a
%define CC_ARGS_NPNNN 0x22
%define CC_ARGS_NPNNPN 0x52
%define CC_ARGS_NPNNPP 0x72

%macro cc_inline_builtin 3
%1:
    call cc_fixed_arguments
    dw U(%2)
    db %3 | 0x80
%endmacro

%macro cc_native_builtin 3
%1:
    call cc_fixed_arguments
    dw WX(%2)
    db %3
%endmacro
%endif

%define OPT_INDEX 0
%define OPT_ERROR 2
%define OPT_OPTION 4
%define OPT_ARGUMENT 6
%define OPT_RESET 8
%define OPT_SCAN 10
%define OPT_BYTES 12
