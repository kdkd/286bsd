; Pattern spaces, script text, and compiled expressions share the compiler's
; scratch area. The stream reader uses the first space.
%define SED_PROGRAM_BYTES 1024
%define SED_ADDRESS_ALL 0
%define SED_ADDRESS_LINES 1
%define SED_ADDRESS_REGEXP 2
%define SED_LITERAL_STAGE 'S'
sed_program_buffer equ cc_source+SED_PROGRAM_BYTES
sed_program_text equ sed_program_buffer+SED_PROGRAM_BYTES
sed_program_limit_address equ cc_source+CC_SOURCE_MAX+1

; Split the original operands in place. Delimited patterns and replacements
; can contain semicolons, including when semicolon is the delimiter.
sed_split_program:
    mov cx, [U(sed_script_count)]
    jcxz .empty
    mov bx, U(sed_scripts)
    ; The append queue is idle until the first input line runs.
    mov dx, U(sed_appends)
.operand:
    mov si, [bx]
.command:
    call skip_spaces
    je .next
    cmp byte [si], '#'
    je .comment
    cmp byte [si], ';'
    jne .save
    inc si
    jmp .command
.save:
    cmp dx, U(sed_appends)+2*SED_PROGRAM_MAX
    jae .full
    mov di, dx
    mov [di], si
    add dx, 2
    mov bp, si
    call sed_script_boundary
    mov di, si
    mov al, [si]
    jc .cut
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
.comment:
    lodsb
    test al, al
    jz .next
    cmp al, 10
    je .command
    cmp al, 13
    jne .comment
    jmp .command
.next:
    add bx, 2
    loop .operand
    mov si, U(sed_appends)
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
    cmp al, 'i'
    je .text_command
    cmp al, 'a'
    je .text_command
    cmp al, 'c'
    je .text_command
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
    clc
    ret
.text_command:
    call sed_text_start
    jc .flags
.text:
    lodsb
    test al, al
    jz .text_end
    cmp al, 13
    je .text_end
    cmp al, 10
    je .text_end
    cmp al, 92
    jne .text
    call sed_insert_newline
    jnc .text
    lodsb
    test al, al
    jnz .text
.text_end:
    dec si
    stc                         ; Preserve the inserted text's trailing blanks.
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

sed_text_start:
    cmp byte [si], ' '
    je .blank
    cmp byte [si], 9
    jne .escape
.blank:
    inc si
    jmp sed_text_start
.escape:
    cmp byte [si], 92
    jne sed_insert_newline.invalid
    inc si
sed_insert_newline:
    cmp byte [si], 13
    jne .lf
    inc si
    cmp byte [si], 10
    jne .done
.lf:
    cmp byte [si], 10
    jne .invalid
    inc si
.done:
    clc
    ret
.invalid:
    stc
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
    cmp di, U(sed_program_limit_address)-12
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
    call sed_literal_pattern
    jnc .literal
    call sed_regexp_compile
    jc .regexp_error
    mov ax, 's'
    jmp .substitution
.literal:
    mov ax, SED_LITERAL_STAGE
.substitution:
    pop di
    cmp di, U(sed_program_limit_address)-6
    ja .discard_stage
    stosw
    mov ax, [U(replace_literal)]
    stosw
    mov al, [U(replace_flags)]
    mov ah, [U(replace_delimiter)]
    stosw
    cmp byte [di-6], SED_LITERAL_STAGE
    je .save_literal
    call sed_pack_matcher
    jc .discard_stage
    jmp .next
.save_literal:
    cmp di, U(sed_program_limit_address)-4
    ja .discard_stage
    mov ax, [U(search_literal)]
    stosw
    mov ax, [U(search_size)]
    stosw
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
    mov [U(sed_pending_change)], ax
    mov word [U(sed_append_end)], U(sed_appends)
    mov byte [U(sed_program_failed)], 0
    mov word [U(filter_line_handler)], U(sed_program_line)
    mov word [U(filter_line_limit_msg)], U(sed_line_limit)
    mov si, [U(text_input_path)]
    call shell_path_operand
    jc overlay_sed.usage
    call disk_input_operand
    mov ax, U(sed_program_buffer)
    call filter_read_limited
    push ax
    test ax, ax
    jnz .flush
    mov si, [U(sed_pending_change)]
    test si, si
    jz .flush
    call sed_program_line.write_text
