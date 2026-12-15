%define OD_VERBOSE 1
%define OD_PREVIOUS 2
%define OD_CHANGED 4
%define OD_REPEAT 8

cmd_od:
%ifdef CF_COMMAND_OVERLAYS
    xor ax, ax
    mov [U(od_format)], ax
    mov [U(od_offset)], ax
    mov [U(od_offset)+2], ax
    mov [U(od_skip)], ax
    mov [U(od_skip)+2], ax
    mov [U(od_limited)], al
    mov [U(od_flags)], al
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
    je short .format
    cmp ax, '-j'
    je .skip
    cmp ax, '-N'
    je .limit
    cmp ax, '-b'
    je .octal
    cmp ax, '-c'
    je .characters
    cmp byte [si], ' '
    ja .usage
    call skip_spaces
    cmp ax, '-v'
    jne .end_options
    or byte [U(od_flags)], OD_VERBOSE
    jmp .option
.end_options:
    cmp ax, '--'
    jne .usage
    jmp .operand
.skip:
    mov di, U(od_skip)
    jmp .count
.limit:
    mov byte [U(od_limited)], 1
    mov di, U(od_count)
.count:
    call skip_spaces
    call line_byte_count
    jc .usage
    stosw
    mov [di], dx
    jmp .option
.address:
    call skip_spaces
    lodsb
    xor bl, bl
    cmp al, 'n'
    je .address_base
    mov bl, 10
    cmp al, 'd'
    je .address_base
    mov bl, 8
    cmp al, 'o'
    je .address_base
    mov bl, 16
    cmp al, 'x'
    jne .usage
.address_base:
    mov [U(od_address_base)], bl
    jmp .option_end
.format:
    call skip_spaces
    cmp byte [si], 'c'
    je .char_type
    mov ax, [si]
    mov byte [U(od_format)], 0
    cmp ax, 'x1'
    je .format_end
    cmp ax, 'o1'
    je .octal_type
    cmp ax, 'u1'
    jne .usage
    inc byte [U(od_format)]
.format_end:
    add si, 2
    jmp .option_end
.octal_type:
    add si, 2
.octal:
    mov byte [U(od_format)], 2
    jmp .option_end
.char_type:
    inc si
.characters:
    mov byte [U(od_format)], 3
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
    call od_seek_fat
    jc .past_end
    call od_new_line
.read:
    cmp byte [U(od_limited)], 0
    je .read_block
    call od_pending_skip
    jnz .read_block
    mov ax, [U(od_count)]
    or ax, [U(od_count)+2]
    jz od_finish
.read_block:
    push di
    push bp
    call [U(stream_read)]
    pop bp
    pop di
    jc file_error
    test cx, cx
    jz .end_input
    call od_window
    call od_chunk
    jmp .read
.end_input:
    call od_pending_skip
    jz od_finish
    jmp .past_end
.buffered:
    pop si
    call open_file
    jc file_error
    call od_window
    call od_pending_skip
    jnz .past_end
    jmp od_buffer
.past_end:
    say od_skip_error
    mov ax, 1
    ret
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

od_usage db "usage: od [-A BASE] [-bcv] [-t TYPE] [-j SKIP] [-N COUNT] [FILE]",13,10,0
od_skip_error db "od: skip past end of input",13,10,0
od_need_hd db "hexdump: install hd for canonical display",13,10,0
od_hd db "hd",0
od_arguments dw 0
od_format db 0
od_address_base db 0
od_offset dd 0
od_skip dd 0
od_count dd 0
od_limited db 0
od_flags db 0

; Move the start cursor and cap this block before formatting it.
od_window:
    mov ax, cx
    cmp word [U(od_skip)+2], 0
    jne .discard
    cmp ax, [U(od_skip)]
    jbe .discard
    mov ax, [U(od_skip)]
.discard:
    sub [U(od_skip)], ax
    sbb word [U(od_skip)+2], 0
    add [U(od_offset)], ax
    adc word [U(od_offset)+2], 0
    add si, ax
    sub cx, ax
    cmp byte [U(od_limited)], 0
    je .done
    cmp word [U(od_count)+2], 0
    jne .remaining
    cmp cx, [U(od_count)]
    jbe .remaining
    mov cx, [U(od_count)]
.remaining:
    sub [U(od_count)], cx
    sbb word [U(od_count)+2], 0
.done:
    ret

od_pending_skip:
    mov ax, [U(od_skip)]
    or ax, [U(od_skip)+2]
    ret

; Seek to the block containing a FAT file's starting byte. The first
; range adjustment handles the offset within that block.
od_seek_fat:
    cmp word [U(stream_read)], U(fat_chunk)
    jne .done
    mov ax, [U(od_skip)]
    mov bx, [U(od_skip)+2]
    cmp bx, dx
    ja .past_end
    jb .position
    cmp ax, cx
    ja .past_end
.position:
    and ax, 0xfe00
    sub [U(fat_length)], ax
    sbb [U(fat_length)+2], bx
    mov [U(od_offset)], ax
    mov [U(od_offset)+2], bx
    and word [U(od_skip)], 511
    mov word [U(od_skip)+2], 0
    mov cx, bx
    shl cx, 7
    shr ax, 9
    or ax, cx
    shr bx, 9
    mov [U(fat_block_index)], ax
    mov [U(fat_block_index)+2], bx
