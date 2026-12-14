; Modal commands share the full-screen editor's buffer and rendering.
cmd_vi:
    xor ax, ax                ; No starting line requested.
    mov [U(vi_tag_open)], al
    cmp word [si], '-t'
    jne .line
    cmp byte [si+2], ' '
    jbe vi_open_tag
.line:
    cmp byte [si], '+'
    jne .open
    inc si
    cmp byte [si], ' '
    jbe .last
    call parse_line_count.number
    jc vi_usage_message
    jmp short .open
.last:
    call skip_spaces
    mov ax, -1
.open:
    call vi_start
    jmp edit_open_command

vi_start:
    mov [U(vi_count)], ax
    mov byte [U(vi_mode)], 1
    mov byte [U(vi_pending)], 0
    mov byte [U(vi_backwards)], 0
    mov byte [U(vi_find_motion)], 0
    mov word [U(vi_yank_length)], 0
    mov word [U(vi_scroll_rows)], 0
    ret

vi_usage_message:
    say vi_usage
    mov ax, 1
    ret

%include "vi-tags.inc"

vi_dispatch:
    mov word [U(edit_status)], U(vi_normal_keys)
    mov bl, [U(vi_pending)]
    mov byte [U(vi_pending)], 0
    cmp bl, 'r'
    je vi_replace_byte
    cmp bl, 'f'
    je vi_find_character
    cmp bl, 'd'
    jne .yank
    cmp al, 'd'
    je vi_delete_line
.yank:
    cmp bl, 'y'
    jne .key
    cmp al, 'y'
    je vi_yank_line
.key:
    cmp al, '0'
    jb .run
    cmp al, '9'
    ja .run
    mov dx, [U(vi_count)]
    cmp al, '0'
    jne .digit
    test dx, dx
    jz .run
.digit:
    cmp dx, 999
    ja .limit
    imul dx, dx, byte 10
    sub al, '0'
    xor ah, ah
    add dx, ax
    jmp .remember
.limit:
    mov dx, 9999
.remember:
    mov [U(vi_count)], dx
    jmp edit_wait
.run:
    xor dx, dx
    xchg dx, [U(vi_count)]
    mov bl, al
    xor bh, bh
    mov si, U(vi_commands)
.lookup:
    lodsb
    test al, al
    jz edit_refresh
    cmp al, bl
    je .dispatch
    add si, 2
    jmp .lookup
.dispatch:
    jmp [si]

vi_commands:
    db 'h'
    dw U(vi_left)
    db KEY_LEFT
    dw U(vi_left)
    db 'j'
    dw U(vi_down)
    db KEY_DOWN
    dw U(vi_down)
    db 'k'
    dw U(vi_up)
    db KEY_UP
    dw U(vi_up)
    db 'l'
    dw U(vi_right)
    db KEY_RIGHT
    dw U(vi_right)
    db '0'
    dw U(vi_home)
    db KEY_HOME
    dw U(vi_home)
    db '$'
    dw U(vi_end)
    db '^'
    dw U(vi_first_nonblank)
    db 'w'
    dw U(vi_next_word)
    db 'b'
    dw U(vi_previous_word)
    db 'e'
    dw U(vi_word_end)
    db 'f'
    dw U(vi_find_pending)
    db 'F'
    dw U(vi_find_pending)
    db ';'
    dw U(vi_find_repeat)
    db ','
    dw U(vi_find_reverse_direction)
    db 'G'
    dw U(vi_last_line)
    db KEY_END
    dw U(vi_end)
    db 'i'
    dw U(vi_insert)
    db 'a'
    dw U(vi_append)
    db 'I'
    dw U(vi_insert_start)
    db 'A'
    dw U(vi_insert_end)
    db 'o'
    dw U(vi_open_line)
    db 'O'
    dw U(vi_open_above)
    db 'J'
    dw U(vi_join_line)
    db 'x'
    dw U(vi_delete_byte)
    db 'D'
    dw U(vi_delete_to_end)
    db 'r'
    dw U(vi_pending_replace)
    db 'd'
    dw U(vi_pending_delete)
    db 'y'
    dw U(vi_pending_yank)
    db 'p'
    dw U(vi_put_after)
    db 'P'
    dw U(vi_put_before)
    db 'u'
    dw U(edit_undo)
    db '/'
    dw U(vi_search)
    db '?'
    dw U(vi_search_backward)
    db 'n'
    dw U(vi_find_again)
    db 'N'
    dw U(vi_find_reverse)
    db ':'
    dw U(vi_command_line)
    db KEY_PAGE_UP
    dw U(edit_page_up)
    db KEY_PAGE_DOWN
    dw U(edit_page_down)
    db 2
    dw U(edit_page_up)
    db 6
    dw U(edit_page_down)
    db 4
    dw U(vi_scroll_down)
    db 21
    dw U(vi_scroll_up)
    db 0

