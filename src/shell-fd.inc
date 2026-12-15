overlay_exec:
    call skip_spaces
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
    xor cx, cx
    cmp byte [si], '>'
    jne .force
    inc si
    mov cl, REDIRECT_APPEND
    jmp .output
.force:
    cmp byte [si], '|'
    jne .output
    inc si
    mov cl, REDIRECT_FORCE
.output:
    mov ch, 0x80              ; CL carries redirect flags instead of VFS flags.
    jmp .open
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
    test ch, 0x80
    jz .resolve
    mov al, cl
    call open_redirect_file
    jmp .open_result
.stdin:
    ; Keep an inherited descriptor's offset, or pin the current pipe.
    mov si, [U(input_disk_path)]
    cmp si, U(descriptor_input_name)
    je .input_descriptor
    xor cx, cx
    mov dx, EXEC_INPUT_PIPE
    xor di, di
    cmp byte [U(pipe_input_active)], 0
    jne .input_buffer
    cmp si, U(pipe_disk_name)
    je .open_file
    test si, si
    jnz .resolve
    mov dx, U(exec_tty_path)
    jmp short .open_file
.input_buffer:
    mov di, U(pipe_input)
    mov si, [U(pipe_length)]
    jmp short .open_file
.resolve:
    call resolve_path
    jc .open_error
    mov dx, U(path_buf)
.open_file:
    sys SYS_FD_OPEN
.open_result:
    test ax, ax
    js .open_error
    xor ax, ax
    jmp wait_refresh
.descriptor:
    inc si
    call skip_spaces
    je .usage
    lodsb
    call skip_spaces
    jne .usage
    cmp al, '-'
    je .close
    xor ah, ah
    sub al, '0'
    jz .stdin
    cmp al, 9
    ja .usage
    cmp al, 1
    jne .source
    mov al, [U(stdout_descriptor)]
    test al, al
    jz .terminal
    shr al, REDIRECT_FD_SHIFT
.source:
    cmp al, 2
    je .stderr
    jmp short .duplicate
.input_descriptor:
    mov ax, [U(input_redirect_path)]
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

fd_exec_usage db "usage: exec N <FILE, <>FILE, >FILE, >>FILE, >|FILE, or N[<|>]&[M|-]",13,10,0
exec_open_error db "exec: cannot open redirection",13,10,0
exec_duplicate_error db "exec: bad file descriptor",13,10,0
exec_tty_path db "/dev/tty",0
