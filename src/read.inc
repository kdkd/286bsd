%define READ_TIMED 1
%define READ_TOO_LONG 2
%define READ_RAW 4
%define READ_TICKS_PER_SECOND 100

overlay_read:
    mov word [U(read_prompt)], 0
    mov word [U(read_fd)], 0
    mov byte [U(read_flags)], 0
    mov byte [U(read_delimiter)], 10
.option:
    cmp byte [si], '-'
    jne .name
    cmp byte [si+2], ' '
    ja .usage
    mov bl, [si+1]
    add si, 2
    call skip_spaces
    cmp bl, 'r'
    je .raw
    cmp bl, 't'
    je .timeout
    cmp bl, 'u'
    je .descriptor
    cmp bl, 'd'
    je .delimiter
    cmp bl, 'p'
    jne .usage
    call shell_path_word
    jc .usage
    mov [U(read_prompt)], dx
    jmp .option
.raw:
    or byte [U(read_flags)], READ_RAW
    jmp .option
.delimiter:
    call shell_string_word
    jc .usage
    mov bx, dx
    mov al, [bx]
    mov [U(read_delimiter)], al
    jmp .option
.descriptor:
    call parse_line_count.number
    jc .usage
    cmp ax, VFS_FDS+2
    ja .usage
    mov [U(read_fd)], ax
    jmp .option
.timeout:
    call parse_line_count.number
    jc .usage
    test ax, ax
    jz .usage
    cmp ax, 32767/READ_TICKS_PER_SECOND
    ja .usage
    mov bx, READ_TICKS_PER_SECOND
    mul bx
    mov [U(read_timer)], ax
    or byte [U(read_flags)], READ_TIMED
    jmp .option
.name:
    mov [U(read_names)], si
.validate_name:
    call shell_name
    ; Both assemblers can use the final byte of the short branch range.
    jc short .usage
    cmp byte [si], ' '
    ja .usage
    push si
    call shell_system_var
    pop si
    jnc shell_readonly_var
    call skip_spaces
    jnz .validate_name
    mov di, U(var_value)
    cmp word [U(read_fd)], 0
    jne read_descriptor
    mov si, [U(input_disk_path)]
    cmp si, U(descriptor_input_name)
    jne .path_input
    mov bx, [U(input_redirect_path)]
    mov [U(read_fd)], bx
    jmp read_descriptor
.path_input:
    test si, si
    jnz .open_disk
    cmp byte [U(pipe_input_active)], 0
    jne .buffered
    jmp read_terminal
.open_disk:
    push di
    call resolve_path
    jc .disk_error
    call stream_open
    jc .disk_error
    pop di
.read_disk:
    push di
    call [U(stream_read)]
    pop di
    jc file_error
    test cx, cx
    jz read_eof
    call read_chunk
    jnc .read_disk
    jmp read_complete
.disk_error:
    pop di
    jmp file_error
.buffered:
    mov si, U(pipe_input)
    mov cx, [U(pipe_length)]
    call read_chunk
    jc read_complete
    jmp read_eof
.usage:
    say read_usage
    mov ax, 2
    ret

read_chunk:
    jcxz .empty
.byte:
    lodsb
    cmp al, [U(read_delimiter)]
    je .delimiter
    test al, al
    jz .next
    call read_save_byte
.next:
    loop .byte
.empty:
    clc
    ret
.delimiter:
    call read_line_end
    jc .done
    mov al, [U(read_delimiter)]
    cmp al, 10
    je .next
    call read_save_byte
    jmp .next
.done:
    ret

; Request one byte at a time to leave unread bytes on the descriptor.
read_descriptor:
    call read_start_timer
.read:
    mov bx, [U(read_fd)]
    mov dx, U(one_char)
    mov cx, 1
    sys SYS_FD_READ
    test ax, ax
    jg .byte
    jz read_eof
    cmp ax, -2
    jne file_error
    call read_poll
    jnc .read
    jmp read_terminal.timeout_status
.byte:
    and byte [U(read_flags)], ~READ_TIMED
    mov si, U(one_char)
    mov cx, ax
    call read_chunk
    jnc .read
    jmp read_complete

read_terminal:
    mov si, [U(read_prompt)]
    test si, si
    jz .timer
    mov dx, si
    xor cx, cx
