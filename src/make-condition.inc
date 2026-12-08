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
    mov cx, [U(make_output_end)]
    sub cx, U(make_manifest_buffer)
    mov [U(make_manifest_size)], cx
    cmp byte [si], '!'
    jne .function
    xor dl, MAKE_TEST_INVERT
    inc si
    call skip_spaces
.function:
    test dl, MAKE_TEST_DEFINED
    jz .name_start
    push si
    mov bx, U(make_defined_token)
    call asm_prefix
    jc .strings
    call skip_spaces
    cmp byte [si], '('
    jne .strings
    add sp, 2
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
    call make_recipe_variable
    xor ax, ax
    test si, si
    jz .value
    inc ax
.value:
    pop dx
.select:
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
.strings:
    pop si
    push dx
    mov al, [U(make_condition_disabled)]
    test dl, MAKE_TEST_ALTERNATE
    jz .compare_values
    shr al, 1
    test byte [U(make_condition_arms)], MAKE_ARM_TAKEN
    jz .compare_values
    or al, 1
.compare_values:
    call make_condition_compare
    pop dx
    jc .bad
    jmp .select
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

; Expand two operands in a live branch. AL is nonzero in a skipped arm.
make_condition_compare:
    mov [U(make_condition_inactive)], al
    call shell_string_word
    jc .bad
    push dx
    mov ax, [si]
    cmp ax, '=='
    je .operator
    cmp ax, '!='
    jne .discard
.operator:
    mov [U(make_condition_operator)], al
    add si, 2
    cmp byte [si], ' '
    ja .discard
    call skip_spaces
    call shell_string_word
    jc .discard
    call make_condition_end
    jc .discard
    cmp byte [U(make_condition_inactive)], 0
    jne .inactive
    pop si
    push dx
    mov di, U(build_args)
    call make_condition_expand
    pop si
    jc .bad
    xor ax, ax
    stosb
    push di
    call make_condition_expand
    pop si
    jc .bad
    mov byte [di], 0
    mov di, U(build_args)
    call same
    mov al, 0
    jne .polarity
    inc al
.polarity:
    cmp byte [U(make_condition_operator)], '!'
    jne .done
    xor al, 1
.done:
    clc
    ret
.inactive:
    pop dx
    xor ax, ax
    ret
.discard:
    pop dx
.bad:
    stc
    ret

make_condition_expand:
    mov bx, si
.byte:
    cmp byte [bx], 0
    je .length
    inc bx
    jmp .byte
.length:
    sub bx, si
    mov cx, bx
    mov dx, 8
    jmp make_recipe_text

make_ifdef_token db ".ifdef",0
make_ifndef_token db ".ifndef",0
make_if_token db ".if",0
make_elifdef_token db ".elifdef",0
make_elifndef_token db ".elifndef",0
make_elif_token db ".elif",0
make_else_token db ".else",0
make_endif_token db ".endif",0
make_defined_token db "defined",0
make_condition_operator db 0
make_condition_inactive db 0
make_condition_depth dw 0
make_condition_disabled dw 0
make_condition_arms dw 0
