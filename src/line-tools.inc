%define LINE_LAST_BYTES 2
%define LINE_FIRST_BYTES 3
%define LINE_FROM_LINES 4
%define LINE_FROM_BYTES 5
%define LINE_HEADER_QUIET 1
%define LINE_HEADER_VERBOSE 2

cmd_head:
%ifdef CF_COMMAND_OVERLAYS
    call line_header_init
    mov bx, '-c'
    call line_flag
    jnc .lines
    mov byte [U(line_mode)], LINE_FIRST_BYTES
    xor cx, cx
    jmp display_byte_count
.lines:
%endif
    xor dx, dx
    jmp display_lines
cmd_tail:
    mov dx, 1
%ifdef CF_COMMAND_OVERLAYS
    call line_header_init
    mov [U(line_mode)], dl
    xor cx, cx
    mov bx, '-c'
    call line_flag
    jc .bytes
    mov bx, '-b'
    call line_flag
    jnc .lines
    mov cx, 9
.bytes:
    mov byte [U(line_mode)], LINE_LAST_BYTES
    cmp byte [si], '+'
    je .from_bytes
    cmp byte [si], '-'
    jne display_byte_count
    jmp tail_signed_count
.from_bytes:
    mov byte [U(line_mode)], LINE_FROM_BYTES
    jmp tail_signed_count
.lines:
    call tail_follow_option
    jc .follow_count
    push si
    mov bx, '-n'
    call line_flag
    jnc .last_lines
    cmp byte [si], '+'
    je .from_lines
.last_lines:
    pop si
    call parse_line_count
    jc display_line_file.usage
    call line_header_parse
    call tail_follow_option
    jnc display_line_count_ready
    jmp .follow
.follow_count:
    call line_header_parse
    call parse_line_count
    jc display_line_file.usage
.follow:
    mov [U(line_limit)], ax
    call line_header_parse
    cmp byte [U(line_header_mode)], LINE_HEADER_VERBOSE
    jne .start_follow
    or byte [U(line_mode)], TAIL_HEADER
.start_follow:
    jmp cmd_tail_follow
.from_lines:
    add sp, 2
    mov byte [U(line_mode)], LINE_FROM_LINES
    xor cx, cx
    jmp tail_signed_count

tail_follow_option:
    mov bx, '-f'
    call line_flag
    jc .done
    mov bx, '-F'
    call line_flag
    jnc .done
    mov byte [U(line_mode)], TAIL_RETRY
.done:
    ret

tail_signed_count:
    inc si
display_byte_count:
    push cx
    call line_byte_count
    pop cx
    jc display_line_file.usage
    cmp byte [U(line_mode)], LINE_FROM_LINES
    jb .scale
    ; A plus count starts at the given byte, block or line. +0 starts at one.
    sub ax, 1
    sbb dx, 0
    jnc .scale
    xor ax, ax
    xor dx, dx
.scale:
    jcxz .ready
.shift:
    shl ax, 1
    rcl dx, 1
    jc display_line_file.usage
    loop .shift
.ready:
    mov [U(line_byte_high)], dx
    jmp display_line_count_ready
%endif
display_lines:
    mov [U(line_mode)], dl
    call parse_line_count
    jc display_line_file.usage
display_line_count_ready:
    mov [U(line_limit)], ax
%ifdef CF_COMMAND_OVERLAYS
    call line_header_parse
display_line_operands:
    cmp byte [si], 0
    je display_line_file
    call shell_path_quoted
    jc .words
    push si
    call file_kind
    pop si
    jnc .single
.words:
    call shell_path_word
    jc display_line_file.usage
    jne .multiple
    mov si, dx
.single:
    call line_header_single
    jmp display_line_file
.multiple:
    mov ax, [U(line_limit)]
    mov [U(line_saved_count)], ax
    mov ax, [U(line_byte_high)]
    mov [U(line_saved_high)], ax
    mov byte [U(line_status)], 0
.operand:
    push si
    mov [U(line_name)], dx
    mov si, dx
    mov ax, [U(line_saved_count)]
    mov [U(line_limit)], ax
    mov ax, [U(line_saved_high)]
    mov [U(line_byte_high)], ax
    call display_line_file
    or [U(line_status)], al
    pop si
    cmp byte [si], 0
    je .status
    call shell_path_word
    jnc .operand
    jmp display_line_file.usage
.status:
    xor ah, ah
    mov al, [U(line_status)]
    ret
%endif

display_line_file:
%ifdef CF_COMMAND_OVERLAYS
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
    call line_print_header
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
    call line_print_header
    cmp byte [U(line_mode)], LINE_FROM_LINES
    jae .from_start
    cmp byte [U(line_mode)], LINE_LAST_BYTES
    je .byte_tail
    mov bx, [U(stream_read)]
    cmp bx, U(fat_chunk)
    je .fat_tail
    cmp bx, U(descriptor_chunk)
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
.from_start:
    add sp, 2
    jmp tail_stream_from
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
%ifdef CF_COMMAND_OVERLAYS
    jc .head_device
%else
    jc .ordinary
%endif
    add sp, 2
%ifdef CF_COMMAND_OVERLAYS
    call line_print_header
    cmp byte [U(line_mode)], LINE_FIRST_BYTES
    je head_stream_bytes
%endif
    jmp stream_head
