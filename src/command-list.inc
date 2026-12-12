; Lists use ;, && and || outside quotes and expansions. Validate the whole
; list before executing a segment that might change files.
run_command_list:
    mov ax, U(run_line_segment)
    jmp short .begin
.direct:
    mov ax, U(run_direct_segment)
.begin:
    push ax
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
    js .bad_list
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
    mov bx, sp
    call word [ss:bx+6]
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
    add sp, 2
    ret
.invalid_list:
    pop si
.bad_list:
    add sp, 2
.syntax:
    cmp bl, -2
    jne .missing_command
    call substitute_syntax
    jmp script_check_failure
.missing_command:
    call command_list_error
    mov ax, 2
    jmp script_check_failure

; A shell invoked inside a pipeline or redirection inherits that I/O.
run_direct_segment:
    call execute_line
    jmp script_check_failure

; Each command uses the regular fixed-size argument and expansion areas.
shell_line_fits:
    push ax
    push cx
    push di
    mov di, si
    mov cx, LINE_MAX+1
    xor al, al
    repne scasb
    je .fits
    stc
.fits:
    pop di
    pop cx
    pop ax
    ret

shell_line_too_long:
    say shell_line_limit_message
    mov ax, 2
    ret

shell_line_limit_message db "sh: command exceeds 159 bytes",13,10,0

; BX is the operator, zero at the end, -1 for a missing command,
; or -2 for an invalid substitution.
; DX is the next command and DI is where this segment ends.
command_list_split:
    call skip_spaces
    push si
    call script_group_start
    jc .group
    cmp byte [si], ')'
    je .bad_group
    call script_group_close
    jc .bad_group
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
    mov bx, si
.probe:
    lodsb
    test al, al
    jz .scan_end
    cmp al, ';'
    je .parse
    cmp al, '|'
    je .pair
    cmp al, '&'
    jne .probe
.pair:
    cmp al, [si]
    jne .probe
.parse:
    mov si, bx
    call script_list_operator
    mov di, dx
    cmp al, 1
    jb .scan_end
    je .bad_group
.found:
    pop cx
    xor bx, bx
    mov bl, al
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
.group:
    call script_group_end
    cmp ax, 1
    jbe .bad_group
    call script_group_tail
    jnc .found_group
    cmp al, '|'
    je .scan_tail
.bad_group:
    pop si
    jmp .bad
.found_group:
    test al, al
    jnz .found
    jmp .scan_end

script_group_tail:
    call skip_spaces
    mov di, si
    lodsb
    test al, al
    jz .done
    cmp al, ';'
    je .done
    cmp al, '&'
    je .pair
    cmp al, '|'
    jne .bad
.pair:
    cmp al, [si]
    jne .bad
    inc si
.done:
    ret
.bad:
    stc
    ret

; A parenthesis starts a group by itself. An opening brace is a word.
script_group_start:
    cmp byte [si], '('
    je .opening
    cmp byte [si], '{'
    jne .ordinary
    cmp byte [si+1], ' '+1
    ret
.opening:
    stc
    ret
.ordinary:
    clc
    ret

script_group_close:
    cmp byte [si], '}'
    jne .ordinary
    cmp byte [si+1], ' '+1
    jb .closing
    cmp byte [si+1], ';'
    je .closing
    cmp word [si+1], '&&'
    je .closing
    cmp word [si+1], '||'
    jne .ordinary
.closing:
    stc
    ret
.ordinary:
    clc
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
