%define LINE_LAST_BYTES 2
%define LINE_FIRST_BYTES 3

cmd_head:
%ifdef CF_COMMAND_OVERLAYS
    mov bx, '-c'
    call line_flag
    jnc .lines
    mov byte [U(line_mode)], LINE_FIRST_BYTES
    jmp display_byte_count
.lines:
%endif
    xor dx, dx
    jmp display_lines
cmd_tail:
    mov dx, 1
%ifdef CF_COMMAND_OVERLAYS
    mov [U(line_mode)], dl
    mov bx, '-c'
    call line_flag
    jnc .lines
    mov byte [U(line_mode)], LINE_LAST_BYTES
    jmp display_byte_count
.lines:
    call tail_follow_option
    jc .follow_count
    call parse_line_count
    jc display_line_file.usage
    call tail_follow_option
    jnc display_line_count_ready
    jmp .follow
.follow_count:
    call parse_line_count
    jc display_line_file.usage
.follow:
    mov [U(line_limit)], ax
    jmp overlay_tail_follow_run

tail_follow_option:
    mov bx, '-f'
line_flag:
    cmp [si], bx
    jne .ordinary
    cmp byte [si+2], ' '
    ja .ordinary
    add si, 2
    call skip_spaces
    stc
    ret
.ordinary:
    clc
    ret

display_byte_count:
    call line_byte_count
    jc display_line_file.usage
    mov [U(line_byte_high)], dx
    jmp display_line_count_ready
%endif
display_lines:
    mov [U(line_mode)], dl
    call parse_line_count
    jc display_line_file.usage
display_line_count_ready:
    mov [U(line_limit)], ax
    jmp display_line_file

display_line_file:
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [si], 39
    je .quoted
    cmp byte [si], '"'
    jne .input
.quoted:
    call shell_path_word
    jc .usage
    cmp byte [si], 0
    jne .usage
    mov si, dx
.input:
    call disk_input_operand
%endif
    push si
%ifdef CF_EXTENDED_IO
    cmp byte [si], 0
    je .ordinary
    cmp word [si], '-'
    je .ordinary
%endif
    call resolve_path
    jc .ordinary
    mov di, U(syslog_path)
    call same
    jne .source
    pop si
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [U(line_mode)], LINE_LAST_BYTES
    jae file_error
%endif
    xor bx, bx
    mov bl, [U(line_mode)]
    inc bx
    mov cx, [U(line_limit)]
    sys SYS_SYSLOG
    ret
.source:
    cmp byte [U(line_mode)], 0
%ifdef CF_COMMAND_OVERLAYS
    je .stream_head
    cmp byte [U(line_mode)], LINE_FIRST_BYTES
    je .stream_head
    call stream_open
    jc .ordinary
    cmp byte [U(line_mode)], LINE_LAST_BYTES
    je .byte_tail
    mov bx, [U(stream_read)]
    cmp bx, U(fat_chunk)
    je .fat_tail
    cmp bx, U(spool_chunk)
    je .stream_tail
    cmp bx, U(source_chunk)
    jne .ordinary
.stream_tail:
    add sp, 2
    jmp stream_tail
.fat_tail:
    add sp, 2
    jmp cmd_tail_fat
.byte_tail:
    add sp, 2
    jmp tail_stream_bytes
.stream_head:
%elifdef CF_EXTENDED_IO
    je .stream_head
    call spool_stat
    jc .ordinary
    add sp, 2
    jmp spool_tail
.stream_head:
%else
    jne .ordinary
%endif
    call stream_open
    jc .ordinary
    add sp, 2
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [U(line_mode)], LINE_FIRST_BYTES
    je head_stream_bytes
%endif
    jmp stream_head
.ordinary:
    pop si
    call open_file
    jc file_error
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [U(line_mode)], LINE_LAST_BYTES
    je tail_memory_bytes
    cmp byte [U(line_mode)], LINE_FIRST_BYTES
    je head_memory_bytes
%endif
    cmp word [U(line_limit)], 0
    je ok
    cmp byte [U(line_mode)], 0
    jne .tail
    mov dx, si
    xor di, di
    test cx, cx
    jz ok