vi_left:
    call vi_count_one
    mov bx, [U(edit_position)]
    sub bx, dx
    jae .check
    xor bx, bx
.check:
    cmp bx, [U(edit_start)]
    jae vi_move
    mov bx, [U(edit_start)]
    jmp vi_move

vi_right:
    mov bx, [U(edit_position)]
    cmp bx, [U(edit_end)]
    jae edit_refresh
    call vi_count_one
    add bx, dx
    jc .last
    cmp bx, [U(edit_end)]
    jb vi_move
.last:
    mov bx, [U(edit_end)]
    dec bx
    jmp vi_move

vi_count_one:
    test dx, dx
    jnz .done
    inc dx
.done:
    ret

vi_find_pending:
    mov [U(vi_find_request)], bl
    mov [U(vi_count)], dx
    mov byte [U(vi_pending)], 'f'
    jmp edit_wait

vi_find_character:
    xor dx, dx
    xchg dx, [U(vi_count)]
    cmp al, 9
    je .record
    cmp al, 32
    jb edit_refresh
    cmp al, 126
    ja edit_refresh
.record:
    mov [U(vi_find_byte)], al
    mov al, [U(vi_find_request)]
    mov [U(vi_find_motion)], al
    jmp vi_find_scan

vi_find_reverse_direction:
    mov al, [U(vi_find_motion)]
    test al, al
    jz edit_refresh
    xor al, 0x20              ; The two directions differ only in case.
    jmp vi_find_scan

vi_find_repeat:
    mov al, [U(vi_find_motion)]
    test al, al
    jz edit_refresh
vi_find_scan:
    call vi_count_one
    mov bx, [U(edit_position)]
    mov cl, [U(vi_find_byte)]
    cmp al, 'F'
    je .backward
.forward:
    inc bx
    cmp bx, [U(edit_end)]
    jae edit_refresh
    cmp [bx], cl
    jne .forward
    dec dx
    jnz .forward
    jmp vi_move
.backward:
    cmp bx, [U(edit_start)]
    jbe edit_refresh
    dec bx
    cmp [bx], cl
    jne .backward
    dec dx
    jnz .backward
    jmp vi_move

vi_home:
    mov bx, [U(edit_start)]
    jmp vi_move

vi_end:
    mov bx, [U(edit_end)]
vi_move:
    mov word [U(edit_goal)], -1
    jmp edit_wait.move

vi_next_word:
    call vi_word_position
    cmp bx, dx
    jae edit_refresh
    call vi_word_class
    mov cl, al
    call vi_word_run
    jc edit_refresh
    jmp vi_skip_word_space

vi_word_end:
    call vi_word_position
    inc bx
vi_skip_word_space:
    xor cl, cl
    call vi_word_run
    jc edit_refresh
    cmp ch, 'e'
    jne vi_move
    mov cl, al
    call vi_word_run
    dec bx
    jmp vi_move

vi_previous_word:
    call vi_word_position
.space:
    cmp bx, U(ed_buffer)
    jbe vi_move
    dec bx
    call vi_word_class
    test al, al
    jz .space
    mov cl, al
.run:
    cmp bx, U(ed_buffer)
    je vi_move
    dec bx
    call vi_word_class
    cmp al, cl
    je .run
    inc bx
    jmp vi_move

vi_word_position:
    mov ch, bl
    mov bx, [U(edit_position)]
    mov dx, U(ed_buffer)
    add dx, [U(ed_size)]
    ret

