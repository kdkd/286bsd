; Return the closing delimiter in AX and the following byte in SI.
; A zero AX denotes invalid or incomplete syntax. CL holds the needed
; separator for an incomplete group. BP holds the nested delimiter types,
; with the low bit set for braces and a leading one as a depth sentinel.
overlay_group_end:
    push bp
    mov bp, 1
.open:
    shl bp, 1
    jc .bad
    cmp byte [si], '{'
    jne .body
    inc bp
.body:
    inc si
    xor al, al
.command:
    call skip_spaces
    je .need_command
    call script_group_start
    jc .open
    cmp byte [si], ')'
    je .fresh_paren
    call script_group_close
    jc .brace
    cmp byte [si], ';'
    je .bad
    cmp byte [si], '|'
    je .bad
    cmp byte [si], '&'
    je .bad
    call probe_substitution
    jnc .word
    push bp
    mov si, bx
    call overlay_scan_substitution
    pop bp
    test ax, ax
    jnz .bad
.word:
    mov ah, 1
    call command_list_operator
    cmp al, ')'
    je .word_paren
    test al, al
    jnz .command
    test dl, dl
    jz .need_separator
    jmp .bad
.fresh_paren:
    cmp al, ';'
    je .paren
    jmp .bad
.word_paren:
    dec si
.paren:
    test bp, 1
    jnz .bad
    jmp .close
.brace:
    test bp, 1
    jz .bad
    cmp al, ';'
    jne .bad
.close:
    mov di, si
    inc si
    shr bp, 1
    cmp bp, 1
    je .outer
    call group_skip_redirect
    cmp byte [si], ')'
    je .paren
    call script_group_tail
    jc .bad
    test al, al
    jnz .command
    jmp .need_separator
.need_command:
    mov cl, ' '
    jmp .incomplete
.need_separator:
    mov cl, ';'
    jmp .incomplete
.outer:
    call group_skip_redirect
    jnc .matched
    cmp dh, GROUP_QUIET
    je .matched
    cmp dh, GROUP_MERGE_STDERR
    je .merge_pipe
    cmp byte [si], '|'
    jne .matched
    cmp byte [si+1], '|'
    je .matched
    jmp .bad
.merge_pipe:
    cmp byte [si], '|'
    je .pipe_tail
    cmp byte [U(group_substitution_scan)], 0
    jne .matched
    jmp .bad
.pipe_tail:
    cmp byte [si+1], '|'
    jne .matched
.bad:
    xor cl, cl
.incomplete:
    xor di, di
.matched:
    mov ax, di
    pop bp
    ret

group_substitution_scan db 0

overlay_prepare_group:
    push si
    call overlay_group_end
    test ax, ax
    jz .bad_saved
    mov di, ax
    mov bx, si
    mov cl, [bx]
    pop si
    cmp cl, '|'
    je .piped
    cmp byte [si], '('
    je .private
.trim:
    dec di
    cmp byte [di], ';'
    jne .trim
    xor ax, ax
    jmp .finish
.private:
    mov ax, 2
.finish:
    mov byte [di], 0
    inc si
    ret
.piped:
    test byte [U(group_capture_active)], GROUP_PIPE_ACTIVE
    jne .bad
    ; Give the regular pipeline parser a first stage with no operators.
    ; The capture path uses the saved body when it reaches that stage.
    inc si
    mov [U(group_source)], si
    mov [U(group_pipe_redirect)], dh
    mov byte [di], '.'
    mov si, di
.skip_suffix:
    inc di
    cmp di, bx
    jae .pipe_ready
    mov byte [di], ' '
    jmp .skip_suffix
.pipe_ready:
    mov ax, 3
    clc
    ret
.bad_saved:
    pop si
.bad:
    mov ax, 1
    clc
    ret

; Leave a placeholder for outer redirects and pass the body to the
; final stage, which runs the list with a shared input descriptor.
prepare_final_group:
    push si
    call overlay_group_end
    pop bx
    test ax, ax
    jz .invalid
    cmp byte [U(substitution_active)], 0
    jne .invalid
    cmp dh, GROUP_STDOUT_NULL
    jb .ordinary_suffix
    ; The pipeline opens its own output descriptor from the original suffix.
    mov si, ax
    inc si
    call skip_spaces
    jmp short .destination
