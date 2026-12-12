    ; Take the raw hardware words before using the emergency stack.
    pop dx
    pop ax
    pop cx
    mov sp, STACK_TOP
    push si
    push dx
    push ax
    push cx
    mov di, panic_fields_end
    mov bx, 4
.frame_word:
    pop ax
    mov cx, 4
    call boot_hex
    dec di
    dec bx
    jnz .frame_word
