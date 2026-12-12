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
    cmp al, '<'
    je .input
    cmp al, '>'
    jne .usage
    cmp byte [si], '&'
    je .descriptor
    mov cx, O_WRONLY | O_CREAT | O_TRUNC
    cmp byte [si], '>'
    jne .open
    inc si
    mov cx, O_WRONLY | O_CREAT | O_APPEND
    jmp short .open
.input:
    cmp byte [si], '&'
    je .descriptor
    xor cx, cx                 ; O_RDONLY
    cmp byte [si], '>'
    jne .open
    inc si
    mov cx, O_RDWR | O_CREAT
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
.open_file:
    sys SYS_FD_OPEN
    test ax, ax
    js .open_error
    xor ax, ax
    jmp wait_refresh
.descriptor:
    inc si
    call skip_spaces
    cmp byte [si], 0
    je .usage
    lodsb
    call skip_spaces
    cmp byte [si], 0
    jne .usage
    cmp al, '-'
    je .close
    xor ah, ah
    sub al, '1'
    cmp al, 8
    ja .usage
    inc ax
    cmp al, 1
    jne .source
    mov al, [U(stdout_descriptor)]
    test al, al
    jz .terminal
    shr al, REDIRECT_FD_SHIFT
.source:
    cmp al, 2
    je .stderr
.duplicate:
    mov dx, bx
    mov bx, ax
    sys SYS_DUP2
    test ax, ax
    jns ok
    say exec_duplicate_error
    mov ax, 1
    ret
.stderr:
    cmp byte [U(stderr_to_null)], 0
    jne .quiet
    mov al, [U(stderr_descriptor)]
    test al, al
    jnz .duplicate
    jmp .terminal
.quiet:
    mov dx, U(null_path)
    jmp .device
.terminal:
    mov ax, [U(redirect_path)]
    or ax, [U(pipe_count)]
    jnz .usage
    mov dx, U(exec_tty_path)
.device:
    mov cx, O_WRONLY
    jmp .open_file
.close:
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

fd_exec_usage db "usage: exec N<FILE, N<>FILE, N>FILE, N>>FILE, N<&M, N>&M or N>&-",13,10,0
exec_open_error db "exec: cannot open redirection",13,10,0
exec_duplicate_error db "exec: bad file descriptor",13,10,0
exec_tty_path db "/dev/tty",0
