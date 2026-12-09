; Lists use ;, && and || outside quotes and expansions. Validate the whole
; list before executing a segment that might change files.
run_command_list:
    push si
.validate:
    call command_list_split
    test bx, bx
    js .invalid_list
    mov si, dx
    test si, si
    jnz .validate
    pop si
    mov ax, [U(last_status)]
    xor cx, cx
.segment:
    push si
    push ax
    push cx
    call command_list_split
    pop cx
    pop ax
    pop si
    test bx, bx
    js .syntax
    jz .condition
    mov byte [di], 0
.condition:
    cmp cl, '&'
    jne .alternative
    test ax, ax
    jnz .result
.alternative:
    cmp cl, '|'
    jne .execute
    test ax, ax
    jz .result
.execute:
    push bx
    push dx
    ; A tested segment may evaluate another list in the same shell.
    push word [U(script_test_context)]
    cmp bl, '&'
    je .test
    cmp bl, '|'
    jne .run
.test:
    mov byte [U(script_test_context)], 1
.run:
    call run_line_segment
    pop cx
    mov [U(script_test_context)], cl
    pop dx
    pop bx
.result:
    mov [U(last_status)], ax
    test dx, dx
    jz .done
    cmp byte [U(script_active)], 0
    je .advance
    cmp byte [U(script_stop)], 0
    jne .done
.advance:
    mov si, dx
    mov cx, bx
    jmp .segment
.done:
    ret
.invalid_list:
    pop si
.syntax:
    cmp bl, -2
    jne .missing_command
    call substitute_syntax
    jmp script_check_failure
.missing_command:
    call command_list_error
    mov ax, 2
    jmp script_check_failure

; BX is the operator, zero at the end, -1 for a missing command,
; or -2 for an invalid substitution.
; DX is the next command and DI is where this segment ends.
command_list_split:
    call skip_spaces
    push si
    call command_list_raw
    pop si
    jnc .end
    push si
    call probe_substitution
    jnc .scan_tail
    push bp
    mov si, bx
    call shell_scan_substitution
    pop bp
    test ax, ax
    jnz .bad_substitution
.scan_tail:
    xor bx, bx
    xor cx, cx
    xor dx, dx
.byte:
    call shell_arg_byte
    jc .scan_end
    jz .delimiter
    test dx, dx
    jnz .byte
    cmp al, '$'
    je .dollar
    jcxz .outside
    cmp al, '}'
    jne .byte
    dec cx
    jmp .byte
.outside:
    ; Keep the start of a real whitespace run. Quoted or escaped
    ; spaces never reach .delimiter.
    dec si
    cmp si, bx
    je .candidate
    mov di, si
.candidate:
    inc si
    cmp al, ';'
    je .found
    cmp al, '&'
    je .pair
    cmp al, '|'
    jne .byte
.pair:
    cmp al, [si]
    jne .byte
    inc si
.found:
    pop cx
    xor ah, ah
    xchg ax, bx
    cmp di, cx
    je .bad
    call skip_spaces
    cmp byte [si], 0
    jne .next
    cmp bl, ';'
    jne .bad
    xor dx, dx
    ret
.next:
    mov dx, si
    ret
.dollar:
    cmp byte [si], '{'
    jne .byte
    inc cx
    inc si
    jmp .byte
.delimiter:
    cmp byte [si], 0
    je .scan_end
    mov di, si
    call skip_spaces
    mov bx, si
    jmp .byte
.scan_end:
    pop cx
.end:
    xor bx, bx
    xor dx, dx
    ret
.bad:
    mov bx, -1
    ret
.bad_substitution:
    pop si
    mov bx, -2
    ret

; Carry is clear for the literal-input write and append commands.
command_list_raw:
    mov bx, U(command_list_usrbin)
    call asm_prefix
    mov bx, U(command_list_write)
    call asm_prefix
    jnc .matched
    mov bx, U(command_list_append)
    call asm_prefix
    jc .done
.matched:
    cmp byte [si], ' '+1
    cmc
.done:
    ret

command_list_usrbin db "/usr/bin/",0
command_list_write db "write",0
command_list_append db "append",0
