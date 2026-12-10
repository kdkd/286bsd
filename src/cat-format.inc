%define CAT_NUMBER 1
%define CAT_NONBLANK 2
%define CAT_SQUEEZE 4
%define CAT_VISIBLE 8
%define CAT_ENDS 16
%define CAT_TABS 32

%define CAT_START 0
%define CAT_BODY 1
%define CAT_CR 2

overlay_cat_format:
    mov byte [U(cat_flags)], 0
.option:
    cmp byte [si], '-'
    jne .operand
    cmp byte [si+1], ' '
    jbe .operand
    inc si
    cmp byte [si], '-'
    jne .flag
    inc si
    cmp byte [si], ' '
    ja .usage
    call skip_spaces
    jmp .operand
.flag:
    lodsb
    cmp al, 'u'
    je .more_flags
    mov di, U(cat_options)
    mov cx, cat_options_end-cat_options
    repne scasb
    jne .usage
    mov al, CAT_TABS
    shr al, cl
    test al, CAT_ENDS | CAT_TABS
    jz .store_flag
    or al, CAT_VISIBLE
.store_flag:
    or [U(cat_flags)], al
.more_flags:
    cmp byte [si], ' '
    ja .flag
    call skip_spaces
    jmp .option
.operand:
    xor ax, ax
    mov [U(cat_lineno)], ax
    mov [U(cat_lineno)+2], ax
    mov [U(cat_position)], ax
    mov [U(cat_result)], ax
    mov [U(cat_stdin_seen)], al
    call shell_one_path
    jnc .one
.word:
    call shell_path_word
    jc .usage
    push si
    mov si, dx
    call .file
    pop si
    or [U(cat_result)], ax
    cmp byte [si], 0
    jne .word
    jmp .finish
.one:
    call .file
    mov [U(cat_result)], ax
.finish:
    cmp byte [U(cat_position)], CAT_CR
    jne .result
    call .nonblank
    mov al, 13
    call cat_display_byte
.result:
    mov ax, [U(cat_result)]
    ret
.file:
    cmp byte [si], 0
    je .stdin
    cmp word [si], '-'
    jne .copy
.stdin:
    mov al, 1
    xchg al, [U(cat_stdin_seen)]
    test al, al
    jnz ok
.copy:
    cmp byte [U(cat_flags)], 0
    je cmd_cat_raw
    call disk_input_operand
    push si
    cmp byte [si], 0
    je .buffered
    cmp word [si], '-'
    je .buffered
    call resolve_path
    jc .buffered
    call stream_open
    jc .buffered
    pop si
.chunk:
    call [U(stream_read)]
    jc cat_file_error
    test cx, cx
    jz ok
    call .scan
    jmp .chunk
.buffered:
    pop si
    call open_file
    jc cat_file_error
    call .scan
    jmp ok
.usage:
    say cat_usage
    mov ax, 1
    ret

; Emit spans of ordinary data. Hold a line-leading CR until we can tell
; whether it forms a blank CRLF line, including across a sector boundary.
.scan:
    test cx, cx
    jz .done
    cmp byte [U(cat_position)], CAT_BODY
    je .span
    cmp byte [U(cat_position)], CAT_CR
    je .pending_cr
    lodsb
    dec cx
    cmp al, 10
    je .blank_lf
    cmp al, 13
    je .defer_cr
    dec si
    inc cx
    call .nonblank
.span:
    mov dx, si
    mov di, si
    mov al, 10
    repne scasb
    mov si, di
    jne .write
    mov byte [U(cat_position)], CAT_START
.write:
    push cx
    sub di, dx
    mov cx, di
    call cat_write_span
    pop cx
    jmp .scan
.done:
    ret
.defer_cr:
    mov byte [U(cat_position)], CAT_CR
    jmp .scan
.pending_cr:
    cmp byte [si], 10
    je .blank_crlf
    call .nonblank
    mov al, 13
    call cat_display_byte
    jmp .span
.blank_crlf:
    inc si
    dec cx
    mov dx, U(newline)
    mov bx, 2
    jmp .blank
.blank_lf:
    mov dx, U(newline)+1
    mov bx, 1
.blank:
    mov byte [U(cat_position)], CAT_START
    test byte [U(cat_flags)], CAT_SQUEEZE
    jz .blank_kept
    cmp byte [U(cat_was_blank)], 0
    jne .scan
.blank_kept:
    mov byte [U(cat_was_blank)], 1
    mov al, [U(cat_flags)]
    and al, CAT_NUMBER | CAT_NONBLANK
    cmp al, CAT_NUMBER
    jne .write_blank
    push dx
    push bx
    call .number
    pop bx
    pop dx
.write_blank:
    push cx
    mov cx, bx
    call cat_write_span
    pop cx
    jmp .scan
.nonblank:
    mov word [U(cat_position)], CAT_BODY
    test byte [U(cat_flags)], CAT_NUMBER | CAT_NONBLANK
    jz .unmarked
.number:
    push cx
    push si
    add word [U(cat_lineno)], 1
    adc word [U(cat_lineno)+2], 0
    mov ax, [U(cat_lineno)]
    mov dx, [U(cat_lineno)+2]
    call print_dword_six
    mov al, 9
    call print_char
    pop si
    pop cx
.unmarked:
    ret

; Leave ordinary concatenation and line numbering on the span path.
cat_write_span:
    test byte [U(cat_flags)], CAT_VISIBLE
    jz write_span
    jcxz .done
    push si
    mov si, dx
.byte:
    lodsb
    call cat_visible_byte
    loop .byte
    pop si
.done:
    ret

cat_display_byte:
    test byte [U(cat_flags)], CAT_VISIBLE
    jz print_char
cat_visible_byte:
    cmp al, 10
    je .line_end
    cmp al, 9
    je .tab
    test al, 0x80
    jz .ascii
    push ax
    mov al, 'M'
    call print_char
    mov al, '-'
    call print_char
    pop ax
    and al, 0x7f
.ascii:
    cmp al, ' '
    jb .caret
    cmp al, 0x7f
    jne .emit
.caret:
    push ax
    mov al, '^'
    call print_char
    pop ax
    xor al, 0x40
.emit:
    jmp print_char
.tab:
    test byte [U(cat_flags)], CAT_TABS
    jnz .caret
    jmp short .emit
.line_end:
    test byte [U(cat_flags)], CAT_ENDS
    jz .emit
    mov al, '$'
    call print_char
    mov al, 10
    jmp short .emit

cat_options db "nbsvet"
cat_options_end:
cat_usage db "usage: cat [-benstuv] [FILE ...]",13,10,0
cat_flags db 0
cat_position db 0
cat_was_blank db 0
cat_stdin_seen db 0
cat_result dw 0
cat_lineno dd 0
