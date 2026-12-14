; A small ed-style editor for one file. Commands without an
; address act on the current line. Appends end at a line containing ".".
%ifdef CF_COMMAND_OVERLAYS
    %define ED_BUFFER_CAPACITY 5951
%elifdef CF_EXTENDED_IO
    %define ED_BUFFER_CAPACITY 2815
%else
    %define ED_BUFFER_CAPACITY FILE_CAPACITY
%endif
cmd_ed:
    call editor_interactive
    jne .usage
    mov byte [U(ed_path)], 0
    mov word [U(ed_size)], 0
    mov word [U(ed_lines)], 0
    mov word [U(ed_current)], 0
    mov word [U(edit_limit)], FILE_CAPACITY
    mov byte [U(ed_dirty)], 0
    mov byte [U(ed_buffer)], 0
    cmp byte [si], 0
    je ed_prompt
    call editor_path
    jc file_error
    call editor_open
    jc .too_large
    test ax, ax
    jz ed_prompt
    jcxz .terminate
    cmp byte [di-1], 10
    je .terminate
    mov ax, [U(edit_limit)]
    sub ax, 2
    cmp cx, ax
    ja .too_large
    mov ax, 0x0a0d
    stosw
    add word [U(ed_size)], 2
.terminate:
    mov byte [di], 0
    call ed_recount
    mov ax, [U(ed_lines)]
    mov [U(ed_current)], ax
    call ed_size_print
    jmp ed_prompt
.usage:
    say ed_usage
    mov ax, 1
    ret
.too_large:
    say ed_full
    mov ax, 1
    ret

editor_interactive:
    mov al, [U(pipe_input_active)]
    xor ah, ah
    or ax, [U(pipe_stage)]
    or ax, [U(redirect_path)]
    ret

; Remember the resolved path before opening the file or entering the editor.
editor_path:
%ifdef CF_COMMAND_OVERLAYS
    call shell_path_operand
    jc editor_resolve_path.done
editor_resolve_path:
%endif
    call resolve_path
    jc .done
    push si
    mov di, U(ed_path)
    call copy_string
    pop si
    clc
.done:
    ret

; Open the canonical edit path. AX zero means a new file. On success
; CX is the byte count and DI points just past the copied data.
editor_open:
    mov si, U(ed_path)
    mov word [U(edit_limit)], FILE_CAPACITY
%ifdef CF_EXTENDED_IO
    call spool_child_path
    jc .ordinary
    mov word [U(edit_limit)], ED_BUFFER_CAPACITY
    mov si, U(ed_path)
    call spool_stat
    jc .empty
    test ax, ax
    jz .bad
.disk:
    mov cx, ED_BUFFER_CAPACITY
    mov di, U(ed_buffer)
    call read_small_file
    jc .bad
    jmp .loaded
.ordinary:
    mov si, U(ed_path)
%ifdef CF_COMMAND_OVERLAYS
    call stream_open
    jc .buffered
    mov word [U(edit_limit)], ED_BUFFER_CAPACITY
    mov si, U(ed_path)
    jmp .disk
.buffered:
    mov si, U(ed_path)
%endif
%endif
    call open_resolved
    jc .empty
    cmp cx, FILE_CAPACITY
    ja .bad
    mov di, U(ed_buffer)
    push cx
    rep movsb
    pop cx
.loaded:
    mov [U(ed_size)], cx
    mov byte [di], 0
    mov ax, 1
    clc
    ret
.empty:
    xor ax, ax
    mov cx, ax
    mov di, U(ed_buffer)
    mov [di], al
    ret
.bad:
    stc
    ret

ed_prompt:
    say ed_prompt_text
    call readline
    mov si, U(line)
    call skip_spaces
    mov ax, [U(ed_current)]
    cmp byte [si], '/'
    je ed_search
    cmp byte [si], ','
    jne .address
    inc si
    cmp word [si], 'p'
    jne ed_error
    jmp ed_print_all
.address:
    cmp byte [si], '$'
    jne .digits
    mov ax, [U(ed_lines)]
    inc si
    jmp .action
.digits:
    mov dl, [si]
    sub dl, '0'
    cmp dl, 9
    ja .action
    xor ax, ax