; Advance to the first byte outside class CL, with carry at EOF.
vi_word_run:
    cmp bx, dx
    jae .end
    call vi_word_class
    cmp al, cl
    jne .next_class
    inc bx
    jmp vi_word_run
.next_class:
    clc
    ret
.end:
    stc
    ret

vi_word_class:
    mov al, [bx]
    cmp al, ' '
    jbe .blank
    call cc_id_char
    mov al, 1
    adc al, 0
    ret
.blank:
    xor ax, ax
    ret

vi_up:
    test dx, dx
    jz edit_up
    neg dx
    jmp vi_move_rows

vi_down:
    test dx, dx
    jz edit_down
vi_move_rows:
    add dx, [U(edit_row)]
    jns .seek
    xor dx, dx
.seek:
    call edit_seek_row
    jmp edit_vertical

vi_scroll_up:
    call vi_scroll_count
    neg dx
    jmp vi_scroll_view

vi_scroll_down:
    call vi_scroll_count
vi_scroll_view:
    mov ax, [U(edit_top)]
    add ax, dx
    jns .update
    xor ax, ax
.update:
    mov [U(edit_top)], ax
    mov byte [U(edit_redraw)], 1
    jmp vi_move_rows

vi_scroll_count:
    test dx, dx
    jz .default
    mov [U(vi_scroll_rows)], dx
    ret
.default:
    mov dx, [U(vi_scroll_rows)]
    test dx, dx
    jnz .done
    mov dx, [U(edit_height)]
    shr dx, 1
    jmp vi_count_one
.done:
    ret

vi_last_line:
    test dx, dx
    jz .last
    dec dx
    call edit_seek_row
    jc .last
    mov bx, si
    mov dx, U(ed_buffer)
    add dx, [U(ed_size)]
    cmp bx, dx
    je .last
    jmp vi_skip_indent
.last:
    mov bx, U(ed_buffer)
    add bx, [U(ed_size)]
    cmp bx, U(ed_buffer)
    je vi_move
    cmp byte [bx-1], 10
    jne .start
    dec bx
.start:
    mov dx, bx
.previous:
    cmp bx, U(ed_buffer)
    je vi_skip_indent
    cmp byte [bx-1], 10
    je vi_skip_indent
    dec bx
    jmp .previous

vi_first_nonblank:
    mov bx, [U(edit_start)]
    mov dx, [U(edit_end)]
vi_skip_indent:
    cmp bx, dx
    jae vi_move
    cmp byte [bx], ' '
    je .skip
    cmp byte [bx], 9
    jne vi_move
.skip:
    inc bx
    jmp vi_skip_indent

vi_clamp_cursor:
    cmp byte [U(vi_mode)], 1
    jne .done
    mov ax, [U(edit_end)]
    cmp ax, [U(edit_start)]
    je .done
    cmp ax, [U(edit_position)]
    jne .done
    dec word [U(edit_position)]
    dec word [U(edit_column)]
.done:
    ret

vi_leave_insert:
    mov byte [U(vi_mode)], 1
    mov word [U(edit_status)], U(vi_normal_keys)
    mov dx, 1
    jmp vi_left

vi_append:
    mov bx, [U(edit_position)]
    cmp bx, [U(edit_end)]
    jae vi_insert_at
    inc bx
    jmp vi_insert_at

vi_insert_start:
    mov bx, [U(edit_start)]
    jmp vi_insert_at

vi_insert_end:
    mov bx, [U(edit_end)]
    jmp vi_insert_at

vi_insert:
    mov bx, [U(edit_position)]
vi_insert_at:
    call vi_insert_mode
    jmp vi_move

vi_open_line:
    call vi_insert_mode
    mov word [U(edit_goal)], -1
    mov bx, [U(edit_end)]
    jmp edit_wait.newline

vi_open_above:
    mov bx, [U(edit_start)]
    push bx
    call vi_line_ending
    mov cx, dx
    call edit_insert_bytes
    pop bx
    jc edit_insert_full
    mov [U(edit_position)], bx
    mov word [U(edit_goal)], -1
    call vi_insert_mode
    jmp edit_changed

vi_insert_mode:
    mov byte [U(vi_mode)], 2
    mov word [U(edit_status)], U(vi_insert_keys)
    ret

