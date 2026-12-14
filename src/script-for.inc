; Disk scripts rewind to the first body line of the active loop.
for_word_list equ cc_source

control_for_open:
    xor dh, dh
    jmp loop_open
control_while_open:
    mov dh, LOOP_WHILE
    jmp loop_open
control_until_open:
    mov dh, LOOP_UNTIL
loop_open:
    cmp word [U(script_stream_read)], 0
    je script_conditional_error
    cmp bx, 2*IF_LIMIT
    jae script_conditional_error
    mov al, IF_FOR | IF_SKIP
    mov ah, dh
    test bx, bx
    jz .header
    test byte [U(script_arms)+bx-2], IF_EXPECT_THEN
    jnz script_conditional_error
    test byte [U(script_arms)+bx-2], IF_SKIP
    jz .header
    or al, IF_OUTER
.header:
    call script_push_loop
    jc script_conditional_error
    push ax
    mov ax, U(control_word_do)
    call control_split_tail
    pop ax
    jc script_conditional_error
    test dx, dx
    jnz .kind
    or al, IF_EXPECT_THEN
.kind:
    test ah, ah
    jnz conditional_loop_open
    push ax
    call shell_name
    jc .bad
    cmp byte [si], ' '
    ja .bad
    call skip_spaces
    je .name
    cmp word [si], 'in'
    jne .bad
    cmp byte [si+2], ' '
    ja .bad
.name:
    pop ax
    test al, IF_OUTER
    jnz .push
    push ax
    push si
    call shell_system_var
    jnc .bad_name
    mov di, U(var_name)
    call shell_string_bytes
    cmp cx, SCRIPT_LOOP_NAME_BYTES
    ja .bad_name
    mov si, U(var_name)
    mov di, U(script_loop_name)
    rep movsb
    pop si
    pop ax
    push ax
    mov bx, U(for_word_list)
    cmp byte [si], 0
    je .positional
    add si, 2
    call skip_spaces
    call shell_expand_for
    jc .expand_failed
    mov si, U(for_expanded_words)
    mov bx, U(for_word_list)
.word:
    call skip_spaces
    je .ready
    mov di, bx
    call shell_decode_word
    jc .bad
    stosb
    mov bx, di
    jmp .word
.positional:
    cmp word [U(script_arg_bytes)], 0
    je .ready
    call script_first_arg
    mov cx, 1
    call script_skip_args
    mov cx, U(shell_vars)+SHELL_VAR_BYTES
    sub cx, si
    cmp cx, LINE_MAX+1
    ja .bad
    mov di, bx
    rep movsb
    mov bx, di
.ready:
    mov cx, bx
    sub cx, U(for_word_list)
    add bx, U(script_loop_words)-U(for_word_list)
    mov [U(script_loop_end)], bx
    mov di, U(script_loop_words)
    mov [U(script_loop_next)], di
    mov si, U(for_word_list)
    cmp cx, SCRIPT_LOOP_WORD_BYTES
    jbe .inline_words
    push bx
    call script_input_snapshot
    pop bx
    test ax, ax
    js .bad
    mov [U(script_loop_fd)], ax
    jmp short .loop_ready
.inline_words:
    rep movsb
.loop_ready:
    pop ax
    cmp bx, U(script_loop_words)
    je .push
    and al, ~IF_SKIP
.push:
    mov bx, [U(script_depth)]
    xor ah, ah
    call loop_push
    test al, IF_EXPECT_THEN
    jnz control_handled
    jmp for_begin
.bad_name:
    pop si
.bad:
    pop ax
    jmp script_conditional_error
.expand_failed:
    cmp byte [U(var_error_reported)], 0
    je .bad
    pop ax
    jmp shell_bad_expansion

conditional_loop_open:
    call loop_push
    mov word [U(script_loop_next)], 1
    test al, IF_OUTER
    jnz control_handled
    mov di, si
    call shell_string_bytes
    cmp cx, SCRIPT_LOOP_WORD_BYTES
    ja script_conditional_error
    push si
    mov di, U(script_loop_words)
    rep movsb
    pop si
    jmp control_run_condition

loop_push:
    mov [U(script_arms)+bx], ax
    mov word [U(script_results)+bx], 0
    add bx, 2
    mov [U(script_depth)], bx
    ret

control_for_do:
    call for_active_frame
    jc script_conditional_error
    test byte [U(script_arms)+bx-2], IF_EXPECT_THEN
    jz script_conditional_error
    and byte [U(script_arms)+bx-2], ~IF_EXPECT_THEN
    cmp byte [si], 0
    je for_begin
    call loop_save_inline
    jc script_conditional_error
for_begin:
    test byte [U(script_arms)+bx-2], IF_SKIP
    jnz control_handled
    cmp word [U(script_loop_inline)], 0
    jne .body
    mov di, U(script_loop_stream)
    call script_record_position
.body:
    cmp byte [U(script_arms)+bx-1], 0
    jne control_handled
    jmp for_assign

control_for_done:
    call control_after_close
    jc script_conditional_error
    call for_frame
    jc script_conditional_error
    mov dl, [U(script_arms)+bx-2]
    test dl, IF_EXPECT_THEN
    jnz script_conditional_error
    test dl, IF_OUTER
    jnz loop_finish
    test byte [U(script_arms)+bx-1], LOOP_FINISHED
    jnz loop_finish
    cmp byte [U(script_arms)+bx-1], 0
    jne conditional_loop_retest
    mov ax, [U(script_loop_next)]
    cmp ax, [U(script_loop_end)]
    je loop_finish
    and byte [U(script_arms)+bx-2], ~IF_SKIP
    call loop_rewind
    jc script_conditional_error
    jmp for_assign

