; Full-screen text editing for the VGA console and ANSI terminals.
cmd_edit:
%ifdef CF_COMMAND_OVERLAYS
    mov byte [U(vi_mode)], 0
    mov byte [U(vi_tag_open)], 0
    mov word [U(vi_yank_length)], 0
    mov bx, U(edit_keys)
    cmp word [si], '-p'
    jne .keymap
    cmp byte [si+2], ' '
    jne .keymap
    add si, 2
    call skip_spaces
    mov bx, U(pico_keys)
.keymap:
    mov [U(edit_default_keys)], bx
edit_open_command:
%endif
    call editor_interactive
    jne .usage
    cmp byte [si], 0
    je .usage
    call editor_path
    jc file_error
%ifdef CF_COMMAND_OVERLAYS
.resolved:
%endif
    mov di, U(edit_state)
    xor ax, ax
    mov cx, edit_state_bytes
    rep stosb
    mov [U(ed_size)], ax
    mov [U(ed_dirty)], al
    mov word [U(edit_position)], U(ed_buffer)
    mov word [U(edit_goal)], -1
    mov word [U(edit_newline)], 0x0a0d
%ifdef CF_COMMAND_OVERLAYS
    mov bx, [U(edit_default_keys)]
    mov [U(edit_status)], bx
    cmp byte [U(vi_mode)], 0
    je .load
    mov word [U(edit_status)], U(vi_normal_keys)
.load:
%else
    mov word [U(edit_status)], U(edit_keys)
%endif
    call editor_open
    jc .large
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [U(vi_tag_open)], 0
    je .has_file
    test ax, ax
    jz file_error
.has_file:
%endif
    jcxz .initial
    mov di, U(ed_buffer)
    mov al, 10
    repne scasb
    jne .initial
    cmp di, U(ed_buffer)+1
    je .lf
    cmp byte [di-2], 13
    je .initial
.lf:
    mov word [U(edit_newline)], 10
.initial:
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [U(vi_mode)], 0
    je edit_refresh
    xor dx, dx
    xchg dx, [U(vi_count)]
    test dx, dx
    jz edit_refresh
    jmp vi_last_line
%else
    jmp edit_refresh
%endif
.usage:
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [U(vi_mode)], 0
    jne vi_usage_message
%endif
    say edit_usage
    mov ax, 1
    ret
.large:
    say ed_full
    mov ax, 1
    ret

edit_refresh:
    call edit_locate
%ifdef CF_COMMAND_OVERLAYS
    call vi_clamp_cursor
%endif
    call edit_viewport
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [U(desk_editing)], 0
    je .terminal
    call desk_edit_refresh
    jmp .ready
.terminal:
%endif
    cmp byte [U(edit_redraw)], 0
    je .line
    call edit_render
    jmp .status
.line:
    cmp byte [U(edit_line_dirty)], 0
    je .status
    call edit_render_row
.status:
    call edit_render_status
    mov ax, [U(edit_row)]
    sub ax, [U(edit_top)]
    inc ax
    mov di, [U(edit_column)]
    sub di, [U(edit_left)]
%ifdef CF_COMMAND_OVERLAYS
    add di, [U(edit_gutter)]
%endif
    inc di
    call edit_goto
.ready:
    mov byte [U(edit_redraw)], 0
    mov byte [U(edit_line_dirty)], 0

edit_wait:
    call readkey
    test al, al
    jnz .key
%ifdef CF_COMMAND_OVERLAYS
    sys SYS_TTY_PAUSE
    cmp byte [U(desk_editing)], 0
    jne desk_edit_poll
%else
    sys SYS_YIELD
%endif
    sys SYS_TERMSIZE
    cmp ax, [U(edit_term_width)]
    jne edit_refresh
    cmp dx, [U(edit_term_height)]
    jne edit_refresh
    jmp edit_wait
.key:
    cmp byte [U(after_cr)], 0
    je .dispatch
    mov byte [U(after_cr)], 0
    cmp al, 10
    je edit_wait