; Join through the following line's leading blanks. The splice keeps the
; original line ending and indentation together in one undo record.
vi_join_line:
    mov si, [U(edit_next)]
    mov dx, U(ed_buffer)
    add dx, [U(ed_size)]
    cmp si, dx
    jae edit_refresh
.skip:
    cmp si, dx
    jae .last
    mov al, [si]
    cmp al, ' '
    je .advance
    cmp al, 9
    jne .body
.advance:
    inc si
    jmp .skip
.last:
    xor al, al
.body:
    mov bx, [U(edit_end)]
    mov dx, si
    sub dx, bx
    cmp dx, PIPE_CAPACITY
    ja .too_long
    xor cx, cx
    cmp bx, [U(edit_start)]
    je .join
    cmp al, ' '
    jbe .join
    cmp byte [bx-1], ' '
    jbe .join
    mov byte [U(root_buffer_a)], ' '
    inc cx
.join:
    mov word [U(edit_goal)], -1
    jmp vi_splice_range
.too_long:
    mov ax, U(vi_join_too_long)
    jmp edit_write.status

vi_join_too_long db "Join exceeds the 512-byte undo buffer",0

vi_delete_byte:
    mov word [U(edit_goal)], -1
    mov bx, [U(edit_position)]
    cmp bx, [U(edit_end)]
    jae edit_refresh
    call vi_count_one
    mov si, bx
    add si, dx
    jc .last
    cmp si, [U(edit_end)]
    jbe edit_remove
.last:
    mov si, [U(edit_end)]
    jmp edit_remove

vi_delete_to_end:
    mov word [U(edit_goal)], -1
    mov bx, [U(edit_position)]
    jmp vi_delete_byte.last

vi_pending_delete:
    mov byte [U(vi_pending)], 'd'
    jmp edit_wait

vi_pending_yank:
    mov byte [U(vi_pending)], 'y'
    jmp edit_wait

vi_pending_replace:
    mov byte [U(vi_pending)], 'r'
    jmp edit_wait

vi_replace_byte:
    cmp al, 9
    je .apply
    cmp al, 32
    jb edit_refresh
    cmp al, 126
    ja edit_refresh
.apply:
    mov bx, [U(edit_position)]
    cmp bx, [U(edit_end)]
    jae edit_refresh
    mov word [U(edit_goal)], -1
    jmp edit_replace_byte

vi_delete_line:
    call vi_copy_line
edit_remove_current_line:
    mov word [U(edit_goal)], -1
    mov bx, [U(edit_start)]
    mov si, [U(edit_next)]
    jmp edit_remove

edit_cut_line:
    call vi_copy_line
    jc .failed
    mov word [U(edit_status)], U(edit_cut_saved)
    jmp edit_remove_current_line
.failed:
    mov word [U(edit_status)], U(edit_cut_error)
    jmp edit_refresh

vi_yank_line:
    call vi_copy_line
    mov ax, U(vi_yanked)
    jnc .status
    mov ax, U(vi_yank_failed)
.status:
    mov [U(edit_status)], ax
    jmp edit_refresh

; The interactive editor can use the idle pipeline input buffer as a
; line register. Copy through the existing terminator when possible.
vi_copy_line:
    mov si, [U(edit_start)]
    mov cx, [U(edit_next)]
    cmp cx, si
    je .unavailable
    xor dx, dx
    cmp cx, [U(edit_end)]
    jne .length
    call vi_line_ending
.length:
    sub cx, si
    add dx, cx
    cmp dx, PIPE_CAPACITY-2
    ja .unavailable
    mov [U(vi_yank_length)], dx
    mov di, U(pipe_input)
    sub dx, cx
    rep movsb
    call vi_store_ending
    clc
    ret
.unavailable:
    stc
    ret

vi_line_ending:
    mov ax, [U(edit_newline)]
    mov dx, 1
    test ah, ah
    jz .done
    inc dx
.done:
    ret

vi_store_ending:
    test dx, dx
    jz .done
    stosb
    cmp dx, 2
    jne .done
    mov al, ah
    stosb
.done:
    ret

vi_put_before:
    mov bx, [U(edit_start)]
    xor dx, dx
    jmp vi_put_line

edit_paste_line:
    cmp word [U(vi_yank_length)], 0
    je .empty
    mov word [U(edit_status)], U(edit_paste_saved)
    jmp vi_put_before
