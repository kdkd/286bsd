%define CAT_NUMBER 1
%define CAT_NONBLANK 2
%define CAT_SQUEEZE 4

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
    mov di, U(cat_options)
    mov cx, 3
    repne scasb
    jne .usage
    mov al, CAT_SQUEEZE
    shr al, cl
    or [U(cat_flags)], al
    cmp byte [si], ' '
    ja .flag
    call skip_spaces
    jmp .option
.operand:
    cmp byte [si], 39
    je .quoted
    cmp byte [si], '"'
    jne .open
.quoted:
    call shell_path_word
    jc .usage
    cmp byte [si], 0
    jne .usage
    mov si, dx
.open:
    cmp byte [U(cat_flags)], 0
    je cmd_cat_raw
    xor ax, ax
    mov [U(cat_lineno)], ax
    mov [U(cat_lineno)+2], ax
    mov [U(cat_position)], ax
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
    jc file_error
    jcxz .finish
    call .scan
    jmp .chunk
.buffered:
    pop si
    call open_file
    jc file_error
    call .scan
.finish:
    cmp byte [U(cat_position)], CAT_CR
    jne ok
    call .nonblank
    mov al, 13
    call print_char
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
    call write_span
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
    call print_char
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
    call write_bytes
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

cat_options db "nbs"
cat_usage db "usage: cat [-bns] [FILE]",13,10,0
cat_flags db 0
cat_position db 0
cat_was_blank db 0
cat_lineno dd 0