.dispatch:
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [U(vi_mode)], 1
    je vi_dispatch
    jb .ordinary
    cmp al, 27
    je vi_leave_insert
    mov word [U(edit_status)], U(vi_insert_keys)
    jmp .editing
.ordinary:
%endif
    cmp al, 24                  ; Ctrl-X
    je edit_quit
    mov byte [U(edit_confirm)], 0
%ifdef CF_COMMAND_OVERLAYS
    mov bx, [U(edit_default_keys)]
    mov [U(edit_status)], bx
    cmp bx, U(pico_keys)
    jne .normal_keys
    cmp al, 23                  ; Ctrl-W
    je edit_find_prompt
    cmp al, 15                  ; Ctrl-O
    je edit_write
.normal_keys:
%else
    mov word [U(edit_status)], U(edit_keys)
%endif
    cmp al, 23                  ; Ctrl-W
    je edit_write
%ifdef CF_COMMAND_OVERLAYS
    cmp al, 26                  ; Ctrl-Z
    je edit_undo
    cmp al, 11                  ; Ctrl-K
    je edit_cut_line
    cmp al, 21                  ; Ctrl-U
    je edit_paste_line
    cmp al, 15                  ; Ctrl-O
    je edit_save_prompt
    cmp al, 6                   ; Ctrl-F
    je edit_find_prompt
    cmp al, 7                   ; Ctrl-G
    je edit_line_prompt
    cmp al, 14                  ; Ctrl-N
    je edit_find_next
    cmp al, KEY_PAGE_UP
    je edit_page_up
    cmp al, KEY_PAGE_DOWN
    je edit_page_down
.editing:
%endif
    cmp al, KEY_UP
    je edit_up
    cmp al, KEY_DOWN
    je edit_down

    mov word [U(edit_goal)], -1
    mov bx, [U(edit_position)]
    cmp al, KEY_LEFT
    je .left
    cmp al, KEY_RIGHT
    je .right
    cmp al, KEY_HOME
    je .home
    cmp al, KEY_END
    je .end
    cmp al, 8
    je .backspace
    cmp al, 127
    je .backspace
    cmp al, KEY_DELETE
    je .delete
    cmp al, 13
    je .cr
    cmp al, 10
    je .newline
    cmp al, 9
    je .insert_byte
    cmp al, 32
    jb edit_refresh
    cmp al, 126
    ja edit_refresh
.insert_byte:
    xor ah, ah
    mov cx, 1
    jmp edit_insert
.cr:
    mov byte [U(after_cr)], 1
.newline:
    mov ax, [U(edit_newline)]
    mov cx, 1
    test ah, ah
    jz edit_insert
    inc cx
    jmp edit_insert
.left:
    call edit_prev_byte
    jmp .move
.right:
    call edit_next_byte
    jmp .move
.home:
    mov bx, [U(edit_start)]
    jmp .move
.end:
    mov bx, [U(edit_end)]
.move:
    mov [U(edit_position)], bx
    jmp edit_refresh
.backspace:
    mov si, bx
    call edit_prev_byte
    jmp edit_remove
.delete:
    call edit_next_byte
    mov si, bx
    mov bx, [U(edit_position)]
    jmp edit_remove

edit_quit:
    cmp byte [U(ed_dirty)], 0
    je .done
    cmp byte [U(edit_confirm)], 0
    jne .done
    mov byte [U(edit_confirm)], 1
    mov word [U(edit_status)], U(edit_discard)
    jmp edit_refresh
.done:
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [U(desk_editing)], 0
    jne ok
%endif
    say edit_clear
    jmp ok

edit_write:
    call editor_save
%ifdef CF_COMMAND_OVERLAYS
    jnc .saved
%else
    mov ax, U(edit_saved)
    jnc .status
%endif
.failed:
    mov ax, U(edit_error)
.status:
    mov [U(edit_status)], ax
    jmp edit_refresh

%ifdef CF_COMMAND_OVERLAYS
.saved:
    ; The other side of an undo is now different from the saved file.
    mov byte [U(edit_undo_dirty)], 1
    mov ax, U(edit_saved)
    jmp edit_write.status