.empty:
    mov word [U(edit_status)], U(edit_paste_empty)
    jmp edit_refresh

vi_put_after:
    call vi_after_line
    jmp vi_put_line

; Return the insertion point and any separator needed after the current line.
vi_after_line:
    mov bx, [U(edit_next)]
    xor dx, dx
    cmp bx, [U(edit_end)]
    jne .ready
    cmp bx, U(ed_buffer)
    je .ready
    cmp byte [bx-1], 10
    je .ready
    ; Separate the pasted line from a current line without a terminator.
    jmp vi_line_ending
.ready:
    ret

vi_put_line:
    mov cx, [U(vi_yank_length)]
    jcxz .empty
    mov si, [U(ed_size)]
    add si, cx
    add si, dx
    cmp si, [U(edit_limit)]
    ja edit_insert_full
    mov si, bx
    add si, dx
    push si
    mov di, U(capture_output)
    call vi_store_ending
    mov si, U(pipe_input)
    rep movsb
    jmp vi_insert_capture
.empty:
    mov word [U(edit_status)], U(vi_nothing_yanked)
    jmp edit_refresh

; Read into the unused tail first, keeping the yank and undo buffers intact
; until the entire insertion is known to fit.
vi_read_file:
    mov di, U(ed_buffer)
    add di, [U(ed_size)]
    mov cx, [U(edit_limit)]
    sub cx, [U(ed_size)]
    cmp cx, PIPE_CAPACITY
    jbe .read
    mov cx, PIPE_CAPACITY
.read:
    call read_small_file
    jc .failed
    jcxz .empty
    xor bp, bp
    cmp byte [di-1], 10
    je .prefix
    call vi_line_ending
    mov bp, dx
.prefix:
    mov si, di
    sub si, cx
    call vi_after_line
    mov di, cx
    add di, dx
    add di, bp
    cmp di, PIPE_CAPACITY
    ja edit_insert_full
    add di, [U(ed_size)]
    cmp di, [U(edit_limit)]
    ja edit_insert_full
    mov di, bx
    add di, dx
    push di
    mov di, U(capture_output)
    call vi_store_ending
    rep movsb
    mov dx, bp
    mov ax, [U(edit_newline)]
    call vi_store_ending
    jmp vi_insert_capture
.failed:
    jnz edit_insert_full
    mov ax, U(vi_read_failed)
    jmp edit_write.status
.empty:
    mov ax, U(vi_read_empty)
    jmp edit_write.status

vi_insert_capture:
    mov cx, di
    sub cx, U(capture_output)
    mov ax, [U(capture_output)]
    call edit_insert_bytes
    pop dx
    jc edit_insert_full
    mov [U(edit_position)], dx
    mov word [U(edit_goal)], -1
    jmp edit_changed

vi_search:
    xor bx, bx
    mov ax, U(vi_search_label)
    jmp vi_find_prompt
vi_search_backward:
    mov bl, 1
    mov ax, U(vi_search_reverse_label)
vi_find_prompt:
    mov [U(vi_search_request)], bl
    mov dx, U(vi_find_commit)
    mov cx, U(edit_refresh)
    jmp edit_query

vi_find_commit:
    call edit_find_store
    jc edit_refresh
    mov al, [U(vi_search_request)]
    mov [U(vi_backwards)], al
vi_find_again:
    cmp byte [U(vi_backwards)], 0
    je edit_find_next
    jmp edit_find_previous
vi_find_reverse:
    cmp byte [U(vi_backwards)], 0
    je edit_find_previous
    jmp edit_find_next

vi_command_line:
    mov ax, U(vi_command_label)
    mov dx, U(vi_command_run)
    mov cx, U(edit_refresh)
    jmp edit_query

vi_command_run:
    test cx, cx
    jz edit_refresh
    mov ax, [U(ed_chunk)]
    cmp cx, 2
    jb .regular
    cmp ax, 's/'
    je vi_substitute_line
    cmp ax, '%s'
    je vi_substitute_buffer
.regular:
    cmp al, 'w'
    je .write
    cmp al, 'r'
    je .read
    cmp al, 's'
    je .set
    cmp cx, 2
    jne .single
    cmp ax, 'q!'
    je edit_quit.done
