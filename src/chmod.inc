overlay_chmod:
    call shell_path_word
    jc .usage
    push si
    mov si, dx
    mov al, [si]
    cmp al, 'a'
    je .all
    cmp al, '0'
    jb .mode
    call parse_line_count.number
    jc .bad_mode
    mov bx, SPOOL_EXEC_ALLOW
    cmp ax, 755
    je .end_mode
    inc bx
    cmp ax, 644
    jne .bad_mode
    jmp short .end_mode
.all:
    inc si
.mode:
    mov bx, SPOOL_EXEC_ALLOW
    cmp word [si], '+x'
    je .symbolic_end
    inc bx
    cmp word [si], '-x'
    jne .bad_mode
.symbolic_end:
    add si, 2
.end_mode:
    cmp byte [si], 0
    jne .bad_mode
    pop si
    mov [U(chmod_setting)], bx
.path:
    call shell_path_word
    jc .usage
    push si
    mov si, dx
    call resolve_path
    jc .error
    mov dx, si
    mov al, [U(chmod_setting)]
    cbw
    xchg ax, bx
    mov cx, SPOOL_EXEC_MODE
    sys SYS_SPOOL_DIRECTORY
    test ax, ax
    jz .next
.error:
    mov si, U(chmod_error)
    call print_stderr
    mov byte [U(chmod_failed)], 1
.next:
    pop si
    cmp byte [si], 0
    jne .path
    xor ax, ax
    mov al, [U(chmod_failed)]
    ret
.bad_mode:
    pop si
.usage:
    mov si, U(chmod_usage)
    call print_stderr
    mov ax, 2
    ret

chmod_setting db 0
chmod_failed db 0
chmod_error db "chmod: cannot change execute permission",13,10,0
chmod_usage db "usage: chmod MODE FILE ...",13,10,0