edit_save_prompt:
    mov ax, U(edit_save_label)
    mov dx, U(edit_save_commit)
    mov cx, U(edit_refresh)
    jmp edit_query

edit_save_commit:
    test cx, cx
    jz edit_refresh
    mov bx, cx
    mov si, U(ed_chunk)
    mov byte [si+bx], 0
    call edit_write_copy
    jc edit_write.failed
    mov si, U(path_buf)
    mov di, U(ed_path)
    call copy_string
    mov word [U(edit_limit)], ED_BUFFER_CAPACITY
    mov byte [U(ed_dirty)], 0
    jmp edit_write.saved

; Write a named spool copy without changing the edited buffer.
edit_write_copy:
    xor dx, dx
edit_write_target:
    call spool_target_path
    jc .failed
    mov cx, SPOOL_STAGE_OPEN
    mov ax, SPOOL_STAGE_PUBLISH
    test dl, dl
    jz .open
    mov cx, SPOOL_STAGE_OPEN_REPLACE
    mov ax, SPOOL_STAGE_PUBLISH_REPLACE
.open:
    push ax
    mov dx, U(path_buf)
    sys SYS_SPOOL_DIRECTORY
    test ax, ax
    jnz .unwind
    mov si, U(ed_buffer)
    mov di, [U(ed_size)]
.next:
    test di, di
    jz .publish
    mov bx, di
    cmp bx, 512
    jbe .write
    mov bx, 512
.write:
    mov dx, si
    add si, bx
    sub di, bx
    mov cx, SPOOL_STAGE_WRITE
    sys SYS_SPOOL_DIRECTORY
    test ax, ax
    jz .next
    mov cx, SPOOL_STAGE_ABORT
    sys SYS_SPOOL_DIRECTORY
.unwind:
    pop ax
    jmp .failed
.publish:
    pop cx
    mov dx, U(path_buf)
    sys SYS_SPOOL_DIRECTORY
    test ax, ax
    jnz .failed
    clc
    ret
.failed:
    stc
    ret

edit_find_prompt:
    mov ax, U(edit_find_label)
    mov dx, U(edit_find_commit)
    mov cx, U(edit_refresh)
    jmp edit_query

edit_line_prompt:
    mov ax, U(edit_line_label)
    mov dx, U(edit_line_commit)
    mov cx, U(edit_refresh)

edit_query:
    mov [U(edit_query_label)], ax
    mov [U(edit_query_result)], dx
    mov [U(edit_query_cancel)], cx
    mov word [U(edit_query_used)], 0
    mov word [U(edit_painted_status)], 0
.paint:
    cmp byte [U(desk_editing)], 0
    je .terminal
    call desk_edit_query
    jmp .read
.terminal:
    mov ax, [U(edit_height)]
    inc ax
    mov di, 1
    call edit_goto
    mov si, [U(edit_query_label)]
    call print
    mov dx, U(ed_chunk)
    mov bx, [U(edit_query_used)]
    call write_bytes
    say edit_erase_line
.read:
    call readkey
    test al, al
    jnz .key
    sys SYS_TTY_PAUSE
    jmp .read
.key:
    cmp al, 27
    je .cancel
    cmp al, 3
    je .cancel
    cmp al, 13
    jne .lf
    mov byte [U(after_cr)], 1
    jmp .finish
.lf:
    cmp al, 10
    je .finish
    mov bx, [U(edit_query_used)]
    cmp al, 8
    je .erase
    cmp al, 127
    je .erase
    cmp al, 32
    jb .read
    cmp al, 126
    ja .read
    cmp bx, byte EDIT_FIND_MAX
    jae .read
    cmp byte [U(desk_editing)], 0
    jne .append
    lea dx, [bx+6]
    cmp dx, [U(edit_width)]
    jae .read
.append:
    mov [U(ed_chunk)+bx], al
    inc word [U(edit_query_used)]
    jmp .paint
.erase:
    test bx, bx
    jz .read
    dec word [U(edit_query_used)]
    jmp .paint
.finish:
    mov cx, [U(edit_query_used)]
    jmp [U(edit_query_result)]
