; Modal commands share the full-screen editor's buffer and rendering.
cmd_vi:
    mov byte [U(vi_mode)], 1
    mov byte [U(vi_pending)], 0
    jmp edit_open_command

vi_usage_message:
    say vi_usage
    mov ax, 1
    ret

vi_dispatch:
    mov word [U(edit_status)], U(vi_normal_keys)
    mov bl, [U(vi_pending)]
    mov byte [U(vi_pending)], 0
    cmp bl, 'd'
    jne .key
    cmp al, 'd'
    je vi_delete_line
.key:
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
    dw U(edit_down)
    db KEY_DOWN
    dw U(edit_down)
    db 'k'
    dw U(edit_up)
    db KEY_UP
    dw U(edit_up)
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
    db 'x'
    dw U(vi_delete_byte)
    db 'd'
    dw U(vi_pending_delete)
    db 'u'
    dw U(edit_undo)
    db '/'
    dw U(vi_search)
    db 'n'
    dw U(edit_find_next)
    db ':'
    dw U(vi_command_line)
    db KEY_PAGE_UP
    dw U(edit_page_up)
    db KEY_PAGE_DOWN
    dw U(edit_page_down)
    db 0

vi_left:
    mov bx, [U(edit_position)]
    cmp bx, [U(edit_start)]
    jbe edit_refresh
    dec bx
    jmp vi_move

vi_right:
    mov bx, [U(edit_position)]
    inc bx
    cmp bx, [U(edit_end)]
    jae edit_refresh
    jmp vi_move

vi_home:
    mov bx, [U(edit_start)]
    jmp vi_move

vi_end:
    mov bx, [U(edit_end)]
vi_move:
    mov word [U(edit_goal)], -1
    jmp edit_wait.move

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

vi_insert_mode:
    mov byte [U(vi_mode)], 2
    mov word [U(edit_status)], U(vi_insert_keys)
    ret

vi_delete_byte:
    mov word [U(edit_goal)], -1
    mov bx, [U(edit_position)]
    cmp bx, [U(edit_end)]
    jae edit_refresh
    jmp edit_wait.delete

vi_pending_delete:
    mov byte [U(vi_pending)], 'd'
    jmp edit_wait

vi_delete_line:
    mov word [U(edit_goal)], -1
    mov bx, [U(edit_start)]
    mov si, [U(edit_next)]
    jmp edit_remove

vi_search:
    mov ax, U(vi_search_label)
    mov dx, U(edit_find_commit)
    mov cx, U(edit_refresh)
    jmp edit_query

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
    jne .single
    cmp ax, 'q!'
    je edit_quit.done
    cmp ax, 'wq'
    je .save_quit
.single:
    cmp cx, 1
    jne .number
    cmp al, 'w'
    je edit_write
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
.quit:
    cmp byte [U(ed_dirty)], 0
    je edit_quit.done
    mov word [U(edit_status)], U(vi_unsaved)
    jmp edit_refresh
.number:
    sub al, '0'
    cmp al, 9
    jbe edit_line_commit
    mov word [U(edit_status)], U(vi_bad_command)
    jmp edit_refresh

vi_mode db 0
vi_pending db 0
vi_usage db "usage: vi FILE",13,10,0
vi_normal_keys db "Normal  i Insert  :w Save  :q Quit",0
vi_insert_keys db "Insert  Esc Normal",0
vi_command_label db ":",0
vi_search_label db "/",0
vi_unsaved db "Unsaved changes  :wq Save  :q! Discard",0
vi_bad_command db "Unknown command",0