.digit:
    imul ax, ax, byte 10
    xor dh, dh
    add ax, dx
    cmp ax, [U(edit_limit)]
    ja ed_error
    inc si
    mov dl, [si]
    sub dl, '0'
    cmp dl, 9
    jbe .digit
.action:
    mov [U(ed_address)], ax
    lodsb
    cmp al, 'p'
    je ed_print
    cmp al, 'n'
    je ed_print_numbered
    cmp al, 0
    je ed_print
    cmp al, 'a'
    je ed_append
    cmp al, 'i'
    je ed_insert
    cmp al, 'd'
    je ed_delete
    cmp al, 'w'
    je ed_write
    cmp al, 'q'
    je ed_quit
    cmp al, 'Q'
    je ok
    cmp al, 'h'
    jne ed_error
    say ed_help
    jmp ed_prompt

ed_error:
    say ed_question
    jmp ed_prompt

; A literal slash address searches forward and wraps at the last line.
ed_search:
    inc si
    cmp byte [si], '/'
    je ed_error
    mov [U(search_term)], si
    mov di, si
.delimiter:
    cmp byte [di], 0
    je ed_error
    cmp byte [di], '/'
    je .pattern
    inc di
    jmp .delimiter
.pattern:
    mov dx, [U(ed_lines)]
    test dx, dx
    jz ed_error
    mov byte [di], 0
    inc di
    push di
    push word [U(ed_current)]
    mov byte [U(grep_flags)], 0
.line:
    mov ax, [U(ed_current)]
    inc ax
    cmp ax, [U(ed_lines)]
    jbe .select
    mov ax, 1
.select:
    mov [U(ed_address)], ax
    call ed_selected
    jc .miss
    mov cx, bx
    sub cx, si
    call contains_text
    jnc .found
    dec dx
    jnz .line
.miss:
    pop word [U(ed_current)]
    pop si
    jmp ed_error
.found:
    add sp, 2
    pop si
    mov ax, [U(ed_current)]
    jmp ed_prompt.action

ed_print_numbered:
    call ed_selected
    jc ed_error
    push si
    push bx
    mov ax, [U(ed_current)]
    call print_number
    mov al, 9
    call print_char
    pop bx
    pop si
    jmp ed_print_range

ed_print:
    call ed_selected
    jc ed_error
ed_print_range:
    mov dx, si
    mov cx, bx
    sub cx, si
    push bx
    call write_span
    pop bx
    cmp byte [bx-1], 10
    je ed_prompt
    say newline
    jmp ed_prompt

ed_print_all:
    mov cx, [U(ed_size)]
    mov dx, U(ed_buffer)
    call write_span
    jmp ed_prompt

ed_append:
    mov ax, [U(ed_address)]
    test ax, ax
    jz .start
    call ed_selected
    jc ed_error
    mov [U(ed_position)], bx
    jmp ed_input
.start:
    mov word [U(ed_position)], U(ed_buffer)
    mov word [U(ed_current)], 0
    jmp ed_input

ed_insert:
    mov ax, [U(ed_address)]
    test ax, ax
    jz ed_append.start
    call ed_selected
    jc ed_error
    mov [U(ed_position)], si
    dec word [U(ed_current)]

ed_input:
    call readline
    cmp word [U(line)], '.'
    je ed_prompt
    ; Copy the input and attach the line ending in edit scratch space.
    mov si, U(line)
    mov di, U(ed_chunk)
    call copy_string
    dec di
    mov ax, 0x0a0d
    stosw
    mov cx, di
    sub cx, U(ed_chunk)
    mov bx, [U(ed_position)]
    mov ax, [U(ed_size)]
    add ax, cx
    cmp ax, [U(edit_limit)]
    ja .full
    mov [U(ed_chunk_size)], cx
    ; Insert before BX, moving the old suffix (and terminator) backwards.
    mov si, U(ed_buffer)
    add si, [U(ed_size)]
    mov di, si
    add di, cx
    mov cx, si
    sub cx, bx
    inc cx
    std
    rep movsb
    cld
    mov di, bx
    mov si, U(ed_chunk)
    mov cx, [U(ed_chunk_size)]
    add [U(ed_size)], cx
    rep movsb
    mov [U(ed_position)], di
    inc word [U(ed_current)]
    inc word [U(ed_lines)]
    mov byte [U(ed_dirty)], 1
    jmp ed_input
