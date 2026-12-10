; Trace each evaluated command on stderr before running it.
script_trace_command:
    pusha
    test byte [U(script_options)], SCRIPT_XTRACE
    jz .restored
    cmp byte [U(script_active)], 0
    jz .restored
    mov dx, U(script_trace_prefix)
    mov cx, 2
    call write_stderr_span
    mov dx, si
    xor bx, bx
.count:
    cmp byte [si+bx], 0
    je .command
    inc bx
    jmp .count
.command:
    mov cx, bx
    call write_stderr_span
    mov dx, U(newline)
    mov cx, 2
    call write_stderr_span
.restored:
    popa
    ret

write_stderr_span:
    cmp byte [U(stderr_to_null)], 0
    jne write_fd_span.done
    mov bx, 2
write_fd_span:
.next:
    sys SYS_FD_WRITE
    test ax, ax
    js .done
    add dx, ax
    sub cx, ax
    jz .done
    sys SYS_YIELD
    jmp .next
.done:
    ret

script_trace_prefix db "+ "
