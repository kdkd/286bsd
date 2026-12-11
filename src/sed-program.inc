; Pattern spaces, script text, and compiled expressions share the compiler's
; scratch area. The stream reader uses the first space.
%define SED_PROGRAM_BYTES 1024
sed_program_buffer equ cc_source+SED_PROGRAM_BYTES
sed_program_text equ sed_program_buffer+SED_PROGRAM_BYTES
sed_program_limit_address equ cc_source+CC_SOURCE_MAX+1

; Decode one substitution in place. Carry reports usage, with nonzero
; AX for an invalid expression.
sed_parse_substitution:
    mov byte [U(sed_reference_max)], 0
    call sed_delimiter
    jc .usage
    add si, 2
    mov [U(search_literal)], si
    call sed_regexp_pattern
    jc .expression
    mov [U(replace_literal)], si
.replacement:
    lodsb
    cmp al, [U(replace_delimiter)]
    je .flags
    cmp al, 92
    jne .byte
    lodsb
    cmp al, [U(replace_delimiter)]
    je .byte
    cmp al, '1'
    jb .byte
    cmp al, '9'
    ja .byte
    mov ah, al
    sub ah, '0'
    cmp ah, [U(sed_reference_max)]
    jbe .byte
    mov [U(sed_reference_max)], ah
.byte:
    test al, al
    jnz .replacement
.usage:
    xor ax, ax
    stc
    ret
.expression:
    mov ax, 1
    stc
    ret
.flags:
    mov byte [si-1], 0
    xor ax, ax
.flag:
    lodsb
    test al, al
    jz .done
    cmp al, 'p'
    jne .global
    or ah, SED_REPLACE_PRINT
    jmp .flag
.global:
    cmp al, 'g'
    jne .usage
    or ah, SED_REPLACE_ALL
    jmp .flag
.done:
    mov [U(replace_flags)], ah
    clc
    ret

sed_run_program:
    mov bx, [U(sed_script_count)]
    shl bx, 1
    add bx, U(sed_scripts)
    mov [U(sed_program_scripts_end)], bx
    mov bx, U(sed_scripts)
    mov di, [U(sed_script_end)]
.compile:
    mov si, [bx]
    cmp byte [si], 's'
    jne .line_command
    push bx
    push di
    call sed_parse_substitution
    jc .parse_error
    call sed_regexp_compile
    jc .regexp_error
    pop di
    ; Save only initialized nodes and classes. Check the whole record
    ; before writing it so an overlarge program fails before reading input.
    mov bx, [U(rx_free)]
    sub bx, U(rx_nodes)
    mov dx, [U(rx_free_class)]
    sub dx, U(rx_classes)
    lea ax, [bx+di+10]
    add ax, dx
    cmp ax, U(sed_program_limit_address)
    ja .discard_stage
    mov ax, [U(rx_entry)]
    stosw
    mov ax, [U(rx_free)]
    stosw
    mov ax, [U(replace_literal)]
    stosw
    mov al, [U(replace_flags)]
    mov ah, [U(replace_delimiter)]
    stosw
    mov si, U(rx_nodes)
    mov cx, bx
    shr cx, 1
    rep movsw
    mov ax, dx
    shr ax, 1
    stosw
    mov si, U(rx_classes)
    mov cx, ax
    rep movsw
    pop bx
.next:
    add bx, 2
    cmp bx, [U(sed_program_scripts_end)]
    jb .compile
    mov [U(sed_program_bank_end)], di
    mov byte [U(sed_program_failed)], 0
    mov word [U(filter_line_handler)], U(sed_program_line)
    mov word [U(filter_line_limit_msg)], U(sed_line_limit)
    mov si, [U(text_input_path)]
    call shell_path_operand
    jc overlay_sed.usage
    call disk_input_operand
    mov ax, U(sed_program_buffer)
    call filter_read_limited
    cmp byte [U(sed_program_failed)], 0
    je .done
    mov si, U(sed_program_limit)
    call print_stderr
    mov ax, 2
.done:
    ret
.line_command:
    mov ax, [si]
    cmp ax, 'p'
    je .store_command
    cmp ax, 'd'
    je .store_command
    cmp ax, 'q'
    jne sed_program_usage
