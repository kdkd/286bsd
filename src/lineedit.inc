%ifdef CF_COMMAND_OVERLAYS
%define HISTORY_COUNT 16
%define HISTORY_BYTES (768-(LINE_MAX+1))
%else
%define HISTORY_COUNT 8
%define HISTORY_BYTES (HISTORY_COUNT*(LINE_MAX+1))
%endif

; A common key decoder for Telnet/serial VT100 input and native AT keys.
readkey:
    xor ax, ax
    xchg al, [U(readkey_pending)]
    test al, al
    jnz .done
    sys SYS_READ
    cmp al, 27
    jne .done
    call key_follow
    cmp al, '['
    je .sequence
    cmp al, 'O'
    jne .bare_escape
.sequence:
    call key_follow
    cmp al, '0'
    jb .letter
    cmp al, '9'
    ja .letter
    mov bl, al
.consume:
    call key_follow
    test al, al
    jz .escape
    cmp al, '~'
    je .numeric
    cmp al, '@'
    jb .consume
    jmp .letter
.numeric:
    sub bl, '1'
    cmp bl, 7
    ja .escape
    xor bh, bh
    mov al, [U(numeric_keys)+bx]
    test al, al
    jz .escape
    ret
.letter:
    cmp al, 'A'
    jb .escape
    cmp al, 'D'
    ja .home
    xor ah, ah
    mov bx, ax
    mov al, [U(cursor_keys)+bx-'A']
    ret
.home:
    cmp al, 'H'
    jne .end
    mov al, KEY_HOME
    ret
.end:
    cmp al, 'F'
    jne .escape
    mov al, KEY_END
    ret
.bare_escape:
    mov [U(readkey_pending)], al
.escape:
    mov al, 27
.done:
    ret

numeric_keys db KEY_HOME, 0, KEY_DELETE, KEY_END, KEY_PAGE_UP, KEY_PAGE_DOWN, KEY_HOME, KEY_END
readkey_pending db 0

key_follow:
    push bx
    sys SYS_TICKS
    mov bx, ax
.poll:
    sys SYS_READ
    test al, al
    jnz .done
    sys SYS_TICKS
    sub ax, bx
    cmp ax, 8
    jae .timeout
%ifdef CF_COMMAND_OVERLAYS
    sys SYS_TTY_PAUSE
%else
    sys SYS_YIELD
%endif
    jmp .poll
.timeout:
    xor ax, ax
.done:
    pop bx
    ret

readline:
    xor ax, ax
    mov [U(edit_size)], ax
    mov [U(edit_pos)], ax
    mov [U(history_age)], ax
    mov byte [U(line)], 0
.next:
    call readkey
    test al, al
    jnz .key
%ifdef CF_COMMAND_OVERLAYS
    sys SYS_TTY_PAUSE
%else
    sys SYS_YIELD
%endif
    jmp .next
.key:
    cmp al, 10
    jne .not_lf
    cmp byte [U(after_cr)], 0
    jne .skip_lf
.not_lf:
    mov byte [U(after_cr)], 0
    mov bx, [U(edit_pos)]
    mov [U(paint_pos)], bx
    cmp al, 13
    je .cr
    cmp al, 10
    je .done
    cmp al, 3
    je .cancel
    cmp al, 21
    je .erase_all
    cmp al, 11
    je .truncate
    cmp al, 23
    je .erase_word
    cmp al, 8
    je .backspace
    cmp al, 127
    je .backspace
    cmp al, 4
    jne .nav
    cmp word [U(edit_size)], 0
    jne .delete
%ifdef CF_COMMAND_OVERLAYS
    mov si, U(empty_string)
%endif
    call cmd_exit
    jmp .next
.nav:
    cmp al, KEY_DELETE
    je .delete
    cmp al, KEY_LEFT
    je .left
    cmp al, 2
    je .left
    cmp al, KEY_RIGHT
    je .right
    cmp al, 6
    je .right
    cmp al, KEY_HOME
    je .home
    cmp al, 1
    je .home
    cmp al, KEY_END
    je .end
    cmp al, 5
    je .end
    cmp al, KEY_UP
    je .history_up
    cmp al, KEY_DOWN
    je .history_down
