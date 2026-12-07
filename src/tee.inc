cmd_tee:
    cmp byte [U(pipe_input_active)], 0
%ifdef CF_COMMAND_OVERLAYS
    jne .input
    cmp word [U(input_disk_path)], 0
%endif
    je .usage
%ifdef CF_COMMAND_OVERLAYS
.input:
    mov word [U(file_append)], 0
    cmp word [si], '-a'
    jne .path
    cmp byte [si+2], ' '
    jne .path
    add si, 3
    call skip_spaces
    inc word [U(file_append)]
.path:
    cmp byte [si], 39
    je .quoted
    cmp byte [si], '"'
    jne .target
.quoted:
    call shell_path_word
    jc .usage
    cmp byte [si], 0
    jne .usage
    mov si, dx
.target:
%endif
    cmp byte [si], 0
    je .usage
%ifdef CF_COMMAND_OVERLAYS
    push si
    call spool_target_path
    pop si
    jnc .spool
    cmp word [U(input_disk_path)], 0
    jne write_error
%endif
    cmp word [U(pipe_length)], FILE_CAPACITY
    ja write_error
    call update_file
    jc write_error
    mov cx, [U(pipe_length)]
%ifdef CF_COMMAND_OVERLAYS
    xor ax, ax
    cmp word [U(file_append)], 0
    je .offset
    mov ax, [di+FILE_LENGTH]
.offset:
    mov dx, cx
    add dx, ax
    cmp dx, FILE_CAPACITY
    ja write_error
    mov [di+FILE_LENGTH], dx
%else
    mov [di+FILE_LENGTH], cx
%endif
    call mark_file_changed
    mov byte [di+FILE_KIND], FS_TEXT
    add di, FILE_DATA
%ifdef CF_COMMAND_OVERLAYS
    add di, ax
%endif
    mov si, U(pipe_input)
    rep movsb
    xor al, al
    stosb
.output:
    mov dx, U(pipe_input)
    mov cx, [U(pipe_length)]
    call write_span
    jmp ok
%ifdef CF_COMMAND_OVERLAYS
.spool:
    cmp word [U(input_disk_path)], 0
    jne .stream
    mov bx, [U(pipe_length)]
    mov si, U(pipe_input)
    mov cx, SPOOL_REPLACE
    add cx, [U(file_append)]
    call spool_write_buffer
    jnz write_error
    jmp .output
.stream:
    mov si, U(path_buf)
    mov di, U(file_target_path)
    call copy_string
    mov si, [U(input_disk_path)]
    call resolve_path
    jc file_error
    mov di, U(file_target_path)
    call same
    je .same_file
    push si
    call stream_open
    pop si
    jc .root_input
    test dx, dx
    jnz .too_large
    cmp cx, SPOOL_MAX
    ja .too_large
    mov bp, SPOOL_REPLACE
    cmp word [U(file_append)], 0
    je .first
    mov bp, SPOOL_APPEND
    push cx
    mov si, U(file_target_path)
    call spool_stat
    pop dx
    jc .first
    test ax, ax
    jz write_error
    add cx, dx
    cmp cx, SPOOL_MAX
    ja .too_large
.first:
    call [U(stream_read)]
    jc file_error
.chunk:
    call .copy
    jnz write_error
    test bx, bx
    jz .done
    mov bp, SPOOL_APPEND
    call [U(stream_read)]
    jc file_error
    jcxz .done
    jmp .chunk
.root_input:
    call open_resolved
    jc file_error
    mov bp, SPOOL_REPLACE
    add bp, [U(file_append)]
    call .copy
    jnz write_error
.done:
    jmp ok
.copy:
    mov bx, cx
    mov cx, bp
    mov dx, U(file_target_path)
    call spool_write_path
    jnz .return
    push bx
    mov dx, si
    mov cx, bx
    call write_span
    pop bx
    xor ax, ax
.return:
    ret
.same_file:
    say tee_same_file
    mov ax, 1
    ret
.too_large:
    say tee_limit
    mov ax, 1
    ret
%endif
.usage:
    say tee_usage
    mov ax, 1
    ret

%ifdef CF_COMMAND_OVERLAYS
tee_usage db "usage: tee [-a] PATH with piped or redirected input",13,10,0
tee_same_file db "tee: input and output are the same file",13,10,0
tee_limit db "tee: output exceeds the 32767-byte spool limit",13,10,0
%else
tee_usage db "usage: COMMAND | tee PATH",13,10,0
%endif
