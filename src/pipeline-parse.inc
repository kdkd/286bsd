parse_operators:
%ifdef CF_COMMAND_OVERLAYS
    push bp
%endif
.stage:
%ifdef CF_COMMAND_OVERLAYS
    cmp word [U(pipe_count)], 0
    je .start
    cmp byte [si], '('
    jne .start
    call prepare_final_group
    jc .error
    mov bx, si
    inc si
    xor bp, bp
    mov cx, 0x0101             ; Scan redirects after the group delimiter.
    jmp .scan
.start:
%endif
    mov bx, si
    xor cx, cx
%ifdef CF_COMMAND_OVERLAYS
    xor bp, bp
    push si
    call command_list_raw
    pop si
    mov bx, si
    jnc .scan
    inc ch                     ; Enable attached pipes outside raw commands.
%endif
.scan:
    mov al, [si]
    test al, al
    jz .finish
    cmp al, ' '
%ifdef CF_COMMAND_OVERLAYS
    ja .token
%else
    jne .token
%endif
    inc si
    mov cl, 1
    jmp .scan
.token:
%ifdef CF_COMMAND_OVERLAYS
    test bp, bp
    jnz .ordinary
    cmp si, bx
    jne .word_boundary
    cmp al, '<'
    je .operator
    cmp al, '>'
    je .output_operator
.word_boundary:
%endif
    test cl, cl
    jz .ordinary
%ifdef CF_COMMAND_OVERLAYS
    cmp word [si], '2>'
    je .stderr_operator
    cmp word [si], '1>'
    jne .ordinary_redirect
    cmp byte [si+2], '&'
    jne .ordinary_redirect
    lea di, [si+3]
    jmp .duplicate_operator
.ordinary_redirect:
%endif
    cmp al, '|'
    je .operator
    cmp al, '<'
    je .operator
    cmp al, '>'
    jne .ordinary
%ifdef CF_COMMAND_OVERLAYS
.output_operator:
    cmp byte [si+1], '&'
    jne .operator
    lea di, [si+2]
.duplicate_operator:
    test ch, ch
    jz .ordinary
    push si
    mov si, di
    call redirect_duplicate_operand
    pop si
    jc .ordinary
    mov al, 1
    jmp .accepted
%endif
.operator:
    call parse_operand
    jc .error
    test dx, dx
    jz .ordinary
%ifdef CF_COMMAND_OVERLAYS
.accepted:
    cmp si, bx
    jne .trim_word
    cmp al, '|'
    je .error
    mov byte [si], 0            ; Leave an empty command for a bare redirect.
    jmp .dispatch
.trim_word:
%endif
    mov di, si
.trim:
    dec di
    cmp di, bx
    jb .error
    cmp byte [di], ' '
    je .trim
    inc di
    mov byte [di], 0
.dispatch:
%ifdef CF_COMMAND_OVERLAYS
    cmp al, 1
    je .stdout_suffix
    test byte [U(group_capture_active)], GROUP_PIPE_ACTIVE
    jne .error
    cmp al, '2'
    je .stderr_suffix
%endif
    cmp al, '<'
    je .input
    cmp al, '|'
    jne .redirect
    mov bx, [U(pipe_count)]
    cmp bx, PIPE_MAX
    jae .error
    shl bx, 1
    mov [U(pipe_stages)+bx], dx
    inc word [U(pipe_count)]
    mov si, dx
%ifdef CF_COMMAND_OVERLAYS
    call pipeline_bang
    jc .error
%endif
    jmp .stage
.input:
    cmp word [U(pipe_count)], 0
    jne .error
    mov [U(input_redirect_path)], dx
    mov si, dx
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [si], '&'
    je .input_descriptor
    call redirect_path_word
    jc .error
    test al, al
    jz .input_path_done
    or byte [U(redirect_expand)], PIPE_EXPAND_INPUT
.input_path_done:
    jmp .input_suffix
.input_descriptor:
    inc si
    call skip_spaces
    lodsb
    sub al, '3'
    cmp al, VFS_FDS-1
    ja .error
    add al, 3
    cbw
    mov dx, ax
    mov ax, SYS_FD_READ
    call check_descriptor_access
    jc .bad_descriptor
    mov [U(input_redirect_path)], dx
    call skip_spaces
.input_suffix:
%else
.input_path:
    cmp byte [si], 0
    je .finish
    cmp byte [si], ' '
    je .input_trailing
    inc si
    jmp .input_path
.input_trailing:
    mov byte [si], 0
    inc si
    call skip_spaces