.single:
    cmp cx, 1
    jne .number
    cmp al, 'q'
    je .quit
    cmp al, 'x'
    jne .number
    cmp byte [U(ed_dirty)], 0
    je edit_quit.done
.save_quit:
    call editor_save
    jc edit_write.failed
    jmp edit_quit.done
.write:
    mov bx, cx
    mov si, U(ed_chunk)
    mov byte [si+bx], 0
    inc si
    xor dx, dx
    cmp byte [si], 'q'
    jne .target
    inc dx
    inc si
.target:
    cmp byte [si], '!'
    jne .path
    or dl, 2
    inc si
.path:
    cmp byte [si], ' '
    ja .number
    call skip_spaces
    cmp byte [si], 0
    jne .copy
    test dl, 1
    jnz .save_quit
    jmp edit_write
.copy:
    push dx
    call shell_path_operand
    pop dx
    jc edit_write.failed
    push dx
    and dl, 2
    call edit_write_target
    pop dx
    jc edit_write.failed
    test dl, 1
    jnz edit_quit.done
    mov si, U(path_buf)
    mov di, U(ed_path)
    call same
    jne .other_file
    mov byte [U(ed_dirty)], 0
    jmp edit_write.saved
.other_file:
    mov ax, U(vi_copy_saved)
    jmp edit_write.status
.read:
    mov bx, cx
    mov si, U(ed_chunk)
    mov byte [si+bx], 0
    inc si
    cmp byte [si], ' '
    jbe .read_path
    mov bx, U(vi_read_tail)
    call asm_prefix
    jc .bad_command
    cmp byte [si], ' '
    ja .bad_command
.read_path:
    call skip_spaces
    call shell_path_operand
    jc .bad_command
    jmp vi_read_file
.set:
    mov bx, cx
    mov si, U(ed_chunk)
    mov byte [si+bx], 0
    mov bx, U(vi_set_command)
    call asm_prefix
    jc .bad_command
    cmp byte [si], ' '
    ja .bad_command
    call skip_spaces
    mov di, U(vi_set_number)
    call same
    je .number_on
    mov di, U(vi_set_nu)
    call same
    je .number_on
    mov di, U(vi_set_nonumber)
    call same
    je .number_off
    mov di, U(vi_set_nonu)
    call same
    jne .bad_command
.number_off:
    xor al, al
    jmp .number_state
.number_on:
    mov al, 1
.number_state:
    mov [U(vi_numbers)], al
    mov word [U(edit_term_width)], -1
    jmp edit_refresh
.quit:
    cmp byte [U(ed_dirty)], 0
    je edit_quit.done
    mov word [U(edit_status)], U(vi_unsaved)
    jmp edit_refresh
.number:
    sub al, '0'
    cmp al, 9
    jbe edit_line_commit
.bad_command:
    mov word [U(edit_status)], U(vi_bad_command)
    jmp edit_refresh

vi_mode db 0
vi_pending db 0
vi_backwards db 0
vi_search_request db 0
vi_find_request db 0
vi_find_motion db 0
vi_find_byte db 0
vi_yank_length dw 0
vi_count dw 0
vi_scroll_rows dw 0
vi_usage db "usage: vi [+LINE] FILE or vi -t TAG",13,10,0
vi_normal_keys db "Normal  i Insert  :w Save  :q Quit",0
vi_insert_keys db "Insert  Esc Normal",0
vi_command_label db ":",0
vi_search_label db "/",0
vi_search_reverse_label db "?",0
vi_unsaved db "Unsaved changes  :wq Save  :q! Discard",0
vi_bad_command db "Unknown command",0
vi_copy_saved db "Wrote copy",0
vi_yanked db "Line yanked",0
vi_yank_failed db "Cannot yank this line",0
vi_nothing_yanked db "No yanked line",0
vi_read_tail db "ead",0
vi_read_failed db "Cannot read file",0
vi_read_empty db "Empty file",0
vi_set_command db "set",0
vi_set_number db "number",0
vi_set_nu db "nu",0
vi_set_nonumber db "nonumber",0
vi_set_nonu db "nonu",0

%include "vi-substitute.inc"
