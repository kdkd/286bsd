overlay_dot:
    test byte [U(group_capture_active)], GROUP_PIPE_ACTIVE
    jne .context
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
    cmp byte [U(script_active)], 0
    je .start
    call .save_frame
    jc .frame_full
    inc byte [U(dot_depth)]
.start:
    ; Bit 1 marks a sourced file. Bit 0 marks an enclosing sh command
    ; as the target of exit.
    mov bl, [U(script_active)]
    and bl, 1
    or bl, 2
    mov [U(script_active)], bl
    xor ax, ax
    mov [U(script_depth)], ax
    mov [U(script_cr)], al
    mov [U(script_loop_next)], ax
    mov byte [U(script_parse)], 1
    jmp script_dot_start
.save_frame:
    mov dx, U(script_body)
    mov cx, FILE_CAPACITY+1
    mov bx, SCRIPT_FRAME_SAVE
    sys SYS_SCRIPT_FRAME
    test ax, ax
    js .save_failed
    mov di, U(root_buffer_a)
    mov bx, U(dot_fields)
.pack:
    mov si, [bx]
    test si, si
    jz .save_fields
    mov cx, [bx+2]
    rep movsb
    add bx, 4
    jmp .pack
.save_fields:
    mov dx, U(root_buffer_a)
    mov cx, DOT_FIELD_BYTES
    mov bx, SCRIPT_FRAME_SAVE
    sys SYS_SCRIPT_FRAME
    test ax, ax
    jns .saved
    call dot_restore_body
.save_failed:
    stc
    ret
.saved:
    clc
    ret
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
.frame_full:
    say dot_frame_full
    mov ax, 1
    ret

overlay_dot_finish:
    mov ax, cx
    cmp byte [U(dot_depth)], 0
    je .done
    push ax
    mov dx, U(root_buffer_a)
    mov cx, DOT_FIELD_BYTES
    mov bx, SCRIPT_FRAME_RESTORE
    sys SYS_SCRIPT_FRAME
    test ax, ax
    js dot_corrupt
    mov si, U(root_buffer_a)
    mov bx, U(dot_fields)
.unpack:
    mov di, [bx]
    test di, di
    jz .body
    mov cx, [bx+2]
    rep movsb
    add bx, 4
    jmp .unpack
.body:
    call dot_restore_body
    dec byte [U(dot_depth)]
    cmp byte [U(dot_exit)], 0
    je .result
    mov byte [U(script_stop)], 1
    cmp byte [U(script_active)], 1
    jne .result
    mov byte [U(dot_exit)], 0
.result:
    pop ax
.done:
    ret

dot_restore_body:
    mov dx, U(script_body)
    mov cx, FILE_CAPACITY+1
    mov bx, SCRIPT_FRAME_RESTORE
    sys SYS_SCRIPT_FRAME
    test ax, ax
    jns dot_restore_ok
dot_corrupt:
    sys SYS_FAULT
dot_restore_ok:
    ret

; Chunk bytes and the decoded line are stored together in script_body.
; Only the caller's parser and reader are private to a sourced file.
DOT_CONTROL_BYTES equ script_control_end-script_depth
DOT_LOOP_BYTES equ script_loop_inline+2-script_case_value
DOT_READER_BYTES equ script_arg_bytes-script_stream
DOT_CURSOR_BYTES equ script_inline_next+2-script_next
DOT_FLAGS_BYTES equ script_parse+1-script_active
DOT_FIELD_BYTES equ DOT_CONTROL_BYTES+DOT_LOOP_BYTES+DOT_READER_BYTES+DOT_CURSOR_BYTES+DOT_FLAGS_BYTES+1
dot_fields:
    dw U(script_depth), DOT_CONTROL_BYTES
    dw U(script_case_value), DOT_LOOP_BYTES
    dw U(script_stream), DOT_READER_BYTES
    dw U(script_next), DOT_CURSOR_BYTES
    dw U(script_active), DOT_FLAGS_BYTES
    dw U(script_test_context), 1
    dw 0

overlay_child_frame:
    push si
    call overlay_dot.save_frame
    pop si
    jc .full
    inc byte [U(dot_depth)]
    jmp ok
.full:
    say child_frame_full
    mov ax, 1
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
dot_frame_full db "sh: no space for another sourced file",13,10,0
dot_recursive db "sh: invoke a nested script with sh FILE",13,10,0
dot_read_error db "sh: bad script line or disk read",13,10,0
child_frame_full db "sh: no space to nest another script",13,10,0