.length:
    lodsb
    test al, al
    jz .prompt
    inc cx
    jmp .length
.prompt:
    call write_stderr_span
.timer:
    call read_start_timer
.key:
    sys SYS_READ
    test al, al
    jnz .received
    call read_poll
    jnc .key
.expired:
    cmp word [U(read_prompt)], 0
    je .timeout_status
    call read_echo_newline
.timeout_status:
    mov ax, 1
    ret
.received:
    cmp al, 10
    jne .fresh
    cmp byte [U(after_cr)], 0
    je .entered
    mov byte [U(after_cr)], 0
    jmp .key
.fresh:
    and byte [U(read_flags)], ~READ_TIMED
    mov byte [U(after_cr)], 0
    cmp al, 13
    je .cr
    cmp al, 4
    je read_eof
    cmp al, 3
    je .interrupt
    cmp al, 8
    je .backspace
    cmp al, 127
    je .backspace
    cmp al, 9
    je .text
    cmp al, ' '
    jb .key
.text:
    cmp al, [U(read_delimiter)]
    jne .echo_text
    push ax
    call read_line_end
    pop ax
    jc .record_end
.echo_text:
    call read_save_byte
    jc .key
    mov [U(one_char)], al
    mov dx, U(one_char)
    mov cx, 1
    call write_stderr_span
    jmp .key
.backspace:
    cmp di, U(var_value)
    je .key
    dec di
    mov dx, U(read_erase)
    mov cx, 3
    call write_stderr_span
    jmp .key
.cr:
    mov byte [U(after_cr)], 1
.entered:
    call read_echo_newline
    cmp byte [U(read_delimiter)], 10
    jne .keep_newline
    call read_line_end
    jnc .key
    jmp read_complete
.keep_newline:
    mov al, 10
    call read_save_byte
    jmp .key
.record_end:
    call read_echo_newline
    jmp read_complete
.interrupt:
    mov dx, U(edit_interrupt)
    mov cx, 2
    call write_stderr_span
    call read_echo_newline
    mov ax, 130
    ret

read_start_timer:
    test byte [U(read_flags)], READ_TIMED
    jz .done
    sys SYS_TICKS
    add [U(read_timer)], ax
.done:
    ret

; Carry signals that no first byte arrived before the deadline.
read_poll:
    test byte [U(read_flags)], READ_TIMED
    jz .wait
    sys SYS_TICKS
    sub ax, [U(read_timer)]
    jns .expired
.wait:
    sys SYS_TTY_PAUSE
    clc
    ret
.expired:
    stc
    ret

read_echo_newline:
    mov dx, U(newline)
    mov cx, 2
    jmp write_stderr_span

; An odd run of backslashes quotes the delimiter. With LF, it joins lines.
read_line_end:
    test byte [U(read_flags)], READ_RAW | READ_TOO_LONG
    jnz .done
    cmp byte [U(read_delimiter)], 0
    je .done
    mov bx, di
    cmp bx, U(var_value)
    je .done
    cmp byte [U(read_delimiter)], 10
    jne .trailing
    cmp byte [bx-1], 13
    jne .trailing
    dec bx
.trailing:
    mov dx, bx
.scan:
    cmp bx, U(var_value)
    je .count
    cmp byte [bx-1], 92
    jne .count
    dec bx
    jmp .scan
.count:
    mov ax, dx
    sub ax, bx
    test al, 1
    jz .done
    cmp byte [U(read_delimiter)], 10
    jne .continue
    mov di, dx
    dec di
.continue:
    clc
    ret
.done:
    stc
    ret

read_save_byte:
    cmp di, U(var_value)+LINE_MAX
    jae .full
    stosb
    clc
    ret
.full:
    or byte [U(read_flags)], READ_TOO_LONG
    stc
    ret

read_eof:
    mov ax, 1
    jmp read_commit
read_complete:
    xor ax, ax
read_commit:
    test byte [U(read_flags)], READ_TOO_LONG
    jnz .full
    push ax
    push di
    call read_load_ifs
    pop di
    cmp byte [U(read_delimiter)], 10
    jne .prepare
    cmp di, U(var_value)
    je .prepare
    cmp byte [di-1], 13
    jne .prepare
    dec di                     ; CRLF is one line ending.
.prepare:
    mov byte [di], 0
    call read_unescape