%ifdef CF_COMMAND_OVERLAYS
.head_device:
    cmp byte [U(line_mode)], LINE_FIRST_BYTES
    jne .ordinary
    mov si, U(path_buf)
    mov di, U(head_zero_path)
    call same
    jne .ordinary
    pop dx
    mov dx, si
    mov bx, VFS_FD_INTERNAL
    mov cx, O_RDONLY
    sys SYS_FD_OPEN
    test ax, ax
    js file_error
    push ax
    mov [U(src_handle)], ax
    mov word [U(stream_read)], U(head_device_chunk)
    xor ax, ax
    xchg al, [U(redirect_write_failed)]
    push ax
    call line_print_header
    call head_stream_bytes
    pop bx
    or [U(redirect_write_failed)], bl
    pop bx
    push ax
    sys SYS_FD_CLOSE
    pop ax
    ret
%endif
.ordinary:
    pop si
    call open_file
    jc file_error
%ifdef CF_COMMAND_OVERLAYS
    call line_print_header
    cmp byte [U(line_mode)], LINE_FROM_LINES
    jae tail_memory_from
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
line_header_reset:
    mov word [U(line_printed)], 0
    mov word [U(line_name)], 0
    ret

line_header_init:
    call line_header_reset
; Accept -q and -v in either order, together or as separate options.
line_header_parse:
    push ax
    push bx
    push di
.option:
    cmp byte [si], '-'
    jne .done
    lea di, [si+1]
    xor bl, bl
.flag:
    mov al, [di]
    cmp al, 'q'
    je .quiet
    cmp al, 'v'
    je .verbose
    cmp al, ' '
    ja .done
    test bl, bl
    jz .done
    mov [U(line_header_mode)], bl
    mov si, di
    call skip_spaces
    jmp .option
.quiet:
    mov bl, LINE_HEADER_QUIET
    jmp .next
.verbose:
    mov bl, LINE_HEADER_VERBOSE
.next:
    inc di
    jmp .flag
.done:
    pop di
    pop bx
    pop ax
    ret

line_header_single:
    cmp byte [U(line_header_mode)], LINE_HEADER_VERBOSE
    jne .done
    mov [U(line_name)], si
.done:
    ret

line_print_header:
    cmp byte [U(line_header_mode)], LINE_HEADER_QUIET
    je .done
    cmp word [U(line_name)], 0
    je .done
    pusha
    cmp byte [U(line_printed)], 0
    je .first
    say newline
.first:
    say line_header_start
    mov si, [U(line_name)]
    call print
    say line_header_end
    mov byte [U(line_printed)], 1
    popa
.done:
    ret

line_name dw 0
line_printed db 0
line_header_mode db 0
line_header_start db "==> ",0
line_header_end db " <==",13,10,0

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
    jc .read_error
    jcxz .done
    push cx
    call head_clip_chunk
    pop ax
    sub ax, cx
    push ax
    mov dx, si
    call write_span
    pop ax
    test ax, ax
    jz head_stream_bytes
    cmp word [U(stream_read)], U(descriptor_chunk)
    jne .done
    xchg ax, cx
    call descriptor_unread
    jc file_error
.done:
    jmp ok
.read_error:
    cmp ax, 130
    jne file_error
    ret

; Devices use the same descriptor reader without seeking back read-ahead.
head_device_chunk:
    cmp byte [U(redirect_write_failed)], 0
    jne .eof
    sys SYS_TTY_BREAK
    cmp al, 3
    jne descriptor_chunk
    mov ax, 130
    stc
    ret
.eof:
    xor cx, cx
    ret

head_zero_path db "/dev/zero",0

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
.position:
    cmp word [U(stream_read)], U(fat_chunk)
    je .fat
    cmp word [U(stream_read)], U(descriptor_chunk)
    je .descriptor
    mov [U(src_offset)], cx
    jmp stream_cat
.descriptor:
    call descriptor_seek_relative
    jc file_error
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

tail_stream_from:
    cmp byte [U(line_mode)], LINE_FROM_BYTES
    jne .line
    mov bx, [U(line_limit)]
    mov di, [U(line_byte_high)]
    sub cx, bx
    sbb dx, di
    jc .end
    mov ax, cx
    or ax, dx
    jz .end
    xchg bx, cx
    xchg di, dx
    jmp tail_stream_bytes.position
.line:
    call [U(stream_read)]
    jc file_error
    jcxz .end
    call tail_skip_lines
    jcxz .line
    mov dx, si
    call write_span
    jmp stream_cat
.end:
    jmp ok

tail_memory_from:
    cmp byte [U(line_mode)], LINE_FROM_BYTES
    jne .lines
    cmp word [U(line_byte_high)], 0
    jne ok
    mov ax, [U(line_limit)]
    sub cx, ax
    jc ok
    add si, ax
    jmp .print
.lines:
    call tail_skip_lines
.print:
    mov dx, si
    call write_span
    jmp ok

; Consume complete lines and retain the unconsumed part of this chunk.
tail_skip_lines:
    mov ax, [U(line_limit)]
    or ax, [U(line_byte_high)]
    jz .done
.scan:
    jcxz .done
    lodsb
    dec cx
    cmp al, 10
    jne .scan
    sub word [U(line_limit)], 1
    sbb word [U(line_byte_high)], 0
    jmp tail_skip_lines
.done:
    ret

line_byte_high dw 0
line_saved_count dw 0
line_saved_high dw 0
line_status db 0
head_usage db "usage: head or tail [-qv] [-n COUNT | -c COUNT] [FILE ...]",13,10
           db "       tail also accepts -b COUNT",13,10,0
%else
head_usage db "usage: head or tail [-n NUMBER] FILE",13,10,0
%endif
