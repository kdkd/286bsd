overlay_exec:
    call skip_spaces
    cmp byte [si], 0
    je ok
    xor ax, ax
    lodsb
    sub al, '3'
    cmp al, VFS_FDS-1
    ja .usage
    add ax, 3
    mov bx, ax
    lodsb
    cmp al, '>'
    jne .usage
    cmp word [si], '&-'
    je .close
    cmp byte [si], '&'
    je .usage
    mov cx, O_WRONLY | O_CREAT | O_TRUNC
    cmp byte [si], '>'
    jne .open
    inc si
    mov cx, O_WRONLY | O_CREAT | O_APPEND
.open:
    call skip_spaces
    cmp byte [si], 0
    je .usage
    push bx
    push cx
    call shell_string_word
    pop cx
    pop bx
    jc .usage
    cmp byte [si], 0
    jne .usage
    mov si, dx
    call resolve_path
    jc .open_error
    mov dx, U(path_buf)
    sys SYS_FD_OPEN
    test ax, ax
    js .open_error
    jmp ok
.close:
    add si, 2
    call skip_spaces
    cmp byte [si], 0
    jne .usage
    sys SYS_FD_CLOSE
    jmp ok
.open_error:
    say exec_open_error
    mov ax, 1
    ret
.usage:
    say fd_exec_usage
    mov ax, 2
    ret

fd_exec_usage db "usage: exec N>FILE, N>>FILE or N>&- (N is 3 to 9)",13,10,0
exec_open_error db "exec: cannot open redirection",13,10,0
