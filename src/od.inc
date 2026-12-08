cmd_od:
%ifdef CF_COMMAND_OVERLAYS
    mov byte [U(od_decimal)], 0
    mov [U(od_arguments)], si
.option:
    cmp byte [si], '-'
    jne .operand
    cmp byte [si+1], ' '
    jbe .operand
    mov ax, [si]
    add si, 2
    cmp ax, '-C'
    je .canonical
    cmp ax, '-n'
    je .canonical
    cmp ax, '-s'
    je .canonical
    cmp ax, '-A'
    je .address
    cmp ax, '-t'
    je .format
    cmp byte [si], ' '
    ja .usage
    call skip_spaces
    cmp ax, '-v'
    je .option
    cmp ax, '--'
    jne .usage
    jmp .operand
.address:
    call skip_spaces
    cmp byte [si], 'n'
    jne .usage
    inc si
    jmp .option_end
.format:
    call skip_spaces
    mov ax, [si]
    mov byte [U(od_decimal)], 0
    cmp ax, 'x1'
    je .format_end
    cmp ax, 'u1'
    jne .usage
    inc byte [U(od_decimal)]
.format_end:
    add si, 2
.option_end:
    cmp byte [si], ' '
    ja .usage
    call skip_spaces
    jmp .option
.operand:
    cmp byte [si], 39
    je .quote
    cmp byte [si], '"'
    jne .open
.quote:
    call shell_path_word
    jc .usage
    cmp byte [si], 0
    jne .usage
    mov si, dx
.open:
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
    call od_new_line
.read:
    push di
    push bp
    call [U(stream_read)]
    pop bp
    pop di
    jc file_error
    test cx, cx
    jz od_finish
    call od_chunk
    jmp .read
.buffered:
    pop si
    call open_file
    jc file_error
    jmp od_buffer
.canonical:
    mov si, U(od_hd)
    call exec_lookup
    jc .need_hd
    mov dx, si
    mov word [U(native_name)], U(exec_lookup_path)
    mov si, [U(od_arguments)]
    jmp start_program
.need_hd:
    say od_need_hd
    mov ax, 1
    ret
.usage:
    say od_usage
    mov ax, 2
    ret

od_usage db "usage: od [-An] [-t x1|u1] [-v] [FILE]",13,10,0
od_need_hd db "hexdump: install hd for canonical display",13,10,0
od_hd db "hd",0
od_arguments dw 0
od_decimal db 0
%else
    call open_file
    jc file_error
%endif

dump_bytes:
%ifdef CF_COMMAND_OVERLAYS
    mov byte [U(od_decimal)], 0    ; A clock module assembly uses hexadecimal.
od_buffer:
    call od_new_line
    call od_chunk
od_finish:
    cmp di, U(od_line)
    je ok
    call od_flush
    jmp ok

od_chunk:
    jcxz .done
.next:
    lodsb
    cmp byte [U(od_decimal)], 0
    jne .decimal
    mov ah, al
    shr al, 4
    mov bx, U(od_hex_digits)
    xlatb
    stosb
    mov al, ah
    and al, 15
    xlatb
    jmp .digit
.decimal:
    xor ah, ah
    mov dl, 100
    div dl
    mov dh, al
    test al, al
    jz .tens
    add al, '0'
    stosb
.tens:
    mov al, ah
    xor ah, ah
    mov dl, 10
    div dl
    or dh, al
    jz .ones
    add al, '0'
    stosb
.ones:
    mov al, ah
    add al, '0'
.digit:
    stosb
    mov al, ' '
    stosb
    dec bp
    jnz .continue
    call od_flush
.continue:
    loop .next
.done:
    ret

; Write one display line in a single span and retain an input block's cursor.
od_flush:
    push cx
    mov ax, 0x0a0d
    stosw
    mov dx, U(od_line)
    mov cx, di
    sub cx, dx
    call write_span
    pop cx
od_new_line:
    mov di, U(od_line)
    mov bp, 16
    ret

od_hex_digits db "0123456789abcdef"
od_line times 16*4+2 db 0
%else
    xor di, di
    jcxz .done
.next:
    lodsb
    push ax
    shr al, 4
    call print_hex
    pop ax
    and al, 15
    call print_hex
    call print_space
    inc di
    test di, 15
    jnz .continue
    push si
    say newline
    pop si
.continue:
    loop .next
    test di, 15
    jz .done
    say newline
.done:
    jmp ok
%endif
