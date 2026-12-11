; Pattern spaces, script text, and compiled expressions share the compiler's
; scratch area. The stream reader uses the first space.
%define SED_PROGRAM_BYTES 1024
sed_program_buffer equ cc_source+SED_PROGRAM_BYTES
sed_program_text equ sed_program_buffer+SED_PROGRAM_BYTES
sed_program_limit_address equ cc_source+CC_SOURCE_MAX+1

; Split the original operands in place. Delimited patterns and replacements
; can contain semicolons, including when semicolon is the delimiter.
sed_split_program:
    mov cx, [U(sed_script_count)]
    jcxz .empty
    mov bx, U(sed_scripts)
    mov dx, U(sort_table)
.operand:
    mov si, [bx]
.command:
    call skip_spaces
    je .next
    cmp byte [si], ';'
    jne .save
    inc si
    jmp .command
.save:
    cmp dx, U(sort_table)+2*SED_PROGRAM_MAX
    jae .full
    mov di, dx
    mov [di], si
    add dx, 2
    mov bp, si
    call sed_script_boundary
    mov di, si
    mov al, [si]
.trim:
    cmp di, bp
    jbe .cut
    cmp byte [di-1], ' '
    ja .cut
    dec di
    jmp .trim
.cut:
    mov byte [di], 0
    test al, al
    jz .next
    inc si
    jmp .command
.next:
    add bx, 2
    loop .operand
    mov si, U(sort_table)
    mov di, U(sed_scripts)
    mov cx, dx
    sub cx, si
    shr cx, 1
    mov [U(sed_script_count)], cx
    rep movsw
.empty:
    clc
    ret
.full:
    stc
    ret

sed_script_boundary:
    cmp byte [si], '/'
    jne .operation
    mov ah, '/'
    inc si
    call .field
    jc .done
.operation:
    lodsb
    cmp al, 's'
    je .replacement
    cmp al, 'y'
    je .replacement
    call .separator
    jne .operation
    jmp .end_byte
.replacement:
    lodsb
    cmp al, ' '
    ja .delimiter
    call .separator
    jz .end_byte
    jmp .flags
.delimiter:
    mov ah, al
    call .field
    jc .done
    call .field
    jc .done
.flags:
    lodsb
    call .separator
    jne .flags
.end_byte:
    dec si
.done:
    ret
.separator:
    cmp al, ';'
    je .is_separator
    cmp al, 13
    je .is_separator
    cmp al, 10
    je .is_separator
    test al, al
.is_separator:
    ret
.field:
    lodsb
    cmp al, ah
    je .field_end
    test al, al
    jz .unterminated
    cmp al, 92
    jne .field
    lodsb
    test al, al
    jnz .field
.unterminated:
    dec si
    stc
    ret
.field_end:
    clc
    ret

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
    cmp di, U(sed_program_limit_address)-10
    ja .workspace
    push bx
    push di
    add di, 2
    call sed_program_address
    jc .address_error
    cmp byte [si], 's'
    jne .line_command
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
.next:
    pop bx
    mov [bx], di
    pop bx
    add bx, 2
    cmp bx, [U(sed_program_scripts_end)]
    jb .compile
    mov [U(sed_program_bank_end)], di
    xor ax, ax
    mov [U(sed_program_lineno)], ax
    mov [U(sed_program_lineno)+2], ax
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
    jne .unsupported
.store_command:
    cmp di, U(sed_program_limit_address)-4
    ja .discard_stage
    xchg ax, dx
    xor ax, ax
    stosw
    xchg ax, dx
    stosw
    jmp .next
.unsupported:
    pop di
    pop bx
    jmp sed_program_usage
.parse_error:
    test ax, ax
    jnz .regexp_error
    pop di
.address_error:
    pop di
    pop bx
    jmp overlay_sed.usage
.regexp_error:
    pop di
    pop di
    pop bx
    jmp sed_regexp_invalid
.discard_stage:
    pop bx
    pop bx
.workspace:
    mov si, U(sed_workspace_error)
    jmp sed_error

; A zero first address skips selection. Otherwise store the inclusive
; first and last line numbers as unsigned doublewords.
sed_program_address:
    mov al, [si]
    sub al, '0'
    cmp al, 9
    ja .all
    call sed_addressed.address
    jc .return
    stosw
    xchg ax, dx
    stosw
    call skip_spaces
    cmp byte [si], ','
    jne .single
    inc si
    call sed_addressed.address
    jc .return
    call skip_spaces
    cmp byte [si], 'q'
    je .invalid
    cmp dx, [di-2]
    ja .last
    jb .single
    cmp ax, [di-4]
    jae .last
.single:
    mov dx, [di-2]
    mov ax, [di-4]
.last:
    stosw
    xchg ax, dx
    stosw
    clc
.return:
    ret
.invalid:
    stc
    ret
.all:
    xor ax, ax
    stosw
    stosw
    ret

sed_program_usage:
    mov si, U(sed_program_error)
    jmp sed_error

sed_program_line:
    cmp cx, SED_PROGRAM_BYTES
    ja .overflow
    mov [U(sed_program_line_start)], si
    mov [U(sed_program_line_size)], cx
    add word [U(sed_program_lineno)], 1
    adc word [U(sed_program_lineno)+2], 0
    mov si, [U(sed_script_end)]
.stage:
    lodsw
    mov [U(sed_program_next)], ax
    lodsw
    mov dx, [si]
    add si, 2
    mov bx, ax
    or bx, dx
    jz .operation
    cmp dx, [U(sed_program_lineno)+2]
    ja .next
    jb .last
    cmp ax, [U(sed_program_lineno)]
    ja .next
.last:
    lodsw
    mov dx, [si]
    add si, 2
    cmp dx, [U(sed_program_lineno)+2]
    jb .next
    ja .operation
    cmp ax, [U(sed_program_lineno)]
    jb .next
.operation:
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
    mov si, [U(sed_program_line_start)]
    mov cx, [U(sed_program_line_size)]
    call sed_find_line
    jc .next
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
    jne .overflow
    mov cx, [U(sed_program_write)]
    sub cx, [U(sed_program_line_start)]
    mov [U(sed_program_line_size)], cx
    test byte [U(replace_flags)], SED_REPLACE_PRINT
    jz .next
    call .print
.next:
    mov si, [U(sed_program_next)]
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
    call .print
    jmp .next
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
sed_program_next dw 0
sed_program_lineno dd 0
sed_program_line_start dw 0
sed_program_line_size dw 0
sed_program_write dw 0
sed_program_end dw 0
sed_program_failed db 0
sed_program_byte db 0
sed_reference_max db 0
sed_program_error db "sed: use s, p, d or q with optional numeric addresses",13,10,0
sed_program_limit db "sed: pattern space exceeds 1024 bytes",13,10,0