.trim:
    cmp di, U(var_value)
    je .terminate
    lea si, [di-1]
    mov al, [si]
    call read_ifs_kind
    cmp ah, 1
    jne .terminate
    dec di
    jmp .trim
.terminate:
    mov byte [di], 0
    mov si, U(var_value)
    call read_skip_ifs_space
    mov [U(read_fields)], si
.next_name:
    mov si, [U(read_names)]
    call shell_name
    call skip_spaces
    mov [U(read_names)], si
    mov si, [U(read_fields)]
    mov di, U(var_value)
    jz .last_name
    ; Reuse the start of var_value while the unassigned fields stay ahead.
.field_byte:
    mov al, [si]
    test al, al
    jz .field_end
    call read_ifs_kind
    test ah, ah
    jnz .field_end
    inc si
    stosb
    jmp .field_byte
.field_end:
    call read_skip_separator
    mov [U(read_fields)], si
    mov byte [di], 0
    jmp .store
.last_name:
    push si
.last_byte:
    mov al, [si]
    test al, al
    jz .last_copy
    call read_ifs_kind
    test ah, ah
    jnz .last_separator
    inc si
    jmp .last_byte
.last_separator:
    mov dx, si
    call read_skip_separator
    cmp byte [si], 0
    jne .last_copy
    mov bx, dx
    mov byte [bx], 0            ; A single trailing separator adds no field.
.last_copy:
    pop si
    call copy_string
.store:
    mov byte [U(var_export)], 0
    call shell_store_var
    test ax, ax
    jnz .status
    mov si, [U(read_names)]
    cmp byte [si], 0
    jne .next_name
.status:
    pop dx
    or ax, dx
    ret
.full:
    say read_too_long
    mov ax, 1
    ret

; Once the final input chunk has been read, its buffer can mark quoted
; bytes in the compacted line so escaped IFS characters remain literal.
read_unescape:
    test byte [U(read_flags)], READ_RAW
    jnz .done
    mov si, U(var_value)
    mov di, si
.next:
    lodsb
    test al, al
    jz .finish
    xor dl, dl
    cmp al, 92
    jne .copy
    inc dl
    lodsb
    test al, al
    jz .finish
.copy:
    mov [di+U(root_buffer_a)-U(var_value)], dl
    stosb
    jmp .next
.finish:
    mov byte [di], 0
.done:
    ret

; Copy IFS before assigning any names, since assignments move variable records.
; var_input is the previous expansion's scratch and is idle during read.
read_load_ifs:
    mov word [U(var_name)], 'IF'
    mov word [U(var_name)+2], 'S'
    call shell_find_var
    mov si, U(read_default_ifs)
    jc .copy
    call shell_record_value
.copy:
    mov di, U(var_input)
    jmp copy_string

; AH is zero for an ordinary byte, one for IFS whitespace, and two for
; any other IFS separator. Each nonwhitespace separator can end an empty field.
read_ifs_kind:
    xor ah, ah
    test byte [U(read_flags)], READ_RAW
    jnz .lookup
    cmp byte [si+U(root_buffer_a)-U(var_value)], 0
    jne .return
.lookup:
    push di
    mov di, U(var_input)
.next:
    cmp byte [di], 0
    je .done
    cmp [di], al
    je .match
    inc di
    jmp .next
.match:
    inc ah
    cmp al, ' '
    je .done
    cmp al, 9
    je .done
    cmp al, 10
    je .done
    inc ah
.done:
    pop di
.return:
    ret

read_skip_separator:
    call read_skip_ifs_space
    cmp ah, 2
    jne read_skip_ifs_space.done
    inc si
read_skip_ifs_space:
    mov al, [si]
    call read_ifs_kind
    cmp ah, 1
    jne .done
    inc si
    jmp read_skip_ifs_space
.done:
    ret

read_default_ifs db ' ',9,10,0
read_prompt dw 0
read_fd dw 0
read_timer dw 0
read_names dw 0
read_fields dw 0
read_flags db 0
read_delimiter db 0
read_erase db 8,' ',8
read_usage db "usage: read [-r] [-d DELIM] [-p PROMPT] [-t SECONDS] [-u FD] NAME [NAME ...]",13,10,0
read_too_long db "read: line too long",13,10,0