%ifdef CF_COMMAND_OVERLAYS
    cmp al, 18                  ; Ctrl-R
    je .history_search
%endif
%ifdef SHELL_FULL
    cmp al, 9
    je .complete
%endif
    cmp al, 32
    jb .next
    cmp al, 126
    ja .next
    mov cx, [U(edit_size)]
    cmp cx, LINE_MAX
    jae .next
    cmp bx, cx
    je .append
    push ax
    mov si, U(line)
    add si, cx
    lea di, [si+1]
    sub cx, bx
    inc cx                     ; move the terminator as well
    std
    rep movsb
    cld
    pop ax
    mov [U(line)+bx], al
    inc word [U(edit_size)]
    inc word [U(edit_pos)]
    jmp .redraw
.append:
    mov [U(line)+bx], al
    mov byte [U(line)+bx+1], 0
    inc word [U(edit_size)]
    inc word [U(edit_pos)]
    call print_char
    jmp .next
.skip_lf:
    mov byte [U(after_cr)], 0
    jmp .next
%ifdef SHELL_FULL
.complete:
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [U(completion_enabled)], 0
    je .next
%endif
    call complete_line
    jmp .next
%endif
.backspace:
    test bx, bx
    jz .next
    dec bx
    mov [U(edit_pos)], bx
.delete:
    cmp bx, [U(edit_size)]
    jae .next
    mov cx, [U(edit_size)]
    sub cx, bx
    mov di, U(line)
    add di, bx
    lea si, [di+1]
    rep movsb
    dec word [U(edit_size)]
    jmp .redraw
.left:
    test bx, bx
    jz .next
    dec word [U(edit_pos)]
    mov al, 8
    call print_char
    jmp .next
.right:
    cmp bx, [U(edit_size)]
    jae .next
    inc word [U(edit_pos)]
    mov al, [U(line)+bx]
    call print_char
    jmp .next
.home:
    mov word [U(edit_pos)], 0
    jmp .redraw
.end:
    mov ax, [U(edit_size)]
    mov [U(edit_pos)], ax
    jmp .redraw
.erase_all:
    xor bx, bx
    mov [U(edit_pos)], bx
.truncate:
    mov [U(edit_size)], bx
    mov byte [U(line)+bx], 0
    jmp .redraw
.erase_word:
    mov dx, bx
.space:
    test bx, bx
    jz .word_delete
    cmp byte [U(line)+bx-1], ' '
    jne .word
    dec bx
    jmp .space
.word:
    test bx, bx
    jz .word_delete
    cmp byte [U(line)+bx-1], ' '
    je .word_delete
    dec bx
    jmp .word
.word_delete:
    mov [U(edit_pos)], bx
    mov si, U(line)
    add si, dx
    mov di, U(line)
    add di, bx
    mov cx, [U(edit_size)]
    sub cx, dx
    inc cx
    rep movsb
    sub dx, bx
    sub [U(edit_size)], dx
    jmp .redraw
.history_up:
%ifdef CF_COMMAND_OVERLAYS
    call .save_draft
%else
    cmp word [U(history_age)], 0
    jne .do_up
    mov si, U(line)
    mov di, U(history_draft)
    call copy_string
%endif
.do_up:
    mov ax, [U(history_age)]
    cmp ax, [U(history_used)]
    jae .next
    inc ax
    mov [U(history_age)], ax
    jmp .recall
.history_down:
    mov ax, [U(history_age)]
    test ax, ax
    jz .next
    dec ax
    mov [U(history_age)], ax
    test ax, ax
    jnz .recall
    mov si, U(history_draft)
    jmp .install
.recall:
%ifdef CF_COMMAND_OVERLAYS
    call history_entry
%else
    mov bx, [U(history_head)]
    sub bx, ax
    and bx, HISTORY_COUNT-1
    imul si, bx, LINE_MAX+1
    add si, U(history_data)
%endif
.install:
    mov di, U(line)
    call copy_string
    mov ax, di
    sub ax, U(line)+1
    mov [U(edit_size)], ax
    mov [U(edit_pos)], ax