loop_finish:
    call script_pop_loop
    jmp control_pop

loop_rewind:
    mov si, U(script_loop_stream)
    mov di, U(script_stream)
    mov cx, STREAM_STATE_WORDS
    rep movsw
    mov ax, [U(script_loop_skip)]
    mov [U(script_chunk_skip)], ax
    call script_load_chunk
    jc .return
    add si, [U(script_loop_index)]
    cmp si, [U(script_end)]
    ja .bad
    mov [U(script_next)], si
    mov al, [U(script_loop_cr)]
    mov [U(script_cr)], al
    mov ax, [U(script_loop_lineno)]
    mov [U(script_input_lineno)], ax
    mov word [U(script_inline_next)], 0
    cmp word [U(script_loop_inline)], 0
    je .ready
    call disk_script_line
    jc .return
    test ax, ax
    jz .bad
    mov ax, [U(script_input_lineno)]
    mov [U(script_command_lineno)], ax
    call script_join_lines
    jc .return
    mov di, si
    call shell_string_bytes
    dec cx
    cmp cx, [U(script_loop_inline)]
    jbe .bad
    add si, [U(script_loop_inline)]
    mov di, si
    jmp control_queue_if_tail
.ready:
    clc
.return:
    ret
.bad:
    stc
    ret

; Replay this line from disk at the offset where the loop body begins.
loop_save_inline:
    pusha
    mov ax, si
    sub ax, U(script_body)
    cmp ax, LINE_MAX
    jae .bad
    mov [U(script_loop_inline)], ax
    mov si, U(script_line_stream)
    mov di, U(script_loop_stream)
    mov cx, SCRIPT_POS_BYTES
    rep movsb
    popa
    mov di, si
    jmp control_queue_if_tail
.bad:
    popa
    stc
    ret

conditional_loop_retest:
    or byte [U(script_arms)+bx-1], LOOP_RETEST
    mov si, U(script_loop_words)
    mov di, U(script_body)+SCRIPT_JOIN_MAX+2
    call copy_string
    mov si, U(script_body)+SCRIPT_JOIN_MAX+2
control_run_condition:
    mov ax, 3
    ret

conditional_loop_result:
    mov dh, [U(script_arms)+bx-1]
    test dh, LOOP_UNTIL
    jnz .until
    test cx, cx
    jnz .stop
    jmp .body
.until:
    test cx, cx
    jz .stop
.body:
    and byte [U(script_arms)+bx-2], ~IF_SKIP
    test dh, LOOP_RETEST
    jnz .rewind
    test byte [U(script_arms)+bx-2], IF_EXPECT_THEN
    jnz control_handled
    jmp for_begin
.rewind:
    call loop_rewind
    jc script_conditional_error
    jmp control_handled
.stop:
    mov dl, [U(script_arms)+bx-2]
    test dh, LOOP_RETEST
    jnz loop_finish
    or byte [U(script_arms)+bx-1], LOOP_FINISHED
    jmp control_handled

control_for_continue:
    xor dx, dx
    jmp control_for_branch
control_for_break:
    mov dx, 1
control_for_branch:
    test bx, bx
    jz script_conditional_error
    test byte [U(script_arms)+bx-2], IF_EXPECT_THEN
    jnz script_conditional_error
    test byte [U(script_arms)+bx-2], IF_SKIP
    jnz control_handled
    mov di, bx
    mov ax, 1
    cmp byte [si], 0
    je .count
    push dx
    call parse_line_count.number
    pop dx
    jc script_conditional_error
    ; The count reader leaves ZF set at the end of its argument.
    jne script_conditional_error
    test ax, ax
    jz script_conditional_error
.count:
    xchg ax, cx
    xor ax, ax
    mov bx, di
    ; Remember the outermost loop visited if the count exceeds the depth.
.find:
    test byte [U(script_arms)+bx-2], IF_FOR
    jz .outer
    mov ax, bx
    dec cx
    jz .target
.outer:
    sub bx, 2
    jnz .find
.target:
    mov bx, ax
    test bx, bx
    jz script_conditional_error
    test dx, dx
    jz .skip_tail
    or byte [U(script_arms)+bx-1], LOOP_FINISHED
.skip_tail:
    or byte [U(script_arms)+bx-2], IF_SKIP
    xor ax, ax
    mov [U(script_results)+bx-2], ax
    mov [U(last_status)], ax
.inner:
    cmp di, bx
    je control_handled
    or byte [U(script_arms)+di-2], IF_SKIP | IF_OUTER
    sub di, 2
    jmp .inner

for_assign:
    mov bx, [U(script_loop_fd)]
    mov di, U(var_value)
    test bx, bx
    jnz .snapshot
    mov si, [U(script_loop_next)]
    call copy_string
    mov [U(script_loop_next)], si
    jmp short .name
.snapshot:
    call script_read_loop_word
    jc script_conditional_error
.name:
    mov si, U(script_loop_name)
    mov di, U(var_name)
    call copy_string
    mov byte [U(var_export)], 0
    call shell_store_var
    test ax, ax
    jz control_handled
    mov byte [U(script_stop)], 1
    ret

for_frame:
    cmp byte [si], 0
    jne for_active_frame.bad
for_active_frame:
    test bx, bx
    jz .bad
    test byte [U(script_arms)+bx-2], IF_FOR
    jz .bad
    clc
    ret
.bad:
    stc
    ret
