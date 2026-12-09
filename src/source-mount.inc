%macro srcmount_code 0
cmd_srcmount:
    sys SYS_SRC_MOUNT
    cmp ax, -1
    je .missing
    push ax
    say src_mounted
    pop ax
    call print_number
    say src_entries
    jmp ok
.missing:
    say src_error
    mov ax, 1
    ret

src_mounted db "Mounted read-only /usr/src overlay, ",0
src_entries db " entries",13,10,0
src_error db "srcmount: no usable DOS source or marked disk",13,10,0
%endmacro