.flush:
    cmp word [U(sed_pending_change)], 0
    je .result
    call sed_program_line.flush_appends
.result:
    pop ax
    cmp byte [U(sed_program_failed)], 0
    je .done
    mov si, U(sed_program_limit)
    call print_stderr
    mov ax, 2
.done:
    ret
.line_command:
    mov al, [si]
    cmp al, 'i'
    je .text
    cmp al, 'a'
    je .text
    cmp al, 'c'
    je .text
    call sed_parse_operation
    jc .unsupported
    cmp di, U(sed_program_limit_address)-2
    ja .discard_stage
    stosw
    jmp .next
.text:
    cbw
    inc si
    call sed_text_start
    jc .unsupported
    call sed_pack_text
    jc .discard_stage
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
    cmp ax, 2
    je .workspace
    cmp ax, 1
    je sed_regexp_invalid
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

; Each stage stores a link, the selector and its data, then the operation.
; Numeric selectors carry inclusive unsigned doubleword bounds.
sed_program_address:
    mov al, [si]
    cmp al, '/'
    je .regexp
    sub al, '0'
    cmp al, 9
    ja .all
    mov ax, SED_ADDRESS_LINES
    stosw
    call sed_addressed.address
    jc .invalid
    stosw
    xchg ax, dx
    stosw
    call skip_spaces
    cmp byte [si], ','
    jne .single
    inc si
    call sed_addressed.address
    jc .invalid
    call skip_spaces
    cmp byte [si], 'q'
    je .invalid
    cmp byte [si], 'i'
    je .invalid
    cmp byte [si], 'a'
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
    ret
.invalid:
    xor ax, ax
    stc
    ret
.all:
    mov ax, SED_ADDRESS_ALL
    stosw
    clc
    ret
.regexp:
    mov ax, SED_ADDRESS_REGEXP
    stosw
    push di
    mov byte [U(sed_reference_max)], 0
    mov byte [U(replace_delimiter)], '/'
    inc si
    call sed_regexp_pattern
    jc .regexp_parse
    push si
    call sed_regexp_compile
    pop si
    pop di
    jc .expression_error
    call skip_spaces
    push si
    call sed_pack_matcher
    pop si
    jnc .saved
    mov ax, 2
    ret
.regexp_parse:
    pop di
.expression_error:
    mov ax, 1
    stc
.saved:
    ret

sed_pack_text:
    cmp di, U(sed_program_limit_address)-5
    ja .full
    stosw
    push di
    add di, 2
.byte:
    lodsb
    test al, al
    jz .finish
    cmp al, 92
    jne .store
    call sed_insert_newline
    jnc .newline
    lodsb
    test al, al
    jnz .store
    cmp di, U(sed_program_limit_address)-1
    jae .overflow
    mov al, 92
    stosb
    jmp .finish
.newline:
    mov al, 10
.store:
    cmp di, U(sed_program_limit_address)-1
    jae .overflow
    stosb
    jmp .byte
.finish:
    mov al, 10
    stosb
    pop bx
    mov ax, di
    sub ax, bx
    sub ax, 2
    mov [bx], ax
    clc
    ret
.overflow:
    pop bx
.full:
    stc
    ret

; Copy only initialized matcher states and classes into the script bank.
sed_pack_matcher:
    mov bx, [U(rx_free)]
    sub bx, U(rx_nodes)
    mov dx, [U(rx_free_class)]
    sub dx, U(rx_classes)
    lea ax, [bx+di+6]
    add ax, dx
    cmp ax, U(sed_program_limit_address)
    ja .full
    mov ax, [U(rx_entry)]
    stosw
    mov ax, [U(rx_free)]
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
    clc
    ret
.full:
    stc
    ret

