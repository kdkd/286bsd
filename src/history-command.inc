overlay_history:
    mov bp, [U(history_used)]
    cmp byte [si], 0
    je .entry
    call asm_number
    jc .usage
    call asm_end_line
    jc .usage
    cmp ax, bp
    jae .entry
    mov bp, ax
.entry:
    test bp, bp
    jz ok
    mov ax, [U(history_total)]
    sub ax, bp
    inc ax
    call print_number
    call print_space
    mov ax, bp
    call history_entry
    call print
    say newline
    dec bp
    jmp .entry
.usage:
    say history_usage
    mov ax, 2
    ret

history_usage db "usage: history [COUNT]",13,10,0