.ordinary_suffix:
    test dh, dh
    jnz .invalid
.destination:
    cmp byte [si], 0
    je .body
    cmp byte [si], '>'
    je .body
    cmp word [si], '2>'
    je .body
    cmp word [si], '1>'
    jne .invalid
.body:
    inc bx
    mov si, ax
    mov byte [si], '.'
    mov [U(pipe_final_body)], bx
    mov [U(pipe_final_close)], si
    clc
    ret
.invalid:
    stc
    ret

; Return the descriptor in DL and the group redirect type in DH.
; Carry marks a consumed redirect. Validation does not change the line.
group_skip_redirect:
    call skip_spaces
    xor dx, dx
    cmp word [si], '2>'
    je .stderr
    cmp word [si], '1>'
    je .stdout
    cmp byte [si], '>'
    jne .ordinary
    push si
    inc si
    jmp .stdout_target
.stdout:
    push si
    add si, 2
.stdout_target:
    cmp byte [si], '&'
    jne .stdout_null
    mov dh, GROUP_STDOUT_FD
    jmp .ampersand
.stdout_null:
    cmp byte [si], '>'
    je .stdout_suffix
    cmp byte [si], '|'
    jne .stdout_path
.stdout_suffix:
    inc si
.stdout_path:
    call skip_spaces
    mov dh, GROUP_STDOUT_NULL
    jmp .null_path
.stderr:
    push si
    add si, 2
    cmp byte [si], '|'
    jne .stderr_target
    inc si
    call skip_spaces
    jmp .quiet_path
.stderr_target:
    call skip_spaces
    cmp byte [si], '&'
    je .stderr_number
.quiet_path:
    mov dh, GROUP_QUIET
.null_path:
    mov cl, [si]
    cmp cl, '"'
    je .quoted
    cmp cl, 39
    je .quoted
    xor cl, cl
    jmp .path
.quoted:
    inc si
.path:
    mov bx, U(null_path)
    call asm_prefix
    jc .bad
    test cl, cl
    jz .quiet
    cmp [si], cl
    jne .bad
    inc si
.quiet:
    cmp dh, GROUP_QUIET
    je .matched
    cmp byte [si], ' '
    ja .matched
    call skip_spaces
    cmp word [si], '2>'
    jne .matched
    cmp word [si+2], '&1'
    jne .matched
    add si, 4
    mov dh, GROUP_BOTH_NULL
.matched:
    pop bx
    call skip_spaces
    stc
    ret
.stderr_number:
    mov dh, GROUP_STDERR_FD
.ampersand:
    inc si
.number:
    call skip_spaces
    mov dl, [si]
    cmp dl, '1'
    jne .open_fd
    cmp dh, GROUP_STDERR_FD
    jne .bad
    mov dh, GROUP_MERGE_STDERR
    inc si
    jmp .matched
.open_fd:
    sub dl, '2'
    cmp dl, 7
    ja .bad
    add dl, 2
    inc si
    jmp .matched
.bad:
    pop si
.ordinary:
    xor dx, dx
    ret

overlay_list_operator:
    mov ah, 2
    call command_list_operator
    mov dx, di
    ret

; Return the next unquoted list separator in AL, or zero at the end.
; DI includes preceding whitespace and SI points past the operator.
; AH=1 recognizes a closing parenthesis. AH=2 skips pipe groups.
; AH=3 also returns single pipes.
command_list_operator:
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
    cmp al, ')'
    jne .separator
    cmp ah, 1
    je .found
    jmp .byte
.separator:
    cmp al, ';'
    je .found
    cmp al, '&'
    je .pair
    cmp al, '|'
    jne .byte
.pair:
    cmp al, [si]
    je .pair_end
    cmp al, '|'
    jne .byte
    cmp ah, 3
    je .found
    cmp ah, 2
    jne .byte
    push ax
    push bx
    push cx
    push dx
    call skip_spaces
    cmp byte [si], '('
    jne .after_group
    call overlay_group_end
    test ax, ax
    jz .invalid_group
.after_group:
    pop dx
    pop cx
    pop bx
    pop ax
    jmp .byte
.invalid_group:
    pop dx
    pop cx
    pop bx
    pop ax
    mov al, 1
    ret
.pair_end:
    inc si
.found:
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
    xor al, al
    ret
