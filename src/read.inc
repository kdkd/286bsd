overlay_read:
    mov word [U(read_prompt)], 0
.option:
    cmp word [si], '-r'
    je .raw
    cmp word [si], '-p'
    jne .name
    cmp byte [si+2], ' '
    ja .usage
    add si, 2
    call skip_spaces
    call shell_path_word
    jc .usage
    mov [U(read_prompt)], dx
    jmp .option
.raw:
    cmp byte [si+2], ' '
    ja .usage
    add si, 2
    call skip_spaces
    jmp .option
.name:
    call shell_name
    jc .usage
    call skip_spaces
    jnz .usage
    call shell_system_var
    jnc shell_readonly_var
    mov byte [U(read_overflow)], 0
    mov di, U(var_value)
    mov si, [U(input_disk_path)]
    test si, si
    jnz .open_disk
    cmp byte [U(pipe_input_active)], 0
    jne .buffered
    jmp read_terminal
.open_disk:
    push di
    call resolve_path
    jc .disk_error
    call stream_open
    jc .disk_error
    pop di
.read_disk:
    push di
    call [U(stream_read)]
    pop di
    jc file_error
    test cx, cx
    jz read_eof
    call read_chunk
    jnc .read_disk
    jmp read_complete
.disk_error:
    pop di
    jmp file_error
.buffered:
    mov si, U(pipe_input)
    mov cx, [U(pipe_length)]
    call read_chunk
    jc read_complete
    jmp read_eof
.usage:
    say read_usage
    mov ax, 2
    ret

read_chunk:
    jcxz .empty
.byte:
    lodsb
    cmp al, 10
    je .newline
    test al, al
    jz .next
    call read_save_byte
.next:
    loop .byte
.empty:
    clc
    ret
.newline:
    stc
    ret

read_terminal:
    mov si, [U(read_prompt)]
    test si, si
    jz .key
    mov dx, si
    xor cx, cx
.length:
    lodsb
    test al, al
    jz .prompt
    inc cx
    jmp .length
.prompt:
    call write_stderr_span
.key:
    sys SYS_READ
    test al, al
    jnz .received
    sys SYS_YIELD
    jmp .key
.received:
    cmp al, 10
    jne .fresh
    cmp byte [U(after_cr)], 0
    je .entered
    mov byte [U(after_cr)], 0
    jmp .key
.fresh:
    mov byte [U(after_cr)], 0
    cmp al, 13
    je .cr
    cmp al, 4
    je read_eof
    cmp al, 3
    je .interrupt
    cmp al, 8
    je .backspace
    cmp al, 127
    je .backspace
    cmp al, 9
    je .text
    cmp al, ' '
    jb .key
.text:
    call read_save_byte
    jc .key
    mov [U(one_char)], al
    mov dx, U(one_char)
    mov cx, 1
    call write_stderr_span
    jmp .key
.backspace:
    cmp di, U(var_value)
    je .key
    dec di
    mov dx, U(read_erase)
    mov cx, 3
    call write_stderr_span
    jmp .key
.cr:
    mov byte [U(after_cr)], 1
.entered:
    mov dx, U(newline)
    mov cx, 2
    call write_stderr_span
    jmp read_complete
.interrupt:
    mov dx, U(edit_interrupt)
    mov cx, 2
    call write_stderr_span
    mov dx, U(newline)
    mov cx, 2
    call write_stderr_span
    mov ax, 130
    ret

read_save_byte:
    cmp di, U(var_value)+LINE_MAX
    jae .full
    stosb
    clc
    ret
.full:
    mov byte [U(read_overflow)], 1
    stc
    ret

read_eof:
    mov ax, 1
    jmp read_commit
read_complete:
    xor ax, ax
read_commit:
    cmp byte [U(read_overflow)], 0
    jne .full
    push ax
.trim:
    cmp di, U(var_value)
    je .terminate
    mov al, [di-1]
    cmp al, 9
    je .trim_byte
    cmp al, 13
    je .trim_byte
    cmp al, ' '
    jne .terminate
.trim_byte:
    dec di
    jmp .trim
.terminate:
    mov byte [di], 0
    mov si, U(var_value)
    call skip_spaces
    mov di, U(var_value)
    call copy_string
    mov byte [U(var_export)], 0
    call shell_store_var
    pop dx
    or ax, dx
    ret
.full:
    say read_too_long
    mov ax, 1
    ret

read_prompt dw 0
read_overflow db 0
read_erase db 8,' ',8
read_usage db "usage: read [-r] [-p PROMPT] NAME",13,10,0
read_too_long db "read: line too long",13,10,0
