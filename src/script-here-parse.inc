; Large documents use the same nameless CF input slot as a spilled pipe.
overlay_script_here:
    call script_here_header
    test ax, ax
    jz ok
    cmp ax, 3
    jne .failed
    mov byte [U(script_here_capture)], 0
    mov bx, [U(script_depth)]
    test bx, bx
    jz .capture
    test byte [U(script_arms)+bx-2], IF_SKIP | IF_EXPECT_THEN
    jnz .read
.capture:
    mov byte [U(script_here_capture)], 1
    mov bx, CAPTURE_SPILL_FLAG
    mov cx, -1
    sys SYS_CAPTURE
.read:
    call disk_script_line
    jc .abort
    test ax, ax
    jz .abort
    mov di, U(script_here_word)
    call same
    je .finish
    cmp byte [U(script_here_capture)], 0
    je .read
    call print
    say newline
    jmp .read
.finish:
    cmp byte [U(script_here_capture)], 0
    je .command
    mov bx, CAPTURE_PIPE_NEXT
    sys SYS_CAPTURE
    test cx, cx
    jnz .length
    test ax, ax
    js .failed
.length:
    inc ax
    jz .too_large
    mov [U(script_here_length)], ax
.command:
    mov si, U(line)
    jmp ok
.abort:
    cmp byte [U(script_here_capture)], 0
    je .failed
    mov bx, CAPTURE_PIPE_NEXT
    sys SYS_CAPTURE
.too_large:
    call drop_script_input
.failed:
    say script_here_error
    mov byte [U(script_stop)], 1
    mov ax, 2
    ret

; Copy the command around a single << operand and decode its delimiter.
script_here_header:
    push si
    call script_find_here
    jc .ordinary
    pop bp
    mov bx, si
    add si, 2
    call skip_spaces
    cmp byte [si], 0
    je .invalid
    cmp byte [si], '<'
    je .invalid
    mov di, U(script_here_word)
    xor dx, dx
.delimiter:
    call shell_arg_byte
    jc .invalid
    jz .end
    cmp di, U(script_here_word)+FILE_NAME-1
    jae .invalid
    stosb
    jmp .delimiter
.end:
    cmp di, U(script_here_word)
    je .invalid
    mov byte [di], 0
    push si
    push bx
    call script_find_here
    pop bx
    pop dx
    jnc .invalid
    mov si, bp
    mov cx, bx
    sub cx, si
    mov di, U(line)
    rep movsb
    mov si, dx
    call copy_string
    mov si, U(line)
    call skip_spaces
    cmp byte [si], 0
    je .invalid
    mov ax, 3
    ret
.ordinary:
    pop si
    jmp ok
.invalid:
    mov ax, 2
    ret

; SI advances to a << at a word boundary outside quotes.
script_find_here:
    xor dx, dx
    mov dh, 1
.scan:
    mov al, [si]
    test al, al
    jz .missing
    cmp al, dl
    je .close
    cmp dl, 39
    je .ordinary
    cmp al, 92
    je .escape
    test dl, dl
    jnz .ordinary
    cmp al, ' '
    jbe .boundary
    cmp al, 39
    je .open
    cmp al, '"'
    je .open
    cmp al, '<'
    jne .ordinary
    test dh, dh
    jz .ordinary
    cmp byte [si+1], '<'
    je .found
.ordinary:
    xor dh, dh
    jmp .next
.boundary:
    mov dh, 1
    jmp .next
.open:
    mov dl, al
    jmp .ordinary
.close:
    xor dl, dl
    jmp .ordinary
.escape:
    inc si
    cmp byte [si], 0
    jnz .ordinary
.missing:
    stc
    ret
.next:
    inc si
    jmp .scan
.found:
    clc
    ret

script_here_capture db 0
script_here_error db "sh: invalid, incomplete, or oversized here-document",13,10,0
