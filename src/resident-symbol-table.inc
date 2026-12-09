%macro resident_symbol 2
    db %1, 0
    dw %2
%endmacro
resident_symbol_table:
%include RESIDENT_EXPORTS
    dw resident_symbol_table-$$, 0x4d53
%unmacro resident_symbol 2
