; Packed lookup entries and the worker's getopt state are shared by cc.
%macro cc_table_entry 2
    db %1,0
    dw %2
%endmacro

%ifdef CF_COMMAND_OVERLAYS
%define CC_GLOBAL_BYTE 0x80
%define CC_PRINTF_TARGET 0xffea
%define CC_FPRINTF_TARGET 0xffeb
%define CC_SNPRINTF_TARGET 0xffec
%define CC_FSEEK_TARGET 0xffed
%define CC_FTELL_TARGET 0xffee
%define CC_REWIND_TARGET 0xffef
%define CC_UNGETC_TARGET 0xfff0
%define CC_FEOF_TARGET 0xfff1
%define CC_FERROR_TARGET 0xfff2
%define CC_CLEARERR_TARGET 0xfff3
%define CC_FGETS_TARGET 0xfff4
%define CC_FREAD_TARGET 0xfff5
%define CC_FWRITE_TARGET 0xfff6
%define CC_FOPEN_TARGET 0xfff7
%define CC_FCLOSE_TARGET 0xfff8
%define CC_FGETC_TARGET 0xfff9
%define CC_FPUTC_TARGET 0xfffa
%define CC_FPUTS_TARGET 0xfffb
%define CC_MALLOC_TARGET 0xfffc
%define CC_FREE_TARGET 0xfffd
%define CC_CALLOC_TARGET 0xfffe
%define CC_REALLOC_TARGET 0xffff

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
%define CC_ARGS_PNP 0x0d
%define CC_ARGS_PNN 0x09
%define CC_ARGS_PPN 0x0b
%define CC_ARGS_NPNP 0x1a
%define CC_ARGS_PNNP 0x19
%define CC_ARGS_NPNNN 0x22
%define CC_ARGS_NPNNPN 0x52
%define CC_ARGS_NPNNPP 0x72

%macro cc_builtin_target 3
    cc_table_entry %1, %2
    db %3
%endmacro

%macro cc_builtin_inline 3
    cc_builtin_target %1, U(%2), %3 | 0x80
%endmacro

%endif

%macro cc_builtin_native 4
%ifdef CF_COMMAND_OVERLAYS
    cc_builtin_target %1, WX(%2), %3
%else
    cc_table_entry %1, U(%4)
%endif
%endmacro

%macro cc_builtin_special 2
    cc_table_entry %1, %2
%ifdef CF_COMMAND_OVERLAYS
    db 0
%endif
%endmacro

%define OPT_INDEX 0
%define OPT_ERROR 2
%define OPT_OPTION 4
%define OPT_ARGUMENT 6
%define OPT_RESET 8
%define OPT_SCAN 10
%define OPT_BYTES 12
%define CC_COMPOUND_TERM 0x80
%define CC_SHIFT_LEFT 0xe0     ; SHL AX
%define CC_SHIFT_RIGHT 0xf8    ; SAR AX