.cancel:
    jmp [U(edit_query_cancel)]

edit_find_commit:
    call edit_find_store
    jc edit_refresh
    jmp edit_find_next

edit_find_store:
    jcxz .previous
    mov [U(edit_find_length)], cx
    mov si, U(ed_chunk)
    mov di, U(edit_find_pattern)
    rep movsb
.previous:
    cmp word [U(edit_find_length)], 1
    ret

edit_find_next:
    mov ax, 1
    jmp edit_find_direction
edit_find_previous:
    mov ax, -1
edit_find_direction:
    mov bp, [U(edit_find_length)]
    test bp, bp
    jz edit_find_prompt
    mov cx, [U(ed_size)]
    sub cx, bp
    jc .missing
    mov dx, cx
    add dx, U(ed_buffer)        ; last possible start position
    inc cx
    mov bx, [U(edit_position)]
.scan:
    test ax, ax
    js .backward
    inc bx
    cmp bx, dx
    jbe .compare
    mov bx, U(ed_buffer)
    jmp .compare
.backward:
    cmp bx, U(ed_buffer)
    jbe .wrap_backward
    dec bx
    cmp bx, dx
    jbe .compare
.wrap_backward:
    mov bx, dx
.compare:
    push cx
    mov cx, bp
    mov si, U(edit_find_pattern)
    mov di, bx
    repe cmpsb
    pop cx
    je .found
    loop .scan
.missing:
    mov word [U(edit_status)], U(edit_find_missing)
    jmp edit_refresh
.found:
    mov [U(edit_position)], bx
    mov word [U(edit_goal)], -1
    mov word [U(edit_status)], U(edit_find_found)
    jmp edit_refresh

edit_line_commit:
    jcxz .cancel
    mov si, U(ed_chunk)
    xor dx, dx
.digit:
    lodsb
    sub al, '0'
    cmp al, 9
    ja .missing
    cmp dx, (ED_BUFFER_CAPACITY+1)/10
    ja .missing
    imul dx, dx, byte 10
    xor ah, ah
    add dx, ax
    loop .digit
    test dx, dx
    jz .missing
    dec dx
    call edit_seek_row
    jc .missing
    mov [U(edit_position)], si
    mov word [U(edit_goal)], -1
    mov word [U(edit_status)], U(edit_line_found)
.cancel:
    jmp edit_refresh
.missing:
    mov word [U(edit_status)], U(edit_line_missing)
    jmp edit_refresh

edit_page_up:
    mov dx, [U(edit_row)]
    sub dx, [U(edit_height)]
    jnc edit_page
    xor dx, dx
    jmp edit_page

edit_page_down:
    mov dx, [U(edit_row)]
    add dx, [U(edit_height)]
edit_page:
    call edit_seek_row
    jmp edit_vertical

; Return the start of zero-based row DX, or the last row with carry set.
edit_seek_row:
    mov si, U(ed_buffer)
    mov cx, [U(ed_size)]
    test dx, dx
    jz .found
.line:
    push si
    call edit_line
    jc .last
    cmp byte [si-1], 10
    jne .last
    add sp, 2
    dec dx
    jnz .line
.found:
    clc
    ret
.last:
    pop si
    stc
    ret
%endif

; Skip CRLF as one byte position when moving across a line boundary.
edit_prev_byte:
    cmp bx, U(ed_buffer)
    je .done
    dec bx
    cmp bx, U(ed_buffer)
    je .done
    cmp word [bx-1], 0x0a0d
    jne .done
    dec bx
.done:
    ret

edit_next_byte:
    cmp bx, [U(edit_end)]
    jne .byte
    mov bx, [U(edit_next)]
    ret
.byte:
    inc bx
    ret

edit_up:
    cmp word [U(edit_row)], 0
    je edit_refresh
    mov si, [U(edit_prev)]
    jmp edit_vertical

edit_down:
    mov si, [U(edit_next)]
    cmp si, [U(edit_end)]
    je edit_refresh
edit_vertical:
    mov ax, [U(edit_goal)]
    cmp ax, -1
    jne .target
    mov ax, [U(edit_column)]
    mov [U(edit_goal)], ax