%endif
    mov al, [si]
    test al, al
    jz .finish
    cmp al, '|'
    je .input_next
    cmp al, '>'
    je .input_next
%ifdef CF_COMMAND_OVERLAYS
    cmp word [si], '2>'
    je .stderr_suffix
%endif
    jmp .error
.input_next:
    call parse_operand
    jc .error
    test dx, dx
    jz .error
    jmp .dispatch
%ifdef CF_COMMAND_OVERLAYS
.stderr_operator:
    mov di, si
    jmp .trim
%endif
.redirect:
    cmp byte [si+1], '>'
    jne .override
    or byte [U(redirect_append)], REDIRECT_APPEND
    jmp short .target
.override:
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [si+1], '|'
    jne .target
    or byte [U(redirect_append)], REDIRECT_FORCE
%endif
.target:
    mov [U(redirect_path)], dx
    mov si, dx
%ifdef CF_COMMAND_OVERLAYS
    call redirect_path_word
    jc .error
    test al, al
    jz .output_path_done
    or byte [U(redirect_expand)], PIPE_EXPAND_OUTPUT
.output_path_done:
    cmp byte [si], 0
    je .finish
    test byte [U(redirect_append)], REDIRECT_ERROR_FD
    jnz .error
    mov di, U(redirect_stderr)
    call same
    jne .check_stderr_suffix
    or byte [U(redirect_append)], REDIRECT_STDERR
    jmp .finish
.check_stderr_suffix:
    cmp word [si], '2>'
    jne .error
.stderr_suffix:
    add si, 2
    cmp byte [si], '|'
    jne .stderr_regular
    inc si
    mov byte [U(redirect_error_fd)], REDIRECT_ERROR_PATH | REDIRECT_FORCE
    call skip_spaces
    jmp .stderr_file
.stderr_regular:
    call skip_spaces
    cmp byte [si], '&'
    je .stderr_descriptor
    mov byte [U(redirect_error_fd)], REDIRECT_ERROR_PATH
    cmp byte [si], '>'
    jne .stderr_file
    inc si
    call skip_spaces
    or byte [U(redirect_error_fd)], REDIRECT_APPEND
.stderr_file:
    mov [U(redirect_error_path)], si
    call redirect_path_word
    jc .error
    test al, al
    jz .stderr_path_ready
    or byte [U(redirect_expand)], PIPE_EXPAND_ERROR
.stderr_path_ready:
    or byte [U(redirect_append)], REDIRECT_ERROR_FD
    cmp byte [si], 0
    je .finish
    cmp byte [si], '>'
    jne .error
    cmp word [U(redirect_path)], 0
    jne .error
    mov al, '>'
    call parse_operand
    jc .error
    test dx, dx
    jz .error
    jmp .redirect
.stderr_descriptor:
    inc si
    call skip_spaces
    cmp byte [si], '1'
    jne .stderr_numbered
    inc si
    call skip_spaces
    jne .error
    or byte [U(redirect_append)], REDIRECT_STDERR
    jmp .finish
.stderr_numbered:
    call redirect_duplicate_operand
    jc .error
    cmp dl, 2
    je .finish
    call check_open_redirect
    jc .bad_descriptor
    mov [U(redirect_error_fd)], dl
    or byte [U(redirect_append)], REDIRECT_ERROR_FD
    jmp .finish
.stdout_suffix:
    call check_open_redirect
    jc .bad_descriptor
    shl dl, REDIRECT_FD_SHIFT
    or [U(redirect_append)], dl
    jmp .finish
.bad_descriptor:
    say redirect_descriptor_error
    pop bp
    mov ax, 1
    ret
%else
.path:
    cmp byte [si], 0
    je .finish
    cmp byte [si], ' '
    je .trailing
    inc si
    jmp .path
.trailing:
    mov byte [si], 0
    inc si
    call skip_spaces
    jne .error
%endif
.finish:
%ifdef CF_COMMAND_OVERLAYS
    pop bp
    jmp ok
%else
    clc
    ret
%endif
.error:
%ifdef CF_COMMAND_OVERLAYS
    pop bp
    mov ax, 2
%else
    stc
%endif
    ret
.ordinary:
    xor cl, cl
%ifdef CF_COMMAND_OVERLAYS
    push si
    xor dx, dx
.quoted_word:
    call shell_arg_byte
    jc .plain_word
    jz .word_done
    test ch, ch
    jz .quoted_word
    test dx, dx
    jnz .quoted_word
    cmp al, '$'
    je .parameter
    test bp, bp
    jz .pipe_byte
    cmp al, '}'
    jne .quoted_word
    dec bp
    jmp .quoted_word
