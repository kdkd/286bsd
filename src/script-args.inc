; Store the decoded path and argument words at the back of the free
; variable table space. They survive overlays and virtual console swap.
overlay_script_args:
    ; A set command can supply a full line in addition to the saved $0.
    mov di, U(cc_source)
    call copy_string
    mov si, cx
    mov bx, 1
.next:
    call skip_spaces
    cmp byte [si], 0
    je .store
    cmp bx, 10
    jae .invalid
    call shell_decode_word
    jc .invalid
    xor al, al
    stosb
    inc bx
    jmp .next
.store:
    mov cx, di
    sub cx, U(cc_source)
    mov ax, [U(shell_vars_used)]
    add ax, cx
    cmp ax, SHELL_VAR_BYTES
    jae .no_space
    mov [U(script_arg_count)], bx
    mov [U(script_arg_bytes)], cx
    mov di, U(shell_vars)+SHELL_VAR_BYTES
    sub di, cx
    push di
    mov si, U(cc_source)
    rep movsb
    pop si
    jmp ok
.invalid:
    say script_arg_error
    mov ax, 2
    ret
.no_space:
    say script_arg_space
    mov ax, 1
    ret

; A quoted sh -c command can be followed by a name for $0 and its arguments.
; Keep the older unquoted form as a literal command line.
overlay_script_command:
    call skip_spaces
    cmp byte [si], 39
    je .quoted
    cmp byte [si], '"'
    jne ok
.quoted:
    mov di, U(script_body)
    call shell_decode_word
    jc overlay_script_args.invalid
    xor al, al
    stosb
    call skip_spaces
    cmp byte [si], 0
    je .default_name
    mov di, U(script_body)+LINE_MAX+1
    call shell_decode_word
    jc overlay_script_args.invalid
    xor al, al
    stosb
    mov cx, si
    mov si, U(script_body)+LINE_MAX+1
    jmp .store
.default_name:
    mov cx, si
    mov si, U(script_shell_name)
.store:
    call overlay_script_args
    mov si, U(script_body)
    ret

; AX is a positional parameter index.
script_positional_value:
    mov si, U(empty_string)
    cmp word [U(script_arg_bytes)], 0
    jne .active
    test ax, ax
    jnz .done
    mov si, U(script_shell_name)
.done:
    ret
.active:
    cmp ax, [U(script_arg_count)]
    jae .done
    mov cx, ax
    call script_first_arg
    jcxz .done
    jmp script_skip_args

script_first_arg:
    mov si, U(shell_vars)+SHELL_VAR_BYTES
    sub si, [U(script_arg_bytes)]
    ret

; Advance SI past CX terminated argument words. CX must be nonzero.
script_skip_args:
.word:
    lodsb
    test al, al
    jnz .word
    loop .word
    ret

overlay_shift:
    mov ax, 1
    cmp byte [si], 0
    je .count
    call shell_path_word
    jc .usage
    cmp byte [si], 0
    jne .usage
    mov si, dx
    call parse_line_count.number
    jc .usage
.count:
    test ax, ax
    jz ok
    cmp word [U(script_arg_bytes)], 0
    je .range
    cmp ax, [U(script_arg_count)]
    jae .range
    sub [U(script_arg_count)], ax
    push ax
    call script_first_arg
    mov dx, si
    mov cx, 1
    call script_skip_args
    mov bx, si
    pop cx
    call script_skip_args
    mov di, si
    sub si, bx
    sub [U(script_arg_bytes)], si
    mov cx, bx
    sub cx, dx
    ; Keep $0 just before the retained words and free the space at the left.
    lea si, [bx-1]
    dec di
    std
    rep movsb
    cld
    jmp ok
.usage:
    say shift_usage
    mov ax, 2
    ret
.range:
    say shift_range
    mov ax, 1
    ret

overlay_set:
    cmp byte [U(script_active)], 0
    je .usage
    cmp word [si], '--'
    jne .options
    cmp byte [si+2], ' '
    ja .usage
    add si, 2
    push si
    xor ax, ax
    call script_positional_value
    pop cx
    jmp overlay_script_args
.options:
    call script_change_options
    test ax, ax
    jz .done
.usage:
    say set_usage
    mov ax, 2
.done:
    ret

shift_usage db "usage: shift [COUNT]",13,10,0
shift_range db "shift: too many arguments to remove",13,10,0
set_usage db "usage in a script: set -- [ARG ...] | set [-+]eux",13,10,0
script_shell_name db "sh",0
script_arg_error db "sh: invalid arguments or more than nine script arguments",13,10,0
script_arg_space db "sh: script arguments exceed available variable space",13,10,0
overlay_script_exit:
    mov byte [U(script_stop)], 1
    mov di, U(var_value)
    call shell_decode_word
    jc .invalid
    mov byte [di], 0
    call skip_spaces
    cmp byte [si], 0
    jne .invalid
    mov si, U(var_value)
    call shell_signed_integer
    jc .invalid
    xor ah, ah
    ret
.invalid:
    say script_bad_exit
    mov ax, 2
    ret

script_bad_exit db "exit: invalid status",13,10,0