.target:
    mov cx, U(ed_buffer)
    add cx, [U(ed_size)]
    sub cx, si
    push ax
    call edit_line
    pop ax
    cmp ax, bx
    jbe .column
    mov ax, bx
.column:
    add ax, di
    mov [U(edit_position)], ax
    jmp edit_refresh

; Insert one or two bytes from AX before BX.
edit_insert:
%ifdef CF_COMMAND_OVERLAYS
    call edit_insert_bytes
    jc edit_insert_full
    jmp edit_changed

; Insert CX bytes from AX or from the capture buffer, and record undo.
edit_insert_bytes:
%endif
    mov dx, [U(ed_size)]
    add dx, cx
    cmp dx, [U(edit_limit)]
    ja .full
%ifdef CF_COMMAND_OVERLAYS
    push dx
    mov byte [U(edit_undo_kind)], 1
    mov [U(edit_undo_count)], cx
    call edit_record_undo
    pop dx
%endif
    mov si, U(ed_buffer)
    add si, [U(ed_size)]
    mov [U(ed_size)], dx
    mov di, si
    add di, cx
    mov dx, bx
    add dx, cx
    mov cx, si
    sub cx, bx
    dec si
    dec di
    std
    rep movsb
    cld
%ifdef CF_COMMAND_OVERLAYS
    mov cx, [U(edit_undo_count)]
    cmp cx, 2
    jbe .short
    mov si, U(capture_output)
    mov di, bx
    rep movsb
    jmp .split
.short:
%endif
    mov [bx], al
    cmp al, 10
    je .split
    test ah, ah
    jz .moved
    mov [bx+1], ah
.split:
    mov byte [U(edit_redraw)], 1
.moved:
    mov [U(edit_position)], dx
%ifdef CF_COMMAND_OVERLAYS
    clc
    ret
.full:
    stc
    ret
edit_insert_full:
%else
    jmp edit_changed
.full:
%endif
    mov word [U(edit_status)], U(edit_full)
    jmp edit_refresh

; Remove the range BX..SI, including both bytes of a CRLF if selected.
edit_remove:
    mov ax, si
    sub ax, bx
    jz edit_refresh
%ifdef CF_COMMAND_OVERLAYS
    mov byte [U(edit_undo_kind)], 0
    cmp ax, PIPE_CAPACITY
    ja .forget
    mov byte [U(edit_undo_kind)], 2
    mov [U(edit_undo_count)], ax
    cmp ax, 2
    ja .save_range
    mov dl, [bx]
    cmp ax, 2
    jb .save_short
    mov dh, [bx+1]
.save_short:
    mov [U(edit_undo_bytes)], dx
    jmp .record
.save_range:
    ; Interactive editors can borrow the idle pipeline capture buffer.
    push si
    mov si, bx
    mov di, U(capture_output)
    mov cx, ax
    rep movsb
    pop si
.record:
    call edit_record_undo
.forget:
%endif
    cmp bx, [U(edit_start)]
    jb .join
    cmp si, [U(edit_end)]
    jbe .compact
.join:
    mov byte [U(edit_redraw)], 1
.compact:
    mov di, bx
    mov cx, U(ed_buffer)
    add cx, [U(ed_size)]
    sub cx, si
    sub [U(ed_size)], ax
    rep movsb
    mov [U(edit_position)], bx
edit_changed:
    mov byte [U(ed_dirty)], 1
    mov byte [U(edit_line_dirty)], 1
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [U(edit_replaying)], 0
    je edit_refresh
    mov byte [U(edit_replaying)], 0
    mov ax, [U(edit_restore_caret)]
    mov [U(edit_position)], ax
    mov al, [U(edit_restore_dirty)]
    mov [U(ed_dirty)], al
%endif
    jmp edit_refresh

%ifdef CF_COMMAND_OVERLAYS
edit_record_undo:
    mov [U(edit_undo_at)], bx
    mov dx, [U(edit_position)]
    mov [U(edit_undo_caret)], dx
    mov dl, [U(ed_dirty)]
    mov [U(edit_undo_dirty)], dl
    ret

