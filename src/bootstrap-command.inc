cmd_bootstrap_argument:
    call skip_spaces
    mov al, [si]
    sub al, '0'
    cmp al, 9
    ja .source
    call asm_number
    jc .usage
    cmp ax, 1024
    jb .usage
    mov dx, ax
    call asm_end_line
    jc .usage
    mov bx, dx
    xor cx, cx
    jmp boot_run
.source:
    call assemble_clock
    jc .failure
    mov cx, [U(asm_cursor)]
    sub cx, U(asm_output)
    mov dx, U(asm_output)
    xor bx, bx
    jmp boot_run
.usage:
    say bootstrap_usage
.failure:
    mov ax, 1
    ret
cmd_bootstrap:
    xor bx, bx
    xor cx, cx
boot_run:
    sys SYS_BOOT_ASSEMBLE
    cmp ax, -2
    je .disk
    cmp ax, -1
    je .error
    push ax
    say bootstrap_done
    pop ax
    call print_number
    say bootstrap_bytes
    jmp ok
.disk:
    say bootstrap_disk
    mov ax, 1
    ret
.error:
    say bootstrap_error
    mov ax, 1
    ret

bootstrap_usage db "usage: make bootstrap [PIT-DIVISOR | CLOCK-SOURCE]",13,10,0
bootstrap_done db "Assembled /usr/obj/FULL286.COM from lowered source: ",0
bootstrap_bytes db " bytes",13,10,0
bootstrap_disk db "bootstrap: needs extended memory and a source disk or 286SRC.NSK",13,10,0
bootstrap_error db "bootstrap: invalid or unreadable lowered source",13,10,0
