%define OPT_INDEX 0
%define OPT_ERROR 2
%define OPT_OPTION 4
%define OPT_ARGUMENT 6
%define OPT_RESET 8
%define OPT_SCAN 10
%define OPT_BYTES 12

cc_getopt_global:
    cmp word [si], 'op'
    jne .missing
    cmp byte [si+2], 't'
    jne .missing
    call cc_load_library
    jc .missing
    jmp cc_getopt_find_global
.missing:
    stc
    ret

; Keep the linker's library code in the idle half of the root read buffer.
cc_load_library:
    cmp word [U(cc_getopt_vars)], 0
    jne .ready
    pusha
    mov bx, CF_CC_LIBRARY_OVERLAY
    sys SYS_SHELL_OVERLAY
    test ax, ax
    popa
    js .error
    dec word [U(cc_getopt_vars)]
.ready:
    clc
    ret
.error:
    stc
    ret

; Check whether a resolved global address names the library's optarg.
cc_getopt_pointer:
    mov dx, [U(cc_getopt_vars)]
    add dx, OPT_ARGUMENT
    cmp ax, dx
    ret

cc_getopt_vars dw 0
cc_getopt_entry dw 0
