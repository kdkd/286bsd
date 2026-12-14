cmd_logger:
%ifdef CF_COMMAND_OVERLAYS
    mov word [U(logger_start)], U(cc_source)
    xor ax, ax
    mov [U(logger_file)], ax
    mov [U(logger_stderr)], al
.option:
    cmp byte [si], '-'
    jne .input_mode
    cmp byte [si+2], ' '
    ja .input_mode
    mov ax, [si]
    cmp ax, '-t'
    je .read_tag
    cmp ax, '-f'
    je .read_file
    cmp ax, '-s'
    je .echo
    cmp ax, '--'
    jne .input_mode
    add si, 2
    call skip_spaces
    jmp short .input_mode
.echo:
    mov byte [U(logger_stderr)], 1
    add si, 2
    call skip_spaces
    jmp short .option
.read_file:
    cmp word [U(logger_file)], 0
    jne .usage
    add si, 2
    call skip_spaces
    call shell_path_word
    jc .usage
    mov [U(logger_file)], dx
    jmp short .option
.read_tag:
    add si, 2
    call skip_spaces
    call shell_path_word
    jc .usage
    mov cx, di
    sub cx, dx
    jcxz .usage
    cmp cx, 31
    ja .usage
    push si
    mov si, dx
    mov di, U(cc_source)
.tag:
    lodsb
    cmp al, ' '
    jb .bad_tag
    cmp al, 126
    jbe .store_tag_byte
    jmp near .bad_tag
.store_tag_byte:
    stosb
    loop .tag
    mov ax, ': '
    stosw
    mov [U(logger_start)], di
    pop si
    jmp near .option
.bad_tag:
    pop si
.usage:
    mov si, U(logger_stream_usage)
    call print_stderr
    mov ax, 1
    ret
.input_mode:
    mov dx, [U(logger_file)]
    test dx, dx
    jz .message_or_pipe
    cmp byte [si], 0
    jne .usage
    mov si, dx
    jmp short .open
.message_or_pipe:
    cmp byte [si], 0
    jne .message
    call disk_input_operand
    cmp byte [si], 0
    jne .open
    cmp byte [U(pipe_input_active)], 0
    je .usage
.open:
    mov di, [U(logger_start)]
    push si
    push di
    call resolve_path
    jc .small
    call stream_open
    jc .small
    pop di
    pop si
.chunk:
    push di
    call [U(stream_read)]
    pop di
    jc file_error
    jcxz .finish
    call logger_chunk
    jmp .chunk
.small:
    pop di
    pop si
    push di
    call open_file
    pop di
    jc file_error
    call logger_chunk
.finish:
    cmp di, [U(logger_start)]
    je ok
    call logger_line
    jmp ok
.message:
    mov di, [U(logger_start)]
    mov cx, U(cc_source)+LOG_MESSAGE_BYTES
    sub cx, di
.message_byte:
    lodsb
    test al, al
    jz .message_end
    stosb
    loop .message_byte
.message_end:
    mov byte [di], 0
    mov si, U(cc_source)
    jmp logger_emit
%else
    xor bx, bx
    jmp logger_send
%endif
cmd_wall:
    mov bx, 1
logger_send:
    cmp byte [si], 0
    je .usage
    mov dx, si
    sys SYS_LOGGER
    ret
.usage:
    say logger_usage
    mov ax, 1
    ret

logger_usage db "usage: logger or wall MESSAGE",13,10,0

%ifdef CF_COMMAND_OVERLAYS
; A long line occupies one record. Consume its remaining bytes through LF.
logger_chunk:
    jcxz .done
.byte:
    lodsb
    cmp al, 10
    je .line
    cmp al, 13
    je .next
    cmp di, U(cc_source)+LOG_MESSAGE_BYTES
    jae .next
    cmp al, ' '
    jb .replace
    cmp al, 126
    jbe .save
.replace:
    mov al, '?'
.save:
    stosb
.next:
    loop .byte
.done:
    ret
.line:
    call logger_line
    jmp .next

logger_line:
    pusha
    mov byte [di], 0
    mov si, U(cc_source)
    call logger_emit
    popa
    mov di, [U(logger_start)]
    ret

logger_emit:
    xor bx, bx
    mov dx, si
    sys SYS_LOGGER
    cmp byte [U(logger_stderr)], 0
    je .done
    push ax
    call print_stderr
    mov si, U(newline)
    call print_stderr
    pop ax
.done:
    ret

logger_start dw 0
logger_file dw 0
logger_stderr db 0
logger_stream_usage db "usage: logger [-s] [-t TAG] [MESSAGE | -f FILE]",13,10,0
%endif
