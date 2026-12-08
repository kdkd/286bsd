; CF means bad syntax. ZF means this was an ordinary manifest line.
; One bit per level records omitted branches and previously seen .else.
make_condition_line:
    mov bx, U(make_ifdef_token)
    call asm_prefix
    jnc .ifdef
    mov bx, U(make_ifndef_token)
    call asm_prefix
    jnc .ifndef
    mov bx, U(make_else_token)
    call asm_prefix
    jnc .else
    mov bx, U(make_endif_token)
    call asm_prefix
    jnc .endif
    xor ax, ax
    ret
.ifdef:
    xor ax, ax
    jmp .compare
.ifndef:
    mov ax, 1
.compare:
    cmp byte [si], ' '
    ja .bad
    cmp word [U(make_condition_depth)], 8
    jae .bad
    push ax
    call skip_spaces
    mov di, si
.name:
    mov al, [si]
    call cc_id_char
    jc .named
    inc si
    jmp .name
.named:
    mov cx, si
    sub cx, di
    jz .bad_name
    call make_condition_end
    jc .bad_name
    mov si, di
    call make_condition_defined
    pop dx
    xor al, dl
    xor al, 1
    xor ah, ah
    shl word [U(make_condition_else)], 1
    shl word [U(make_condition_disabled)], 1
    or [U(make_condition_disabled)], ax
    inc word [U(make_condition_depth)]
    jmp .handled
.bad_name:
    pop ax
    jmp .bad
.else:
    call make_condition_end
    jc .bad
    cmp word [U(make_condition_depth)], 0
    je .bad
    test byte [U(make_condition_else)], 1
    jnz .bad
    or byte [U(make_condition_else)], 1
    xor byte [U(make_condition_disabled)], 1
    jmp .handled
.endif:
    call make_condition_end
    jc .bad
    cmp word [U(make_condition_depth)], 0
    je .bad
    dec word [U(make_condition_depth)]
    shr word [U(make_condition_else)], 1
    shr word [U(make_condition_disabled)], 1
.handled:
    xor ax, ax
    or al, 1
    ret
.bad:
    stc
    ret

make_condition_end:
    call skip_spaces
    cmp byte [si], 0
    je .done
    cmp byte [si], '#'
    je .done
    stc
    ret
.done:
    clc
    ret

; Only preceding selected lines, exported variables, and command-line
; assignments can define a variable at a conditional directive.
make_condition_defined:
    mov [U(make_condition_name)], si
    mov [U(make_condition_name_size)], cx
    mov ax, [U(make_output_end)]
    sub ax, U(make_manifest_buffer)
    mov [U(make_manifest_size)], ax
    call make_recipe_variable
    test si, si
    jnz .defined
    mov si, [U(make_condition_cli)]
.argument:
    call make_assignment_name
    jc .undefined
    sub bx, si
    cmp bx, [U(make_condition_name_size)]
    jne .skip
    push si
    mov di, [U(make_condition_name)]
    mov cx, bx
    repe cmpsb
    pop si
    je .defined
.skip:
    xor dx, dx
.byte:
    call shell_arg_byte
    jc .undefined
    jnz .byte
    call skip_spaces
    jmp .argument
.defined:
    mov al, 1
    ret
.undefined:
    xor ax, ax
    ret

make_ifdef_token db ".ifdef",0
make_ifndef_token db ".ifndef",0
make_else_token db ".else",0
make_endif_token db ".endif",0
make_condition_cli dw 0
make_condition_name dw 0
make_condition_name_size dw 0
make_condition_depth dw 0
make_condition_disabled dw 0
make_condition_else dw 0
