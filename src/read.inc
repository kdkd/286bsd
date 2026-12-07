%define READ_TIMED 1
%define READ_TOO_LONG 2
%define READ_TICKS_PER_SECOND 100

overlay_read:
    mov word [U(read_prompt)], 0
    mov byte [U(read_flags)], 0
.option:
    cmp byte [si], '-'
    jne .name
    cmp byte [si+2], ' '
    ja .usage
    mov bl, [si+1]
    add si, 2
    call skip_spaces
    cmp bl, 'r'
    je .option
    cmp bl, 't'
    je .timeout
    cmp bl, 'p'
    jne .usage
    call shell_path_word
    jc .usage
    mov [U(read_prompt)], dx
    jmp .option
.timeout:
    call parse_line_count.number
    jc .usage
    test ax, ax
    jz .usage
    cmp ax, 32767/READ_TICKS_PER_SECOND
    ja .usage
    mov bx, READ_TICKS_PER_SECOND
    mul bx
    mov [U(read_timer)], ax
    or byte [U(read_flags)], READ_TIMED
    jmp .option
.name:
    mov [U(read_names)], si
.validate_name:
    call shell_name
    jc .usage
    cmp byte [si], ' '
    ja .usage
    push si
    call shell_system_var
    pop si
    jnc shell_readonly_var
    call skip_spaces
    jnz .validate_name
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
    jz .timer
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
.timer:
    test byte [U(read_flags)], READ_TIMED
    jz .key
    sys SYS_TICKS
    add [U(read_timer)], ax
.key:
    sys SYS_READ
    test al, al
    jnz .received
    test byte [U(read_flags)], READ_TIMED
    jz .yield
    sys SYS_TICKS
    sub ax, [U(read_timer)]
    jns .expired
.yield:
    sys SYS_YIELD
    jmp .key
.expired:
    cmp word [U(read_prompt)], 0
    je .timeout_status
    call read_echo_newline
.timeout_status:
    mov ax, 1
    ret
.received:
    cmp al, 10
    jne .fresh
    cmp byte [U(after_cr)], 0
    je .entered
    mov byte [U(after_cr)], 0
    jmp .key
.fresh:
    and byte [U(read_flags)], ~READ_TIMED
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
    call read_echo_newline
    jmp read_complete
.interrupt:
    mov dx, U(edit_interrupt)
    mov cx, 2
    call write_stderr_span
    call read_echo_newline
    mov ax, 130
    ret

read_echo_newline:
    mov dx, U(newline)
    mov cx, 2
    jmp write_stderr_span

read_save_byte:
    cmp di, U(var_value)+LINE_MAX
    jae .full
    stosb
    clc
    ret
.full:
    or byte [U(read_flags)], READ_TOO_LONG
    stc
    ret

read_eof:
    mov ax, 1
    jmp read_commit
read_complete:
    xor ax, ax
read_commit:
    test byte [U(read_flags)], READ_TOO_LONG
    jnz .full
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
    mov [U(read_fields)], si
.next_name:
    mov si, [U(read_names)]
    call shell_name
    call skip_spaces
    mov [U(read_names)], si
    mov si, [U(read_fields)]
    mov di, U(var_value)
    jz .last_name
    ; Reuse the start of var_value while the unassigned fields stay ahead.
.field_byte:
    lodsb
    cmp al, ' '
    jbe .field_end
    stosb
    jmp .field_byte
.field_end:
    dec si
    call skip_spaces
    mov [U(read_fields)], si
    mov byte [di], 0
    jmp .store
.last_name:
    call copy_string
.store:
    mov byte [U(var_export)], 0
    call shell_store_var
    test ax, ax
    jnz .status
    mov si, [U(read_names)]
    cmp byte [si], 0
    jne .next_name
.status:
    pop dx
    or ax, dx
    ret
.full:
    say read_too_long
    mov ax, 1
    ret

read_prompt dw 0
read_timer dw 0
read_names dw 0
read_fields dw 0
read_flags db 0
read_erase db 8,' ',8
read_usage db "usage: read [-r] [-p PROMPT] [-t SECONDS] NAME [NAME ...]",13,10,0
read_too_long db "read: line too long",13,10,0
