%define MAKE_TEST_INVERT 1
%define MAKE_TEST_DEFINED 2
%define MAKE_TEST_ALTERNATE 4
%define MAKE_ARM_TAKEN 1
%define MAKE_ARM_ELSE 2

; CF means bad syntax. ZF means this was an ordinary manifest line.
; Track disabled branches and the two arm flags at each nesting level.
make_condition_line:
    mov bx, U(make_ifdef_token)
    call asm_prefix
    jnc .ifdef
    mov bx, U(make_ifndef_token)
    call asm_prefix
    jnc .ifndef
    mov bx, U(make_if_token)
    call asm_prefix
    jnc .if
    mov bx, U(make_elifdef_token)
    call asm_prefix
    jnc .elifdef
    mov bx, U(make_elifndef_token)
    call asm_prefix
    jnc .elifndef
    mov bx, U(make_elif_token)
    call asm_prefix
    jnc .elif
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
    mov ax, MAKE_TEST_INVERT
    jmp .compare
.if:
    mov ax, MAKE_TEST_DEFINED
    jmp .compare
.elifdef:
    mov ax, MAKE_TEST_ALTERNATE
    jmp .compare
.elifndef:
    mov ax, MAKE_TEST_ALTERNATE | MAKE_TEST_INVERT
    jmp .compare
.elif:
    mov ax, MAKE_TEST_ALTERNATE | MAKE_TEST_DEFINED
.compare:
    cmp byte [si], ' '
    ja .bad
    mov dx, ax
    test dl, MAKE_TEST_ALTERNATE
    jz .level
    call .alternate_allowed
    jc .bad
    jmp .argument
.level:
    cmp word [U(make_condition_depth)], 8
    jae .bad
.argument:
    call skip_spaces
    cmp byte [si], '!'
    jne .function
    xor dl, MAKE_TEST_INVERT
    inc si
    call skip_spaces
.function:
    test dl, MAKE_TEST_DEFINED
    jz .name_start
    mov bx, U(make_defined_token)
    call asm_prefix
    jc .bad
    call skip_spaces
    cmp byte [si], '('
    jne .bad
    inc si
    call skip_spaces
.name_start:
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
    jz .bad
    test dl, MAKE_TEST_DEFINED
    jz .end_argument
    call skip_spaces
    cmp byte [si], ')'
    jne .bad
    inc si
.end_argument:
    call make_condition_end
    jc .bad
    push dx
    mov si, di
    call make_condition_defined
    pop dx
    mov ah, dl
    and dl, MAKE_TEST_INVERT
    xor al, dl
    xor al, 1
    test ah, MAKE_TEST_ALTERNATE
    jnz .choose
    shl word [U(make_condition_arms)], 2
    shl word [U(make_condition_disabled)], 1
    inc word [U(make_condition_depth)]
.choose:
    test byte [U(make_condition_arms)], MAKE_ARM_TAKEN
    jnz .disable
    test al, al
    jnz .disable
    or byte [U(make_condition_arms)], MAKE_ARM_TAKEN
    and byte [U(make_condition_disabled)], ~1
    jmp .handled
.disable:
    or byte [U(make_condition_disabled)], 1
    jmp .handled
.else:
    call make_condition_end
    jc .bad
    call .alternate_allowed
    jc .bad
    or byte [U(make_condition_arms)], MAKE_ARM_ELSE
    xor ax, ax
    jmp .choose
.endif:
    call make_condition_end
    jc .bad
    cmp word [U(make_condition_depth)], 0
    je .bad
    dec word [U(make_condition_depth)]
    shr word [U(make_condition_arms)], 2
    shr word [U(make_condition_disabled)], 1
.handled:
    xor ax, ax
    or al, 1
    ret
.bad:
    stc
    ret
.alternate_allowed:
    cmp word [U(make_condition_depth)], 0
    je .bad
    test byte [U(make_condition_arms)], MAKE_ARM_ELSE
    jnz .bad
    clc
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
make_if_token db ".if",0
make_elifdef_token db ".elifdef",0
make_elifndef_token db ".elifndef",0
make_elif_token db ".elif",0
make_else_token db ".else",0
make_endif_token db ".endif",0
make_defined_token db "defined",0
make_condition_cli dw 0
make_condition_name dw 0
make_condition_name_size dw 0
make_condition_depth dw 0
make_condition_disabled dw 0
make_condition_arms dw 0