.head_scan:
    lodsb
    inc di
    cmp al, 10
    jne .head_continue
    dec word [U(line_limit)]
    jz .head_print
.head_continue:
    loop .head_scan
.head_print:
    mov cx, di
    call write_span
    jmp ok
.tail:
    mov bx, si
    add bx, cx
    test cx, cx
    jz ok
    mov dx, si
    add si, cx
    dec si
    cmp byte [si], 10
    jne .tail_scan
    dec si
    dec cx
    jcxz .tail_print
.tail_scan:
    cmp byte [si], 10
    jne .tail_next
    dec word [U(line_limit)]
    jz .tail_found
.tail_next:
    dec si
    loop .tail_scan
    jmp .tail_print
.tail_found:
    lea dx, [si+1]
.tail_print:
    mov cx, bx
    sub cx, dx
    call write_span
    jmp ok
.usage:
    say head_usage
    mov ax, 1
    ret

%ifdef CF_COMMAND_OVERLAYS
; Parse a complete unsigned decimal count into DX:AX.
line_byte_count:
    mov cl, [si]
    sub cl, '0'
    cmp cl, 9
    ja .bad
    push bp
    xor bp, bp
    xor ax, ax
    mov bx, 10
.digit:
    mul bx
    push ax
    mov ax, bp
    mov bp, dx
    mul bx
    test dx, dx
    jnz .overflow
    add bp, ax
    jc .overflow
    pop ax
    xor ch, ch
    add ax, cx
    adc bp, 0
    jc .error
    inc si
    mov cl, [si]
    sub cl, '0'
    cmp cl, 9
    jbe .digit
    cmp byte [si], ' '
    ja .error
    call skip_spaces
    mov dx, bp
    pop bp
    clc
    ret
.overflow:
    add sp, 2
.error:
    pop bp
.bad:
    stc
    ret

head_memory_bytes:
    call head_clip_chunk
    mov dx, si
    call write_span
    jmp ok

head_stream_bytes:
    mov ax, [U(line_limit)]
    or ax, [U(line_byte_high)]
    jz ok
    call [U(stream_read)]
    jc file_error
    jcxz .done
    call head_clip_chunk
    mov dx, si
    call write_span
    jmp head_stream_bytes
.done:
    jmp ok

; Limit the next write to the remaining count, then consume that budget.
head_clip_chunk:
    cmp word [U(line_byte_high)], 0
    jne .consume
    cmp cx, [U(line_limit)]
    jbe .consume
    mov cx, [U(line_limit)]
.consume:
    sub [U(line_limit)], cx
    sbb word [U(line_byte_high)], 0
    ret

tail_memory_bytes:
    mov dx, si
    cmp word [U(line_byte_high)], 0
    jne .write
    mov ax, cx
    sub ax, [U(line_limit)]
    jbe .write
    add dx, ax
    mov cx, [U(line_limit)]
.write:
    call write_span
    jmp ok

tail_stream_bytes:
    mov bx, [U(line_limit)]
    mov di, [U(line_byte_high)]
    mov ax, bx
    or ax, di
    jz ok
    sub cx, bx
    sbb dx, di
    jc stream_cat
    cmp word [U(stream_read)], U(fat_chunk)
    je .fat
    mov [U(src_offset)], cx
    jmp stream_cat
.fat:
    ; Seek to the sector containing the first requested byte.
    mov ax, cx
    and ax, 511
    push ax
    add bx, ax
    adc di, 0
    mov [U(fat_length)], bx
    mov [U(fat_length)+2], di
    mov ax, dx
    shl ax, 7
    shr cx, 9
    or cx, ax
    shr dx, 9
    mov [U(fat_block_index)], cx
    mov [U(fat_block_index)+2], dx
    call fat_chunk
    pop ax
    jc file_error
    cmp ax, cx
    jae file_error
    add si, ax
    sub cx, ax
    mov dx, si
    call write_span
    jmp stream_cat

line_byte_high dw 0
head_usage db "usage: head or tail [-n COUNT | -c COUNT] [FILE]",13,10,0
%else
head_usage db "usage: head or tail [-n NUMBER] FILE",13,10,0
%endif