; Swap a replacement byte in place, preserving the cursor and undo state.
edit_replace_byte:
    cmp al, [bx]
    je edit_refresh
    mov byte [U(edit_undo_kind)], 3
    call edit_record_undo
    xchg al, [bx]
    mov [U(edit_undo_bytes)], al
    jmp edit_changed

edit_undo:
    cmp byte [U(edit_undo_kind)], 0
    je edit_refresh
    mov byte [U(edit_replaying)], 1
    mov word [U(edit_goal)], -1
    mov ax, [U(edit_undo_caret)]
    mov [U(edit_restore_caret)], ax
    mov al, [U(edit_undo_dirty)]
    mov [U(edit_restore_dirty)], al
    mov bx, [U(edit_undo_at)]
    cmp byte [U(edit_undo_kind)], 4
    je vi_undo_substitute
    cmp byte [U(edit_undo_kind)], 3
    je .replace
    mov cx, [U(edit_undo_count)]
    cmp byte [U(edit_undo_kind)], 1
    jne .insert
    mov si, bx
    add si, cx
    jmp edit_remove
.insert:
    mov ax, [U(edit_undo_bytes)]
    cmp cx, 2
    je .restore
    xor ah, ah
.restore:
    jmp edit_insert
.replace:
    mov al, [U(edit_undo_bytes)]
    jmp edit_replace_byte
%include "vi.inc"
%endif

; Keep a bare CR as a display byte. Only CRLF is a line ending.
edit_line:
    mov di, si
    xor bx, bx
    call next_text_line
    jc .done
    cmp byte [si-1], 13
    jne .line
    inc bx
.line:
    clc
.done:
    ret

edit_locate:
    mov si, U(ed_buffer)
    mov [U(edit_prev)], si
    mov cx, [U(ed_size)]
    xor dx, dx
.line:
    call edit_line
    jc .found
    cmp [U(edit_position)], si
    jb .found
    cmp byte [si-1], 10
    jne .found
    mov [U(edit_prev)], di
    inc dx
    jmp .line
.found:
    mov [U(edit_row)], dx
    mov [U(edit_start)], di
    mov [U(edit_next)], si
    add bx, di
    mov [U(edit_end)], bx
    mov ax, [U(edit_position)]
    cmp ax, bx
    jbe .column
    mov ax, bx
    mov [U(edit_position)], ax
.column:
    sub ax, di
    mov [U(edit_column)], ax
    ret

edit_viewport:
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [U(desk_editing)], 0
    je .terminal
    mov ax, DESK_EDIT_WIDTH+1
    mov dx, DESK_EDIT_ROWS+1
    jmp .measure
.terminal:
%endif
    sys SYS_TERMSIZE
.measure:
    cmp ax, [U(edit_term_width)]
    jne .resize
    cmp dx, [U(edit_term_height)]
    je .scroll
.resize:
    mov [U(edit_term_width)], ax
    mov [U(edit_term_height)], dx
    cmp ax, 2
    jae .max_width
    mov ax, 2
.max_width:
    cmp ax, 160
    jbe .height
    mov ax, 160
.height:
    dec ax                      ; Avoid automatic wrap in the last column.
    mov [U(edit_width)], ax
%ifdef CF_COMMAND_OVERLAYS
    xor bx, bx
    cmp byte [U(vi_numbers)], 0
    je .gutter
    cmp ax, byte EDIT_NUMBER_COLUMNS
    jbe .gutter
    mov bx, EDIT_NUMBER_COLUMNS
.gutter:
    mov [U(edit_gutter)], bx
%endif
    cmp dx, 2
    jae .max_height
    mov dx, 2
.max_height:
    cmp dx, 99
    jbe .body
    mov dx, 99
.body:
    dec dx                      ; Reserve one row for status.
    mov [U(edit_height)], dx
    mov byte [U(edit_redraw)], 1
