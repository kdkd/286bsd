overlay_dot:
    cmp byte [U(script_active)], 0
    jne overlay_script_recursive_error
    mov ax, [U(pipe_count)]
    or ax, [U(input_redirect_path)]
    or ax, [U(redirect_path)]
    jnz .context
    call shell_path_word
    jc .usage
    cmp byte [si], 0
    jne .usage
    mov [U(dot_name)], dx
    mov si, dx
    call which_has_slash
    jc .direct
    mov si, U(exec_path)
.directory:
    mov di, U(exec_lookup_path)
.prefix:
    lodsb
    test al, al
    jz .last
    cmp al, ':'
    je .candidate
    stosb
    jmp .prefix
.last:
    xor si, si
.candidate:
    mov [U(dot_next)], si
    cmp di, U(exec_lookup_path)
    je .basename
    cmp byte [di-1], '/'
    je .basename
    mov al, '/'
    stosb
.basename:
    mov si, [U(dot_name)]
.name_byte:
    cmp di, U(exec_lookup_path)+FILE_NAME
    jae .next
    lodsb
    stosb
    test al, al
    jnz .name_byte
    mov si, U(exec_lookup_path)
    call .open
    jnc .run
.next:
    mov si, [U(dot_next)]
    test si, si
    jnz .directory
    mov si, [U(dot_name)]
.direct:
    call .open
    jc file_error
.run:
    xor ax, ax
    mov [U(script_depth)], ax
    mov [U(script_cr)], al
    mov [U(script_case_open)], al
    mov [U(script_loop_next)], ax
    mov byte [U(script_parse)], 1
    mov byte [U(script_active)], 2
    jmp script_dot_start
.open:
    call resolve_path
    jc .missing
    call stream_open
    jnc .done
    mov si, U(path_buf)
    call lookup_ram
    jc .done
    cmp byte [di+FILE_KIND], FS_DIR
    je .missing
    lea si, [di+FILE_DATA]
    mov [U(src_handle)], si
    mov ax, [di+FILE_LENGTH]
    mov [U(src_offset)], ax
    mov word [U(stream_read)], U(script_ram_chunk)
    clc
.done:
    ret
.missing:
    stc
    ret
.usage:
    say dot_usage
    mov ax, 2
    ret
.context:
    say dot_context
    mov ax, 2
    ret

overlay_script_recursive_error:
    say dot_recursive
    mov ax, 1
    ret

overlay_script_read_error:
    say dot_read_error
    ret

dot_name dw 0
dot_next dw 0
dot_usage db "usage: . FILE",13,10,0
dot_context db "sh: source a file outside pipes and redirections",13,10,0
dot_recursive db "sh: nested scripts are unsupported",13,10,0
dot_read_error db "sh: bad script line or disk read",13,10,0
