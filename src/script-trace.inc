; Trace each evaluated command on stderr before running it.
script_trace_command:
    pusha
    mov al, [U(script_active)]
    test [U(script_trace_on)], al
    jz .restored
    mov dx, U(script_trace_prefix)
    mov cx, 2
    call .write
    mov dx, si
    xor bx, bx
.count:
    cmp byte [si+bx], 0
    je .command
    inc bx
    jmp .count
.command:
    mov cx, bx
    call .write
    mov dx, U(newline)
    mov cx, 2
    call .write
.restored:
    popa
.done:
    ret
.write:
    mov bx, 2
    sys SYS_FD_WRITE
    test ax, ax
    js .done
    add dx, ax
    sub cx, ax
    jz .done
    sys SYS_YIELD
    jmp .write

script_trace_on db 0
script_trace_prefix db "+ "