.scroll:
    mov di, U(edit_top)
    mov ax, [U(edit_row)]
    mov dx, [U(edit_height)]
    call .axis
    mov di, U(edit_left)
    mov ax, [U(edit_column)]
    mov dx, [U(edit_width)]
%ifdef CF_COMMAND_OVERLAYS
    sub dx, [U(edit_gutter)]
%endif
.axis:
    cmp ax, [di]
    jb .shift
    sub ax, [di]
    cmp ax, dx
    jb .done
    sub ax, dx
    inc ax
    add ax, [di]
.shift:
    mov [di], ax
    mov byte [U(edit_redraw)], 1
.done:
    ret

edit_render:
    say edit_home
    mov si, U(ed_buffer)
    mov cx, [U(ed_size)]
    mov dx, [U(edit_top)]
.skip:
    test dx, dx
    jz .body
    call edit_line
    dec dx
    jmp .skip
.body:
    mov ax, [U(edit_height)]
%ifdef CF_COMMAND_OVERLAYS
    mov bp, [U(edit_top)]
%endif
.line:
    call edit_line
    jc .done
    push ax
    push si
    push cx
    call edit_write_row
%ifdef CF_COMMAND_OVERLAYS
    inc bp
%endif
    say edit_line_finish
    pop cx
    pop si
    pop ax
    dec ax
    jnz .line
.done:
    say edit_erase_tail
    mov word [U(edit_painted_status)], 0
    ret

edit_render_row:
    mov ax, [U(edit_row)]
    sub ax, [U(edit_top)]
    inc ax
    mov di, 1
    call edit_goto
    mov di, [U(edit_start)]
    mov bx, [U(edit_end)]
    sub bx, di
%ifdef CF_COMMAND_OVERLAYS
    mov bp, [U(edit_row)]
%endif
    call edit_write_row
    say edit_erase_line
    ret

; Show the visible part of DI/BX. Render tabs and control bytes without
; letting file content move the terminal cursor.
edit_write_row:
%ifdef CF_COMMAND_OVERLAYS
    cmp word [U(edit_gutter)], 0
    je .text
    call edit_write_number
.text:
%endif
    call edit_build_row
    test bx, bx
    jz .done
    mov dx, U(ed_chunk)
    jmp write_bytes
.done:
    ret

%ifdef CF_COMMAND_OVERLAYS
; BP is the zero-based file row for both full and single-line redraws.
edit_write_number:
    pusha
    mov di, U(edit_number_text)
    mov ax, '  '
    mov cx, EDIT_NUMBER_COLUMNS/2
    rep stosw
    sub di, 3
    mov ax, bp
    inc ax
    mov bx, 10
.digit:
    xor dx, dx
    div bx
    add dl, '0'
    mov [di], dl
    dec di
    test ax, ax
    jnz .digit
    mov dx, U(edit_number_text)
    mov bx, EDIT_NUMBER_COLUMNS
    call write_bytes
    popa
    ret
%endif

edit_build_row:
    mov si, di
    mov ax, [U(edit_left)]
    cmp bx, ax
    jbe .done
    add si, ax
    sub bx, ax
    mov cx, [U(edit_width)]
%ifdef CF_COMMAND_OVERLAYS
    sub cx, [U(edit_gutter)]
%endif
    cmp bx, cx
    jbe .copy
    mov bx, cx
.copy:
    mov cx, bx
    mov di, U(ed_chunk)
.char:
    lodsb
    call edit_display_byte
    stosb
    loop .char
    ret
.done:
    xor bx, bx
    ret

edit_display_byte:
    cmp al, 9
    jne .printable
    mov al, ' '
    ret
.printable:
    cmp al, 32
    jb .dot
    cmp al, 126
    jbe .done
.dot:
    mov al, '.'
.done:
    ret

edit_render_status:
    mov si, [U(edit_status)]
    cmp si, [U(edit_painted_status)]
    je .done
    mov [U(edit_painted_status)], si
    mov ax, [U(edit_height)]
    inc ax
    mov di, 1
    push si
    call edit_goto
    pop si
    mov dx, si
    xor bx, bx
.count:
    cmp bx, [U(edit_width)]
    jae .show
    cmp byte [si+bx], 0
    je .show
    inc bx
    jmp .count
