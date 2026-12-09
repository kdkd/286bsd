%include "assemble-shell.inc"
%include "store-layout.inc"

; Preserve the installed catalog and clock source when replacing the runtime.
%ifndef STORE_TAIL
incbin "/usr/src/sys/kern/store-static.bin", 0, STORE_CATALOG_BYTES
%endif
%include "runtime.inc"
incbin "/usr/src/sys/kern/store-static.bin", STORE_CATALOG_BYTES, STORE_CLOCK_BYTES
lib_archive_data

%macro check_runtime_offset 2
    %if (%1) != %2
        %error Runtime layout differs from the installed image
    %endif
%endmacro
check_runtime_abi