.done:
    clc
    ret
.past_end:
    stc
    ret
%else
    call open_file
    jc file_error
%endif

dump_bytes:
%ifdef CF_COMMAND_OVERLAYS
    mov byte [U(od_format)], 0    ; A clock module assembly uses hexadecimal.
    mov byte [U(od_address_base)], 0
    mov byte [U(od_flags)], OD_VERBOSE
od_buffer:
    call od_new_line
    call od_chunk
od_finish:
    cmp di, U(od_line)
    je .total
    call od_flush
.total:
    cmp byte [U(od_address_base)], 0
    je ok
    mov ax, [U(od_offset)]
    or ax, [U(od_offset)+2]
    jz ok
    call od_print_address
    say newline
    jmp ok

od_chunk:
    jcxz .done
.next:
    lodsb
    test byte [U(od_flags)], OD_VERBOSE
    jnz .format
    ; BP counts down through the row, so keep the previous bytes in reverse order.
    cmp al, [U(od_previous)-1+bp]
    je .format
    mov [U(od_previous)-1+bp], al
    or byte [U(od_flags)], OD_CHANGED
.format:
    cmp byte [U(od_format)], 2
    jb .numeric
    call od_special_byte
    jmp .digit
.numeric:
    cmp byte [U(od_format)], 0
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

; Write the first two columns and return the last character in AL.
od_special_byte:
    cmp byte [U(od_format)], 2
    je .octal
    cmp al, 32
    jb .control
    cmp al, 126
    ja .octal
    mov ah, al
    mov al, ' '
    stosb
    stosb
    mov al, ah
    ret
.control:
    test al, al
    jz .nul
    cmp al, 7
    jb .octal
    cmp al, 13
    ja .octal
    sub al, 7
    mov bx, U(od_control_letters)
    xlatb
    jmp .escape
.nul:
    mov al, '0'
.escape:
    mov ah, al
    mov al, ' '
    stosb
    mov al, 92
    stosb
    mov al, ah
    ret
.octal:
    mov ah, al
    shr al, 6
    add al, '0'
    stosb
    mov al, ah
    shr al, 3
    and al, 7
    add al, '0'
    stosb
    mov al, ah
    and al, 7
    add al, '0'
    ret

; Write one display line in a single span and retain an input block's cursor.
od_flush:
    push cx
    test bp, bp
    jnz .address
    mov al, [U(od_flags)]
    and al, OD_VERBOSE | OD_CHANGED | OD_PREVIOUS
    cmp al, OD_PREVIOUS
    jne .new_row
    test byte [U(od_flags)], OD_REPEAT
    jnz .advance
    or byte [U(od_flags)], OD_REPEAT
    mov dx, U(od_repeat_line)
    mov cx, 3
    call write_span
    jmp .advance
.new_row:
    and byte [U(od_flags)], ~(OD_CHANGED | OD_REPEAT)
    or byte [U(od_flags)], OD_PREVIOUS
.address:
    cmp byte [U(od_address_base)], 0
    je .bytes
    call od_print_address
    call print_space
    call print_space
.bytes:
    mov ax, 0x0a0d
    stosw
    mov dx, U(od_line)
    mov cx, di
    sub cx, dx
    call write_span
.advance:
    mov ax, 16
    sub ax, bp
    add word [U(od_offset)], ax
    adc word [U(od_offset)+2], 0
    pop cx
od_new_line:
    mov di, U(od_line)
    mov bp, 16
    ret

od_print_address:
    pusha
    mov si, U(od_decimal_limits)
    mov bl, [U(od_address_base)]
    cmp bl, 10
    je .limit
    mov si, U(od_octal_limits)
    cmp bl, 8
    je .limit
    mov si, U(od_hex_limits)
.limit:
    mov ax, [U(od_offset)]
    mov dx, [U(od_offset)+2]
    mov cx, 6
.compare:
    cmp dx, [si+2]
    jb .smaller
    ja .padding
    cmp ax, [si]
    jae .padding
.smaller:
    add si, 4
    loop .compare
.padding:
    neg cx
    add cx, 6
    jcxz .number
    mov dx, U(od_zero_padding)
    call write_span
.number:
    xor bx, bx
    mov bl, [U(od_address_base)]
    mov ax, [U(od_offset)]
    mov dx, [U(od_offset)+2]
    call print_dword_base
    popa
    ret

; Powers of the radix whose digits fit within the seven-column address.
od_decimal_limits dd 1000000,100000,10000,1000,100,10
od_octal_limits dd 262144,32768,4096,512,64,8
od_hex_limits dd 16777216,1048576,65536,4096,256,16
od_repeat_line db '*',13,10
od_previous times 16 db 0
od_zero_padding times 6 db '0'
od_hex_digits db "0123456789abcdef"
od_control_letters db "abtnvfr"
; Streaming input uses the root buffer. Clock assembly uses asm_output.
od_line equ cc_source+FILE_CAPACITY+1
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