.show:
    call write_bytes
    say edit_erase_line
.done:
    ret

; AX and DI are one-based row and column.
edit_goto:
    push ax
    say edit_csi
    pop ax
    call print_number
    mov al, ';'
    call print_char
    mov ax, di
    call print_number
    mov al, 'H'
    jmp print_char

edit_usage db "usage: edit "
%ifdef CF_COMMAND_OVERLAYS
           db "[-p] "
%endif
           db "FILE",13,10,0
edit_keys db "Ctrl-W Save  Ctrl-X Exit"
%ifdef CF_COMMAND_OVERLAYS
          db "  Ctrl-K Cut  Ctrl-U Paste  Ctrl-F Find  Ctrl-N Next",0
pico_keys db "Ctrl-O Save  Ctrl-X Exit  Ctrl-W Find  Ctrl-K Cut  Ctrl-U Paste",0
edit_default_keys dw U(edit_keys)
edit_cut_saved db "Line cut",0
edit_cut_error db "Cannot cut this line",0
edit_paste_saved db "Line pasted",0
edit_paste_empty db "No cut line",0
EDIT_NUMBER_COLUMNS equ 8
edit_save_label db "Save: ",0
edit_find_label db "Find: ",0
edit_find_found db "Found",0
edit_find_missing db "No match",0
edit_line_label db "Line: ",0
edit_line_found db "Line selected",0
edit_line_missing db "No such line",0
%else
          db 0
%endif
edit_discard db "Ctrl-X Discard unsaved changes",0
edit_saved db "Saved",0
edit_error db "Cannot save file",0
edit_full db "Buffer full",0
edit_clear db 27,"[2J"
edit_home db 27,"[H",0
edit_erase_line db 27,"[K",0
edit_line_finish db 27,"[K",13,10,0
edit_erase_tail db 27,"[J",0
edit_csi db 27,"[",0

; Share the compiler's scratch space with ed. The display row uses the
; first 159 bytes of ed_chunk and the screen editor state follows it.
edit_row_bytes equ 159
edit_state equ ed_chunk+edit_row_bytes
edit_position equ edit_state
edit_newline equ edit_position+2
edit_goal equ edit_newline+2
edit_status equ edit_goal+2
edit_painted_status equ edit_status+2
edit_term_width equ edit_painted_status+2
edit_term_height equ edit_term_width+2
edit_width equ edit_term_height+2
edit_height equ edit_width+2
edit_row equ edit_height+2
edit_column equ edit_row+2
edit_start equ edit_column+2
edit_end equ edit_start+2
edit_prev equ edit_end+2
edit_next equ edit_prev+2
edit_top equ edit_next+2
edit_left equ edit_top+2
edit_confirm equ edit_left+2
edit_redraw equ edit_confirm+1
edit_line_dirty equ edit_redraw+1
%ifdef CF_COMMAND_OVERLAYS
EDIT_FIND_MAX equ 63
edit_query_used equ edit_line_dirty+1
edit_query_label equ edit_query_used+2
edit_query_result equ edit_query_label+2
edit_query_cancel equ edit_query_result+2
edit_find_length equ edit_query_cancel+2
edit_find_pattern equ edit_find_length+2
edit_undo_at equ edit_find_pattern+EDIT_FIND_MAX
edit_undo_count equ edit_undo_at+2
edit_undo_bytes equ edit_undo_count+2
edit_undo_caret equ edit_undo_bytes+2
edit_restore_caret equ edit_undo_caret+2
edit_undo_kind equ edit_restore_caret+2
edit_undo_dirty equ edit_undo_kind+1
edit_restore_dirty equ edit_undo_dirty+1
edit_replaying equ edit_restore_dirty+1
edit_gutter equ edit_replaying+1
vi_numbers equ edit_gutter+2
edit_number_text equ vi_numbers+1
edit_state_bytes equ edit_number_text+EDIT_NUMBER_COLUMNS-edit_state
%else
edit_state_bytes equ edit_line_dirty+1-edit_state
%endif
