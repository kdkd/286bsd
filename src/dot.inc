overlay_dot:
    test byte [U(group_capture_active)], GROUP_PIPE_ACTIVE
    jne .context
    mov ax, [U(pipe_count)]
    or ax, [U(input_redirect_path)]
    or ax, [U(redirect_path)]
    jnz .context
    call shell_path_word
    jc .usage
    mov [U(dot_args)], si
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
    mov cx, [U(dot_args)]
    mov si, cx
    cmp byte [si], 0
    jne .with_args
    cmp byte [U(script_active)], 0
    je .start
    call .save_frame
    jc .frame_full
    inc byte [U(dot_depth)]
.start:
    jmp script_source_stream
.with_args:
    call .argument_frame
    jc .frame_full
    test ax, ax
    jz .start
    xchg ax, cx
    jmp overlay_dot_finish
.argument_frame:
    call .save_frame
    jc .argument_error
    inc byte [U(dot_depth)]
    inc word [U(dot_argument_frames)]
    mov cx, [U(dot_args)]
    mov si, U(dot_default_name)
    mov ax, [U(script_arg_bytes)]
    test ax, ax
    jz .reserve
    mov si, U(shell_vars)+SHELL_VAR_BYTES
    sub si, ax
.reserve:
    ; Leave the outer words in place while the sourced file uses its own.
    mov [U(script_arg_reserved)], ax
    call dot_store_args
    clc
.argument_error:
    ret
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
    jz .save_args
    mov cx, [bx+2]
    rep movsb
    add bx, 4
    jmp .pack
.save_args:
    mov ax, [U(script_arg_reserved)]
    stosw
    mov ax, [U(script_arg_bytes)]
    stosw
    mov ax, [U(script_arg_count)]
    stosw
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
    ; Each saved interpreter frame contributes one argument-scope bit.
    shl word [U(dot_argument_frames)], 1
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
    shr word [U(dot_argument_frames)], 1
    jnc .restore_body
    lodsw
    mov [U(script_arg_reserved)], ax
    lodsw
    mov [U(script_arg_bytes)], ax
    lodsw
    mov [U(script_arg_count)], ax
.restore_body:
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
DOT_LOOP_BYTES equ script_chunk_origin_skip+2-script_chunk_stream
DOT_READER_BYTES equ script_arg_bytes-script_stream
DOT_CURSOR_BYTES equ script_command_lineno+2-script_next
DOT_FLAGS_BYTES equ script_parse+1-script_active
DOT_ARGUMENT_BYTES equ 3*2
DOT_PARSE_BYTES equ DOT_CONTROL_BYTES+DOT_LOOP_BYTES+DOT_READER_BYTES+DOT_CURSOR_BYTES
DOT_FIELD_BYTES equ DOT_PARSE_BYTES+DOT_FLAGS_BYTES+2+DOT_ARGUMENT_BYTES+PIPE_STATE_BYTES
dot_fields:
    dw U(script_depth), DOT_CONTROL_BYTES
    dw U(script_chunk_stream), DOT_LOOP_BYTES
    dw U(script_stream), DOT_READER_BYTES
    dw U(script_next), DOT_CURSOR_BYTES
    dw U(script_active), DOT_FLAGS_BYTES
    dw U(script_test_context), 1
    dw U(group_capture_active), 1
    dw U(pipe_length), PIPE_STATE_BYTES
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

overlay_script_read_error:
    say dot_read_error
    ret

eval_note_return:
    mov al, [U(eval_source_depth)]
    test al, al
    jz .ordinary
    cmp al, [U(dot_depth)]
    jne .ordinary
    test byte [U(script_active)], 1
    jz .outside
    mov byte [U(eval_return_pending)], 1
.ordinary:
    clc
    ret
.outside:
    stc
    ret

overlay_return:
    cmp byte [U(script_active)], 0
    je .outside
    call eval_note_return
    jnc script_unwind
.outside:
    say script_no_return
    mov ax, 1
    ret
script_no_return db "return: outside a script",13,10,0

overlay_script_exit:
    cmp byte [U(script_active)], 3
    jne script_unwind
    mov byte [U(dot_exit)], 1
script_unwind:
    mov byte [U(script_stop)], 1
    cmp byte [si], 0
    je .status
    mov di, U(var_value)
    call shell_decode_word
    jc .invalid
    mov byte [di], 0
    call skip_spaces
    cmp byte [si], 0
    jne .invalid
    mov si, U(var_value)
    call shell_signed_integer
    jc .invalid
    xor ah, ah
    ret
.status:
    mov ax, [U(last_status)]
    ret
.invalid:
    say script_bad_exit
    mov ax, 2
    ret

script_bad_exit db "exit: invalid status",13,10,0

; Resolve standard input before returning to the resident interpreter.
overlay_script_open_stdin:
    mov cx, si
    mov si, U(dot_default_name)
    call dot_store_args
    test ax, ax
    jz overlay_script_pin_input
    mov dx, ax
    xor ax, ax
    ret

overlay_script_pin_input:
    cmp word [U(input_disk_path)], U(descriptor_input_name)
    je .borrowed
    mov bx, VFS_FD_INTERNAL
    mov dx, EXEC_INPUT_PIPE
    xor cx, cx
    xor di, di
    cmp byte [U(pipe_input_active)], 0
    je .disk_input
    mov di, U(pipe_input)
    mov si, [U(pipe_length)]
    jmp .open
.disk_input:
    mov si, [U(input_disk_path)]
    cmp si, U(pipe_disk_name)
    je .open
    test si, si
    jz .error
    call resolve_path
    jc .error
    mov dx, si
.open:
    sys SYS_FD_OPEN
    mov dx, 1                  ; The script owns this descriptor.
    ret
.borrowed:
    mov ax, [U(input_redirect_path)]
    xor dx, dx
    ret
.error:
    mov ax, -1
    ret

overlay_case_stdin:
    xor ax, ax
    mov [U(script_depth)], ax
    mov [U(script_loop_next)], ax
    mov [U(script_cr)], al
    mov [U(script_exit_trap)], al
    mov si, [U(case_pipe_fd)]
overlay_select_stdin:
    mov bx, si
    xor ax, ax
    mov [U(fat_block_index)], ax
    mov [U(fat_block_index)+2], ax
    mov dx, U(fat_block_index)
    mov cx, SEEK_CUR
    sys SYS_LSEEK32
    test ax, ax
    js .ready
    mov [U(src_handle)], bx
    mov word [U(stream_read)], U(script_stdin_chunk)
    mov byte [U(script_parse)], 1
.ready:
    ret

%include "script-store-args.inc"
script_store_arg_list dot_store_args

dot_name dw 0
dot_next dw 0
dot_args dw 0
dot_default_name db "sh",0
dot_usage db "usage: . FILE [ARG ...]",13,10,0
dot_context db "sh: source a file outside pipes and redirections",13,10,0
dot_frame_full db "sh: no space for another sourced file",13,10,0
dot_read_error db "sh: bad script line or disk read",13,10,0
child_frame_full db "sh: no space to nest another script",13,10,0