.store_command:
    cmp di, U(sed_program_limit_address)-4
    ja .workspace
    xchg ax, dx
    xor ax, ax
    stosw
    xchg ax, dx
    stosw
    jmp .next
.parse_error:
    test ax, ax
    jnz .regexp_error
    pop di
    pop bx
    jmp overlay_sed.usage
.regexp_error:
    pop di
    pop bx
    jmp sed_regexp_invalid
.discard_stage:
    pop bx
.workspace:
    mov si, U(sed_workspace_error)
    jmp sed_error

sed_program_usage:
    mov si, U(sed_program_error)
    jmp sed_error

sed_program_line:
    cmp cx, SED_PROGRAM_BYTES
    ja .overflow
    mov [U(sed_program_line_start)], si
    mov [U(sed_program_line_size)], cx
    mov si, [U(sed_script_end)]
.stage:
    lodsw
    test ax, ax
    jz .line_command
    mov [U(rx_entry)], ax
    lodsw
    mov [U(rx_free)], ax
    lodsw
    mov [U(replace_literal)], ax
    lodsw
    mov [U(replace_flags)], al
    mov [U(replace_delimiter)], ah
    mov word [U(rx_generation)], 0
    mov di, U(rx_nodes)
    mov cx, [U(rx_free)]
    sub cx, di
    shr cx, 1
    rep movsw
    lodsw
    mov di, U(rx_classes)
    mov cx, ax
    rep movsw
    push si
    mov si, [U(sed_program_line_start)]
    mov cx, [U(sed_program_line_size)]
    call sed_find_line
    jc .advance
    mov ax, U(cc_source)
    cmp [U(sed_program_line_start)], ax
    jne .buffer
    mov ax, U(sed_program_buffer)
.buffer:
    mov [U(sed_program_line_start)], ax
    mov [U(sed_program_write)], ax
    add ax, SED_PROGRAM_BYTES
    mov [U(sed_program_end)], ax
    call sed_regexp_substitute_line.write
    mov word [U(sed_program_end)], 0
    cmp byte [U(sed_program_failed)], 0
    jne .failed
    mov cx, [U(sed_program_write)]
    sub cx, [U(sed_program_line_start)]
    mov [U(sed_program_line_size)], cx
    test byte [U(replace_flags)], SED_REPLACE_PRINT
    jz .advance
    call .print
.advance:
    pop si
.next:
    cmp si, [U(sed_program_bank_end)]
    jb .stage
    cmp byte [U(sed_print_only)], 0
    jne .done
    call .print
.done:
    clc
    ret
.line_command:
    lodsw
    cmp al, 'd'
    je .done
    cmp al, 'q'
    je .quit
    push si
    call .print
    jmp .advance
.quit:
    cmp byte [U(sed_print_only)], 0
    jne .stop
    call .print
.stop:
    stc
    ret
.print:
    mov dx, [U(sed_program_line_start)]
    mov cx, [U(sed_program_line_size)]
    jmp write_span
.failed:
    pop si
.overflow:
    mov byte [U(sed_program_failed)], 1
    stc
    ret

sed_workspace_error db "sed: script exceeds workspace",13,10,0

sed_write_replacement_byte:
    cmp word [U(sed_program_end)], 0
    je print_char
    push dx
    push cx
    mov [U(sed_program_byte)], al
    mov dx, U(sed_program_byte)
    mov cx, 1
    call sed_write_replacement_span.stage
    pop cx
    pop dx
    ret

sed_write_replacement_span:
    cmp word [U(sed_program_end)], 0
    je write_span
.stage:
    pusha
    mov di, [U(sed_program_write)]
    mov ax, di
    add ax, cx
    cmp ax, [U(sed_program_end)]
    ja .overflow
    mov si, dx
    rep movsb
    mov [U(sed_program_write)], di
    popa
    ret
.overflow:
    mov byte [U(sed_program_failed)], 1
    popa
    ret

sed_program_scripts_end dw 0
sed_program_bank_end dw 0
sed_program_line_start dw 0
sed_program_line_size dw 0
sed_program_write dw 0
sed_program_end dw 0
sed_program_failed db 0
sed_program_byte db 0
sed_reference_max db 0
sed_program_error db "sed: use s, p, d or q without addresses in scripts",13,10,0
sed_program_limit db "sed: pattern space exceeds 1024 bytes",13,10,0
