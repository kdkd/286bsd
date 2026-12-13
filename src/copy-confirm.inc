; Carry is clear only for an affirmative response. A declined overwrite
; returns zero. An input error returns 1 and a terminal interrupt returns 130.
copy_confirm:
    call copy_open_answers
    cmp ax, -1
    je .failed
    mov si, U(copy_ask_prefix)
    call print_stderr
    mov si, U(file_target_path)
    call print_stderr
    mov si, U(copy_ask_suffix)
    call print_stderr
    mov word [U(copy_reply_count)], 0
.read:
    call copy_reply_byte
    cmp ax, -3
    je .interrupt
    test ax, ax
    js .failed
    jz .answer
    cmp dl, 10
    je .answer
    cmp word [U(copy_input)], 0
    jns .store
    cmp dl, 8
    je .erase
    cmp dl, 127
    je .erase
    cmp dl, ' '
    jb .read
.store:
    cmp word [U(copy_reply_count)], 0
    jne .count
    mov [U(copy_reply_first)], dl
.count:
    inc word [U(copy_reply_count)]
    jz .failed
    cmp word [U(copy_input)], 0
    jns .read
    mov byte [U(copy_reply_char)], dl
    mov dx, U(copy_reply_char)
    mov cx, 1
    call write_stderr_span
    jmp .read
.erase:
    cmp word [U(copy_reply_count)], 0
    je .read
    dec word [U(copy_reply_count)]
    mov si, U(copy_ask_erase)
    call print_stderr
    jmp .read
.answer:
    call .newline
    xor ax, ax
    cmp word [U(copy_reply_count)], 0
    je .decline
    mov al, [U(copy_reply_first)]
    or al, 0x20
    cmp al, 'y'
    je .yes
    xor ax, ax
.decline:
    stc
    ret
.yes:
    clc
    ret
.interrupt:
    call .newline
    mov ax, 130
    stc
    ret
.failed:
    mov si, U(copy_answer_error)
    call print_stderr
    mov ax, 1
    stc
    ret
.newline:
    cmp word [U(copy_input)], 0
    jns .done
    mov si, U(newline)
    jmp print_stderr
.done:
    ret

; The descriptor lives for the entire command, so multiple prompts consume
; consecutive lines. A descriptor supplied as <&N belongs to the caller.
copy_open_answers:
    mov ax, [U(copy_input)]
    cmp ax, -1
    jne .done
    mov si, [U(input_disk_path)]
    cmp si, U(descriptor_input_name)
    je .borrowed
    cmp byte [U(pipe_input_active)], 0
    jne .buffer
    test si, si
    jz .terminal
    mov dx, EXEC_INPUT_PIPE
    cmp si, U(pipe_disk_name)
    je .disk
    call resolve_path
    jc .invalid
    mov dx, si
.disk:
    xor di, di
    jmp .open
.buffer:
    mov dx, EXEC_INPUT_PIPE
    mov di, U(pipe_input)
    mov si, [U(pipe_length)]
.open:
    mov bx, VFS_FD_INTERNAL
    xor cx, cx
    sys SYS_FD_OPEN
    test ax, ax
    js .done
    mov byte [U(copy_input_owned)], 1
    jmp .classify
.borrowed:
    mov ax, [U(input_redirect_path)]
.classify:
    mov bx, ax
    sys SYS_ISATTY
    test ax, ax
    jz .descriptor
    jmp .tty
.terminal:
    xor bx, bx
.tty:
    mov al, [U(after_cr)]
    mov [U(copy_reply_cr)], al
    or bx, COPY_TERMINAL
.descriptor:
    mov ax, bx
.save:
    mov [U(copy_input)], ax
.done:
    ret
.invalid:
    mov ax, -1
    ret

; Return one byte in DL, zero at EOF, or a negative result on failure.
copy_reply_byte:
    mov bx, [U(copy_input)]
    test bx, bx
    js .terminal
    mov dx, U(copy_reply_char)
    mov cx, 1
    sys SYS_FD_READ
    cmp ax, -2
    je .wait
    cmp ax, 1
    jne .done
    mov dl, [U(copy_reply_char)]
    jmp .byte
.terminal:
    sys SYS_READ
    test al, al
    jz .wait
    cmp al, 4
    je .eof
    cmp al, 3
    je .interrupt
    mov dl, al
.line:
    xor al, al
    xchg al, [U(copy_reply_cr)]
    cmp dl, 10
    jne .carriage
    test al, al
    jnz copy_reply_byte
.carriage:
    cmp dl, 13
    jne .byte
    mov byte [U(copy_reply_cr)], 1
    mov dl, 10
.byte:
    mov ax, 1
.done:
    ret
.eof:
    xor ax, ax
    ret
.interrupt:
    mov ax, -3
    ret
.wait:
    sys SYS_TTY_PAUSE
    jmp copy_reply_byte

copy_input dw 0
copy_input_owned db 0
copy_reply_cr db 0
copy_reply_char db 0
copy_reply_count dw 0
copy_reply_first db 0
copy_ask_prefix db "Overwrite ",0
copy_ask_suffix db "? [y/N] ",0
copy_ask_erase db 8," ",8,0
copy_answer_error db "Input error",13,10,0