.full:
    say ed_full
    jmp ed_prompt

ed_delete:
    call ed_selected
    jc ed_error
    mov di, si
    mov si, bx
    mov cx, U(ed_buffer)
    add cx, [U(ed_size)]
    sub cx, bx
    inc cx
    mov ax, bx
    sub ax, di
    sub [U(ed_size)], ax
    rep movsb
    dec word [U(ed_lines)]
    mov ax, [U(ed_current)]
    cmp ax, [U(ed_lines)]
    jbe .mark
    dec word [U(ed_current)]
.mark:
    mov byte [U(ed_dirty)], 1
    jmp ed_prompt

ed_write:
    mov byte [U(ed_write_quit)], 0
    cmp byte [si], 'q'
    jne .path
    inc si
    mov byte [U(ed_write_quit)], 1
.path:
    call skip_spaces
    cmp byte [si], 0
    je .saved_name
    call editor_path
    jc ed_error
.saved_name:
    call editor_save
    jc ed_error
    call ed_size_print
    cmp byte [U(ed_write_quit)], 0
    jne ok
    jmp ed_prompt

editor_save:
    cmp byte [U(ed_path)], 0
    je .failed
%ifdef CF_EXTENDED_IO
    mov si, U(ed_path)
    call spool_target_path
    jc .ram
    mov bx, [U(ed_size)]
    mov cx, SPOOL_REPLACE
    mov si, U(ed_buffer)
    call spool_write_buffer
    jz .saved
    jmp .failed
.ram:
    cmp word [U(ed_size)], FILE_CAPACITY
    ja .failed
%endif
    sys SYS_TMP_READ
    mov [U(tmp_revision)], ax
    mov byte [U(tmp_dirty)], 0
    mov si, U(ed_path)
    call update_file
    jc .failed
    call mark_file_changed
    mov byte [di+FILE_KIND], FS_TEXT
    mov cx, [U(ed_size)]
    mov [di+FILE_LENGTH], cx
    add di, FILE_DATA
    mov si, U(ed_buffer)
    rep movsb
    mov byte [di], 0
    cmp byte [U(tmp_dirty)], 0
    je .saved
    mov byte [U(tmp_dirty)], 0
    mov bx, [U(tmp_revision)]
    sys SYS_TMP_COMMIT
    test ax, ax
    jnz .failed
.saved:
    mov byte [U(ed_dirty)], 0
    clc
    ret
.failed:
    stc
    ret

ed_quit:
    cmp byte [U(ed_dirty)], 0
    je ok
    say ed_modified
    jmp ed_prompt

ed_size_print:
    mov ax, [U(ed_size)]
    call print_number
    say newline
    ret

; Return the selected line in SI..BX, exclusive of BX.
ed_selected:
    mov ax, [U(ed_address)]
    test ax, ax
    jz .invalid
    cmp ax, [U(ed_lines)]
    ja .invalid
    mov [U(ed_current)], ax
    mov si, U(ed_buffer)
    mov cx, [U(ed_size)]
.next:
    push ax
    call next_text_line
    pop ax
    jc .invalid
    dec ax
    jnz .next
    mov bx, si
    mov si, di
    clc
    ret
.invalid:
    stc
    ret

ed_recount:
    mov si, U(ed_buffer)
    mov cx, [U(ed_size)]
    xor dx, dx
.line:
    call next_text_line
    jc .done
    inc dx
    jmp .line
.done:
    mov [U(ed_lines)], dx
    ret

ed_usage db "usage: ed [FILE] (interactive)",13,10,0
ed_help db "ed: [LINE]p/n/a/i/d, /text/, ,p, w [FILE], wq, q, Q",13,10
        db "Enter a line containing only . to finish a or i.",13,10,0
ed_prompt_text db "* ",0
ed_question db "?",13,10,0
ed_full db "? buffer full",13,10,0
ed_modified db "? buffer modified; use w or Q",13,10,0
ed_size dw 0
edit_limit dw FILE_CAPACITY
ed_lines dw 0
ed_address dw 0
ed_current dw 0
ed_position dw 0
ed_chunk_size dw 0
ed_dirty db 0
ed_write_quit db 0
