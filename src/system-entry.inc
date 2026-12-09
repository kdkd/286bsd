%macro system_path 1
%ifdef CF_COMMAND_OVERLAYS
    mov ax, %1
    call system_decode_path
    mov %1, ax
%endif
%endmacro

%macro system_kind 1
%ifdef CF_COMMAND_OVERLAYS
    mov dx, [%1]
    call system_decode_kind
%else
    mov dx, [%1+2]
%endif
%endmacro
