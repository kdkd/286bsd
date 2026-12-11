%define STRINGS_BUFFER 256
%define STRINGS_NAME 1

cmd_strings:
    mov byte [U(strings_flags)], 0
    mov byte [U(strings_base)], 0
    mov word [U(strings_min)], 4
    mov byte [U(strings_failed)], 0
.option:
    cmp byte [si], '-'
    jne .operands
    cmp byte [si+1], ' '
    jbe .operands
    inc si
    cmp byte [si], '-'
    jne .flag
    inc si
    cmp byte [si], ' '
    jbe .end_options
    jmp near .usage
.end_options:
    call skip_spaces
    jmp .operands
.flag:
    lodsb
    cmp al, ' '
    jbe .next_option
    cmp al, 'a'
    je .flag
    cmp al, 'f'
    jne .offset
    or byte [U(strings_flags)], STRINGS_NAME
    jmp .flag
.offset:
    cmp al, 'o'
    jne .radix
    mov byte [U(strings_base)], 10
    jmp .flag
.radix:
    cmp al, 't'
    jne .minimum
    call skip_spaces
    lodsb
    mov bl, 10
    cmp al, 'd'
    je .set_base
    mov bl, 8
    cmp al, 'o'
    je .set_base
    mov bl, 16
    cmp al, 'x'
    jne .usage
.set_base:
    cmp byte [si], ' '
    ja .usage
    mov [U(strings_base)], bl
    call skip_spaces
    jmp .option
.minimum:
    cmp al, 'n'
    je .minimum_argument
    sub al, '0'
    cmp al, 9
    ja .usage
    dec si
.minimum_argument:
    call skip_spaces
    call parse_line_count.number
    jc .usage
    test ax, ax
    jz .usage
    cmp ax, STRINGS_BUFFER
    ja .usage
    mov [U(strings_min)], ax
    jmp .option
.next_option:
    test al, al
    jnz .blank
    dec si
.blank:
    call skip_spaces
    jmp .option
.operands:
    cmp byte [si], 0
    jne .operand
    mov word [U(strings_label)], U(strings_stdin)
    jmp strings_file
.operand:
    call shell_path_word
    jc .usage
    push si
    mov si, dx
    mov [U(strings_label)], si
    cmp word [si], '-'
    jne .run
    mov word [U(strings_label)], U(strings_stdin)
.run:
    call strings_file
    or [U(strings_failed)], al
    pop si
    cmp byte [si], 0
    jne .operand
    xor ax, ax
    mov al, [U(strings_failed)]
    ret
.usage:
    say strings_usage
    mov ax, 2
    ret

strings_file:
    mov word [U(strings_used)], 0
    mov byte [U(strings_active)], 0
    mov word [U(strings_position)], 0
    mov word [U(strings_position)+2], 0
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
.read:
    call [U(stream_read)]
    jc file_error
    jcxz .done
    call strings_scan
    jmp .read
.buffered:
    pop si
    call open_file
    jc file_error
    call strings_scan
.done:
    call strings_delimiter
    jmp ok

; Keep enough of the run to verify its length. After the first flush,
; the same buffer carries the remainder of the line across input chunks.
strings_scan:
    jcxz .done
.byte:
    lodsb
    cmp al, 9
    je .text
    cmp al, 32
    jb .delimiter
    cmp al, 126
    ja .delimiter
.text:
    mov bx, [U(strings_used)]
    mov [U(cc_source)+bx], al
    inc word [U(strings_used)]
    cmp bx, STRINGS_BUFFER-1
    je .flush
    test bx, bx
    jnz .advance
    cmp byte [U(strings_active)], 0
    jne .advance
    mov ax, [U(strings_position)]
    mov [U(strings_start)], ax
    mov ax, [U(strings_position)+2]
    mov [U(strings_start)+2], ax
    jmp .advance
.flush:
    call strings_flush
    jmp .advance
.delimiter:
    call strings_delimiter
.advance:
    add word [U(strings_position)], 1
    adc word [U(strings_position)+2], 0
    loop .byte
.done:
    ret

strings_delimiter:
    mov ax, [U(strings_used)]
    cmp byte [U(strings_active)], 0
    jne .emit
    cmp ax, [U(strings_min)]
    jb .reset
.emit:
    call strings_flush
    pusha
    say newline
    popa
    mov byte [U(strings_active)], 0
.reset:
    mov word [U(strings_used)], 0
    ret

strings_flush:
    pusha
    cmp byte [U(strings_active)], 0
    jne .data
    mov byte [U(strings_active)], 1
    test byte [U(strings_flags)], STRINGS_NAME
    jz .offset
    mov si, [U(strings_label)]
    call print
    say strings_separator
.offset:
    xor bx, bx
    mov bl, [U(strings_base)]
    test bl, bl
    jz .data
    mov ax, [U(strings_start)]
    mov dx, [U(strings_start)+2]
    call print_dword_base
    call print_space
.data:
    mov dx, U(cc_source)
    mov cx, [U(strings_used)]
    call write_span
    mov word [U(strings_used)], 0
    popa
    ret

strings_usage db "usage: strings [-afo] [-n LENGTH] [-t d|o|x] [FILE ...]",13,10,0
strings_stdin db "stdin",0
strings_separator db ": ",0
strings_min dw 0
strings_flags db 0
strings_base db 0
strings_failed db 0
strings_label dw 0
strings_active db 0
strings_used dw 0
strings_start dd 0
strings_position dd 0