.redraw:
    mov cx, [U(paint_pos)]
    call edit_backspace
    say line
    say edit_eol
    mov cx, [U(edit_size)]
    sub cx, [U(edit_pos)]
    call edit_backspace
    jmp .next
.cancel:
    mov byte [U(line)], 0
    say edit_interrupt
    jmp .done
.cr:
    mov byte [U(after_cr)], 1
.done:
    say newline
    ret

%ifdef CF_COMMAND_OVERLAYS
.save_draft:
    cmp word [U(history_age)], 0
    jne .saved
    mov si, U(line)
    mov di, U(history_draft)
    call copy_string
.saved:
    ret

.history_search:
    call .save_draft
    push word [U(search_term)]
    mov al, [U(grep_flags)]
    push ax
    mov word [U(search_term)], U(history_draft)
    mov byte [U(grep_flags)], 0
    mov dx, [U(history_age)]
.older:
    inc dx
    cmp dx, [U(history_used)]
    ja .no_match
    mov ax, dx
    call history_entry
    mov di, si
    mov cx, LINE_MAX+1
    xor al, al
    repne scasb
    mov cx, di
    sub cx, si
    dec cx
    push si
    call contains_text
    pop si
    jc .older
    mov [U(history_age)], dx
    jmp .restore
.no_match:
    stc
.restore:
    pop ax
    mov [U(grep_flags)], al
    pop word [U(search_term)]
    jc .next
    jmp .install
%endif

edit_backspace:
    jcxz .done
.byte:
    mov al, 8
    call print_char
    loop .byte
.done:
    ret

%ifdef CF_COMMAND_OVERLAYS
completion_enabled db 0

; AX is the age, starting at one for the newest command.
history_entry:
    mov si, U(history_data)
    xor bx, bx
    dec ax
    jz .found
.next:
    mov bl, [si]
    add si, bx
    dec ax
    jnz .next
.found:
    inc si
    ret

; Records contain their byte count, including the header and trailing NUL.
; Keep as many recent records as fit after making space for the new one.
remember_line:
    mov si, U(line)
    cmp byte [si], 0
    je .done
    mov di, U(history_data)+1
    call same
    je .done
    mov di, si
    mov cx, LINE_MAX+1
    xor al, al
    repne scasb
    mov dx, di
    sub dx, U(line)-1
    mov bp, U(history_data)+HISTORY_BYTES
    sub bp, dx
    mov si, U(history_data)
    mov cx, [U(history_used)]
    cmp cx, HISTORY_COUNT
    jb .count
    dec cx
.count:
    mov word [U(history_used)], 1
    xor bh, bh
    jcxz .save
.keep:
    mov bl, [si]
    add si, bx
    cmp si, bp
    ja .drop
    inc word [U(history_used)]
    loop .keep
    jmp .move
.drop:
    sub si, bx
.move:
    mov cx, si
    sub cx, U(history_data)
    jcxz .save
    dec si
    mov di, si
    add di, dx
    std
    rep movsb
    cld
.save:
    mov si, U(line)
    mov di, U(history_data)
    mov al, dl
    stosb
    call copy_string
    inc word [U(history_total)]
.done:
    ret
%else
remember_line:
    cmp byte [U(line)], 0
    je .done
    mov bx, [U(history_head)]
    dec bx
    and bx, HISTORY_COUNT-1
    imul di, bx, LINE_MAX+1
    add di, U(history_data)
    mov si, U(line)
    call same
    je .done
    mov bx, [U(history_head)]
    imul di, bx, LINE_MAX+1
    add di, U(history_data)
    call copy_string
    inc bx
    and bx, HISTORY_COUNT-1
    mov [U(history_head)], bx
    cmp word [U(history_used)], HISTORY_COUNT
    jae .done
    inc word [U(history_used)]
.done:
    ret
%endif

cursor_keys db KEY_UP, KEY_DOWN, KEY_RIGHT, KEY_LEFT
edit_eol db 27,"[K",0
edit_interrupt db "^C",0
edit_size dw 0
edit_pos dw 0
paint_pos dw 0
%ifdef CF_COMMAND_OVERLAYS
history_total dw 0
%else
history_head dw 0
%endif
history_used dw 0
history_age dw 0
