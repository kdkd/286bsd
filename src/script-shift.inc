%include "script-store-args.inc"
script_arg_access shift_first_arg, shift_skip_args

overlay_shift:
    mov ax, 1
    cmp byte [si], 0
    je .count
    call shell_path_word
    jc .usage
    cmp byte [si], 0
    jne .usage
    mov si, dx
    call parse_line_count.number
    jc .usage
.count:
    test ax, ax
    jz ok
    cmp word [U(script_arg_bytes)], 0
    je .range
    cmp ax, [U(script_arg_count)]
    jae .range
    sub [U(script_arg_count)], ax
    push ax
    call shift_first_arg
    mov dx, si
    mov cx, 1
    call shift_skip_args
    mov bx, si
    pop cx
    call shift_skip_args
    mov di, si
    sub si, bx
    sub [U(script_arg_bytes)], si
    mov cx, bx
    sub cx, dx
    ; Keep $0 just before the retained words and free the space at the left.
    lea si, [bx-1]
    dec di
    std
    rep movsb
    cld
    jmp ok
.usage:
    say shift_usage
    mov ax, 2
    ret
.range:
    say shift_range
    mov ax, 1
    ret

shift_usage db "usage: shift [COUNT]",13,10,0
shift_range db "shift: too many arguments to remove",13,10,0
