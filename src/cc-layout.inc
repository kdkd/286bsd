; Packed lookup entries and the worker's getopt state are shared by cc.
%macro cc_table_entry 2
    db %1,0
    dw %2
%endmacro

%define OPT_INDEX 0
%define OPT_ERROR 2
%define OPT_OPTION 4
%define OPT_ARGUMENT 6
%define OPT_RESET 8
%define OPT_SCAN 10
%define OPT_BYTES 12
