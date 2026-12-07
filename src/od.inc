cmd_od:
%ifdef CF_COMMAND_OVERLAYS
    mov byte [U(od_decimal)], 0
.option:
    cmp byte [si], '-'
    jne .operand
    cmp byte [si+1], ' '
    jbe .operand
    mov ax, [si]
    add si, 2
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
    xor di, di
.read:
    push di
    call [U(stream_read)]
    pop di
    jc file_error
    jcxz od_finish
    call od_chunk
    jmp .read
.buffered:
    pop si
    call open_file
    jc file_error
    jmp od_buffer
.usage:
    say od_usage
    mov ax, 2
    ret

od_usage db "usage: od [-An] [-t x1|u1] [-v] [FILE]",13,10,0
od_decimal db 0
%else
    call open_file
    jc file_error
%endif

dump_bytes:
%ifdef CF_COMMAND_OVERLAYS
    mov byte [U(od_decimal)], 0    ; A clock module assembly uses hexadecimal.
%endif
od_buffer:
    xor di, di
    call od_chunk
od_finish:
    test di, 15
    jz ok
    say newline
    jmp ok

; DI counts emitted bytes across input blocks, using only its low four bits.
od_chunk:
    jcxz .done
.next:
    lodsb
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [U(od_decimal)], 0
    je .hex
    xor ah, ah
    push cx
    call print_number
    pop cx
    jmp .space
.hex:
%endif
    push ax
    shr al, 4
    call print_hex
    pop ax
    and al, 15
    call print_hex
.space:
    call print_space
    inc di
    test di, 15
    jnz .continue
    push si
    say newline
    pop si
.continue:
    loop .next
.done:
    ret
