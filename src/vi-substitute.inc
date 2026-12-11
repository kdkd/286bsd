vi_substitute_line:
    mov si, U(ed_chunk)+2
    mov bx, [U(edit_start)]
    mov dx, [U(edit_end)]
    jmp short vi_substitute

vi_substitute_buffer:
    cmp cx, 3
    jb vi_command_run.bad_command
    cmp byte [U(ed_chunk)+2], '/'
    jne vi_command_run.bad_command
    mov si, U(ed_chunk)+3
    mov bx, U(ed_buffer)
    mov dx, [U(ed_size)]
    add dx, bx

; Transform a range in root scratch before changing the editor buffer.
vi_substitute:
    mov di, U(ed_chunk)
    add cx, di
    mov [U(vi_sub_first)], bx
    mov [U(vi_sub_last)], dx
    sub dx, bx
    cmp dx, PIPE_CAPACITY
    ja .large
    mov bx, cx
    mov byte [bx], 0
    call vi_sub_decode
    jc .syntax
    test cx, cx
    jz .syntax
    mov [U(vi_sub_pattern)], cx
    mov [U(vi_sub_replacement)], di
    call vi_sub_decode
    jc .syntax
    mov [U(vi_sub_size)], cx
    xor ax, ax
    mov [U(vi_sub_matched)], ax
    mov [U(vi_sub_global)], al
    cmp word [si], 'g'
    jne .flag
    mov byte [U(vi_sub_global)], 1
    inc si
.flag:
    cmp byte [si], 0
    jne .syntax

    mov si, [U(vi_sub_first)]
    mov dx, [U(vi_sub_last)]
    mov di, U(root_buffer_a)
.next:
    cmp si, dx
    je .complete
    cmp byte [U(vi_sub_line_done)], 0
    jne .ordinary
    mov ax, dx
    sub ax, si
    mov cx, [U(vi_sub_pattern)]
    cmp ax, cx
    jb .ordinary
    push si
    push di
    mov di, U(ed_chunk)
    repe cmpsb
    pop di
    pop si
    jne .ordinary
    add si, [U(vi_sub_pattern)]
    mov cx, [U(vi_sub_size)]
    mov ax, di
    add ax, cx
    cmp ax, U(root_buffer_a)+PIPE_CAPACITY
    ja .large
    push si
    mov si, [U(vi_sub_replacement)]
    rep movsb
    pop si
    mov byte [U(vi_sub_matched)], 1
    cmp byte [U(vi_sub_global)], 0
    jne .next
    mov byte [U(vi_sub_line_done)], 1
    jmp .next
.ordinary:
    cmp di, U(root_buffer_a)+PIPE_CAPACITY
    jae .large
    lodsb
    stosb
    cmp al, 10
    jne .next
    mov byte [U(vi_sub_line_done)], 0
    jmp .next
.complete:
    cmp byte [U(vi_sub_matched)], 0
    je .missing
    mov cx, di
    sub cx, U(root_buffer_a)
    mov bx, [U(vi_sub_first)]
    sub dx, bx
    mov ax, [U(ed_size)]
    sub ax, dx
    add ax, cx
    cmp ax, [U(edit_limit)]
    ja edit_insert_full
    cmp cx, dx
    jne .change
    push cx
    mov si, U(root_buffer_a)
    mov di, bx
    repe cmpsb
    pop cx
    je edit_refresh
.change:
    mov word [U(edit_status)], U(vi_sub_done)
    jmp vi_splice_range
.missing:
    mov ax, U(vi_sub_missing)
    jmp edit_write.status
.large:
    mov ax, U(vi_sub_large)
    jmp edit_write.status
.syntax:
    jmp vi_command_run.bad_command

; Decode a slash-delimited literal at SI into DI and return its length.
vi_sub_decode:
    mov bx, di
.byte:
    lodsb
    test al, al
    jz .bad
    cmp al, '/'
    je .done
    cmp al, 92
    jne .store
    cmp byte [si], '/'
    je .escaped
    cmp byte [si], 92
    jne .store
.escaped:
    lodsb
.store:
    stosb
    jmp .byte
.done:
    mov cx, di
    sub cx, bx
    clc
    ret
.bad:
    stc
    ret

vi_undo_substitute:
    mov cx, [U(edit_undo_count)]
    mov si, U(capture_output)
    mov di, U(root_buffer_a)
    rep movsb
    mov cx, [U(edit_undo_count)]
    mov dx, [U(vi_sub_undo_live)]
    ; Swap the old bytes with the current ones so a second undo restores them.

; Replace DX bytes at BX with CX staged bytes from root scratch.
vi_splice_range:
    mov [U(edit_undo_count)], dx
    mov [U(vi_sub_undo_live)], cx
    mov byte [U(edit_undo_kind)], 4
    call edit_record_undo
    mov si, bx
    mov di, U(capture_output)
    mov cx, [U(edit_undo_count)]
    rep movsb
    mov di, bx
    add di, [U(vi_sub_undo_live)]
    mov ax, [U(ed_size)]
    sub ax, [U(edit_undo_count)]
    add ax, [U(vi_sub_undo_live)]
    mov [U(ed_size)], ax
    add ax, U(ed_buffer)
    sub ax, di
    mov cx, ax
    cmp di, si
    jbe .forward
    add si, cx
    add di, cx
    dec si
    dec di
    std
    rep movsb
    cld
    jmp short .replace
.forward:
    rep movsb
.replace:
    mov di, bx
    mov si, U(root_buffer_a)
    mov cx, [U(vi_sub_undo_live)]
    rep movsb
    mov [U(edit_position)], bx
    mov byte [U(edit_redraw)], 1
    jmp edit_changed

vi_sub_first dw 0
vi_sub_last dw 0
vi_sub_pattern dw 0
vi_sub_replacement dw 0
vi_sub_size dw 0
vi_sub_undo_live dw 0
vi_sub_matched db 0
vi_sub_line_done db 0
vi_sub_global db 0
vi_sub_done db "Substituted",0
vi_sub_missing db "Pattern not found",0
vi_sub_large db "Substitution range exceeds 512 bytes",0