.parameter:
    cmp byte [si], '{'
    jne .quoted_word
    inc bp
    inc si
    jmp .quoted_word
.pipe_byte:
    cmp al, '|'
    je .pipe_or_force
    cmp al, '<'
    jne .quoted_word
    cmp byte [si], '&'
    jne .quoted_word
    ; An explicit descriptor such as exec 3<&4 belongs to the command.
    mov di, sp
    mov di, [ss:di]
    inc di
    inc di
    cmp di, si
    jne .attached
    mov ah, [si-2]
    sub ah, '0'
    cmp ah, 9
    jbe .quoted_word
    jmp .attached
.pipe_or_force:
    ; Numbered exec output such as 3>|FILE stays in the command.
    cmp byte [si-2], '>'
    jne .attached
    mov di, sp
    mov di, [ss:di]
    add di, 3
    cmp di, si
    jne .attached
    mov ah, [si-3]
    sub ah, '3'
    cmp ah, VFS_FDS-1
    jbe .quoted_word
.attached:
    add sp, 2
    dec si
    jmp .operator
.word_done:
    add sp, 2
    jmp .scan
.plain_word:
    pop si
.nonblank:
    cmp byte [si], ' '
    jbe .scan
    inc si
    jmp .nonblank
%else
    inc si
    jmp .scan
%endif

; SI points to a candidate operator. DX is zero for an ordinary word,
; otherwise it points to the nonempty operand after the operator.
parse_operand:
    xor dx, dx
    mov di, si
    inc di
    cmp byte [di], '>'
%ifdef CF_COMMAND_OVERLAYS
    je .redirect_suffix
    cmp byte [di], '|'
%endif
    jne .terminated
.redirect_suffix:
    cmp al, '>'
    jne .word
    inc di
.terminated:
    cmp byte [di], 0
    je .error
    cmp byte [di], ' '
%ifdef CF_COMMAND_OVERLAYS
    jbe .operand
    cmp al, '|'
    jne .redirect_operand
    test ch, ch
    jnz .operand
    jmp .word
.redirect_operand:
    test ch, ch
    jnz .file_operand
    cmp word [U(script_here_length)], 0
    je .word
.file_operand:
    cmp al, '<'
    je .ordinary_file
    cmp byte [di], '&'
    je .word
.ordinary_file:
    cmp byte [di], '<'
    je .word
    cmp byte [di], '>'
    je .word
    cmp byte [di], '|'
    je .word
.operand:
%else
    jne .word
%endif
    push si
    mov si, di
    call skip_spaces
    je .error_pop
    mov dx, si
    pop si
.word:
    clc
    ret
.error_pop:
    pop si
.error:
    stc
    ret

%ifdef CF_COMMAND_OVERLAYS
redirect_descriptor_error db "sh: bad file descriptor",13,10,0

; Read a single output descriptor followed by optional whitespace.
redirect_duplicate_operand:
    call skip_spaces
    mov dl, [si]
    sub dl, '2'
    cmp dl, 7
    ja .bad
    add dl, 2
    inc si
    call skip_spaces
    jne .bad
    clc
    ret
.bad:
    stc
    ret

check_open_redirect:
    cmp dl, 2
    je check_descriptor_access.done
    mov ax, SYS_FD_WRITE
; A zero-byte transfer checks access without moving the file position.
check_descriptor_access:
    pusha
    xor bx, bx
    mov bl, dl
    xor cx, cx
    xor dx, dx
    int SYSCALL
    shl ax, 1
    popa
.done:
    ret

; Keep the quotes and escapes when expansion is still needed. AL tells
; the caller whether the pathname has been decoded or must be expanded.
redirect_path_word:
    push si
    xor dx, dx
    xor ah, ah
.byte:
    call shell_arg_byte
    jc .invalid
    jz .end
    cmp al, '$'
    jne .byte
    cmp dl, 39
    je .byte
    test dh, dh
    jnz .byte
    mov ah, 1
    jmp .byte
.end:
    test ah, ah
    jz .literal
    add sp, 2
    cmp byte [si], 0
    je .expanded
    mov byte [si], 0
    inc si
    call skip_spaces
.expanded:
    mov al, 1
    clc
    ret
.literal:
    pop si
    call shell_path_word
    mov al, 0
    ret
.invalid:
    pop si
    ret
%endif
