cmd_head:
    xor dx, dx
    jmp display_lines
cmd_tail:
    mov dx, 1
%ifdef CF_COMMAND_OVERLAYS
    mov [U(line_mode)], dl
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
    cmp word [si], '-f'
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
    call stream_open
    jc .ordinary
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
    jmp stream_head
.ordinary:
    pop si
    call open_file
    jc file_error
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

head_usage db "usage: head or tail [-n NUMBER] FILE",13,10,0
