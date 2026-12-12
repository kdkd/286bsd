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
    mov byte [U(tee_quiet)], 0
.option:
    cmp byte [si], '-'
    jne .paths
    cmp byte [si+1], ' '
    jbe .paths
    cmp word [si], '-a'
    jne .end_options
    cmp byte [si+2], ' '
    ja .usage
    add si, 2
    call skip_spaces
    mov word [U(file_append)], 1
    jmp .option
.end_options:
    cmp word [si], '--'
    jne .usage
    cmp byte [si+2], ' '
    ja .usage
    add si, 2
    call skip_spaces
.paths:
    cmp byte [si], 0
    je .forward
    mov bx, U(copy_operands)
.decode:
    push bx
    call shell_path_word
    pop bx
    jc .usage
    mov [bx], dx
    add bx, 2
    cmp byte [si], 0
    jne .decode
    mov si, dx
    cmp bx, U(copy_operands)+2
    je .target
    mov [U(tee_paths_end)], bx
    mov byte [U(tee_quiet)], 1
    mov word [U(tee_result)], 0
    mov word [U(tee_input_fd)], 0
    cmp word [U(input_disk_path)], U(descriptor_input_name)
    jne .first_target
    mov bx, [U(input_redirect_path)]
    mov [U(tee_input_fd)], bx
    xor ax, ax
    mov [U(tee_input_offset)], ax
    mov [U(tee_input_offset)+2], ax
    mov dx, U(tee_input_offset)
    mov cx, SEEK_CUR
    sys SYS_LSEEK32
    test ax, ax
    js .read_error
.first_target:
    mov bx, U(copy_operands)
.multiple:
    mov si, [bx]
    push bx
    call .target
    pop bx
    or [U(tee_result)], ax
    call .rewind_input
    jc .read_error
    add bx, 2
    cmp bx, [U(tee_paths_end)]
    jb .multiple
    mov byte [U(tee_quiet)], 0
    call .forward
    or ax, [U(tee_result)]
    ret
.rewind_input:
    push bx
    mov bx, [U(tee_input_fd)]
    test bx, bx
    jz .rewound
    mov dx, U(tee_input_offset)
    xor cx, cx
    sys SYS_LSEEK32
    cmp ax, 1
    cmc
.rewound:
    pop bx
    ret
.forward:
    mov si, U(tee_empty)
    jmp cmd_cat_raw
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
    jne .write_error
%endif
    cmp word [U(pipe_length)], FILE_CAPACITY
%ifdef CF_COMMAND_OVERLAYS
    ja .write_error
%else
    ja write_error
%endif
    call update_file
%ifdef CF_COMMAND_OVERLAYS
    jc .write_error
%else
    jc write_error
%endif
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
    ja .write_error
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
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [U(tee_quiet)], 0
    jne ok
%endif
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
    jnz .write_error
    jmp .output
.stream:
    mov si, U(path_buf)
    mov di, U(file_target_path)
    call copy_string
    mov si, [U(input_disk_path)]
    call resolve_path
    jc .read_error
    mov di, U(file_target_path)
    call same
    je .same_file
    push si
    call stream_open
    pop si
    jc .root_input
    test dx, dx
    jnz .too_large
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
    jz .write_error
    add cx, dx
    jc .too_large
.first:
    call [U(stream_read)]
    jc .read_error
.chunk:
    call .copy
    jnz .write_error
    test bx, bx
    jz .done
    mov bp, SPOOL_APPEND
    call [U(stream_read)]
    jc .read_error
    jcxz .done
    jmp .chunk
.root_input:
    call open_resolved
    jc .read_error
    mov bp, SPOOL_REPLACE
    add bp, [U(file_append)]
    call .copy
    jnz .write_error
.done:
    jmp ok
.copy:
    mov bx, cx
    mov cx, bp
    mov dx, U(file_target_path)
    call spool_write_path
    jnz .return
    cmp byte [U(tee_quiet)], 0
    jne .written
    push bx
    mov dx, si
    mov cx, bx
    call write_span
    pop bx
.written:
    xor ax, ax
.return:
    ret
.same_file:
    mov si, U(tee_same_file)
    jmp .error
.too_large:
    mov si, U(tee_limit)
    jmp .error
.write_error:
    mov si, U(tee_write_error)
    jmp .error
.read_error:
    mov si, U(tee_read_error)
    jmp .error
%endif
.usage:
%ifdef CF_COMMAND_OVERLAYS
    mov si, U(tee_usage)
.error:
    call print_stderr
%else
    say tee_usage
%endif
    mov ax, 1
    ret

%ifdef CF_COMMAND_OVERLAYS
tee_usage db "usage: tee [-a] [PATH ...] with piped or redirected input",13,10,0
tee_same_file db "tee: input and output are the same file",13,10,0
tee_limit db "tee: output exceeds the 65535-byte spool limit",13,10,0
tee_write_error db "tee: cannot write output file",13,10,0
tee_read_error db "tee: cannot read input",13,10,0
tee_empty db 0
tee_quiet db 0
tee_paths_end dw 0
tee_result dw 0
tee_input_fd dw 0
tee_input_offset dd 0
%else
tee_usage db "usage: COMMAND | tee PATH",13,10,0
%endif