sed_restore_matcher:
    lodsw
    mov [U(rx_entry)], ax
    lodsw
    mov [U(rx_free)], ax
    mov word [U(rx_generation)], 0
    mov di, U(rx_nodes)
    mov cx, ax
    sub cx, di
    shr cx, 1
    rep movsw
    lodsw
    mov di, U(rx_classes)
    mov cx, ax
    rep movsw
    ret

sed_program_usage:
    mov si, U(sed_program_error)
    jmp sed_error

sed_program_line:
    cmp cx, SED_PROGRAM_BYTES
    ja .overflow
    mov [U(sed_program_line_start)], si
    mov [U(sed_program_line_size)], cx
    xor ax, ax
    xchg ax, [U(sed_pending_change)]
    test ax, ax
    jz .new_line
    call .flush_appends
.new_line:
    mov word [U(sed_append_end)], U(sed_appends)
    add word [U(sed_program_lineno)], 1
    adc word [U(sed_program_lineno)+2], 0
    mov si, [U(sed_script_end)]
.stage:
    mov byte [U(sed_change_continues)], 0
    lodsw
    mov [U(sed_program_next)], ax
    lodsw
    cmp ax, SED_ADDRESS_REGEXP
    je .regexp
    cmp ax, SED_ADDRESS_LINES
    jne .operation
    lodsw
    mov dx, [si]
    add si, 2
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
    ja .range_continues
    cmp ax, [U(sed_program_lineno)]
    jb .next
    je .operation
.range_continues:
    inc byte [U(sed_change_continues)]
    jmp .operation
.regexp:
    call sed_restore_matcher
    push si
    call .input_line
    call rx_match
    pop si
    jc .next
.operation:
    lodsw
    xor dh, dh
    cmp al, 's'
    je .substitution
    cmp al, SED_LITERAL_STAGE
    jne .line_command
    inc dh
.substitution:
    mov [U(sed_literal_substitution)], dh
    lodsw
    mov [U(replace_literal)], ax
    lodsw
    mov [U(replace_flags)], al
    mov [U(replace_delimiter)], ah
    test dh, dh
    jnz .load_literal
    call sed_restore_matcher
    jmp .find
.load_literal:
    lodsw
    mov [U(search_literal)], ax
    lodsw
    mov [U(search_size)], ax
.find:
    call .input_line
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
    call .flush_appends
    clc
    ret
.line_command:
    cmp al, 'd'
    je .done
    cmp al, 'q'
    je .quit
    cmp al, 'i'
    je .insert
    cmp al, 'a'
    je .append
    cmp al, 'c'
    je .change
    call .print
    jmp .next
.insert:
    call .write_text
    jmp .next
.change:
    cmp byte [U(sed_change_continues)], 0
    je .change_now
    ; EOF can end a numeric range early. Defer this line's append queue
    ; until the next line or EOF establishes where the text belongs.
    mov [U(sed_pending_change)], si
    clc
    ret
.change_now:
    call .write_text
    jmp .done
.append:
    ; Each of the bounded number of stages runs at most once per line.
    mov di, [U(sed_append_end)]
    mov ax, si
    stosw
    mov [U(sed_append_end)], di
    jmp .next
.quit:
    cmp byte [U(sed_print_only)], 0
    jne .stop
    call .print
.stop:
    call .flush_appends
    stc
    ret
.flush_appends:
    mov di, U(sed_appends)
.pending:
    cmp di, [U(sed_append_end)]
    je .flushed
    mov si, [di]
    push di
    call .write_text
    pop di
    add di, 2
    jmp .pending
.flushed:
    ret
.write_text:
    lodsw
    mov cx, ax
    mov dx, si
    jmp write_span
.input_line:
    mov si, [U(sed_program_line_start)]
    mov cx, [U(sed_program_line_size)]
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
sed_append_end dw 0
sed_pending_change dw 0
sed_appends times SED_PROGRAM_MAX dw 0
sed_change_continues db 0
sed_program_failed db 0
sed_program_byte db 0
sed_reference_max db 0
sed_program_error db "sed: use s, p, d, q, i, a or c with a supported address",13,10,0
sed_program_limit db "sed: pattern space exceeds 1024 bytes",13,10,0
