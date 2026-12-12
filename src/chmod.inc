overlay_chmod:
    cmp byte [si], 'a'
    jne .mode
    inc si
.mode:
    mov bx, SPOOL_EXEC_ALLOW
    cmp word [si], '+x'
    je .setting
    cmp word [si], '-x'
    jne .usage
    mov bx, SPOOL_EXEC_DENY
.setting:
    cmp byte [si+2], ' '
    ja .usage
    mov [U(chmod_setting)], bl
    mov byte [U(chmod_failed)], 0
    add si, 2
    call skip_spaces
.path:
    call shell_path_word
    jc .usage
    push si
    mov si, dx
    call resolve_path
    jc .error
    mov dx, si
    xor bx, bx
    mov bl, [U(chmod_setting)]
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
.usage:
    mov si, U(chmod_usage)
    call print_stderr
    mov ax, 2
    ret

chmod_setting db 0
chmod_failed db 0
chmod_error db "chmod: cannot change execute permission",13,10,0
chmod_usage db "usage: chmod [+x|-x|a+x|a-x] FILE ...",13,10,0
