%define MAKE_TEST_INVERT 1
%define MAKE_TEST_FUNCTION 2
%define MAKE_TEST_ALTERNATE 4
%define MAKE_TEST_EMPTY 8
%define MAKE_TEST_EXISTS 16
%define MAKE_ARM_TAKEN 1
%define MAKE_ARM_ELSE 2
%define MAKE_LESS 1
%define MAKE_EQUAL 2
%define MAKE_GREATER 4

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
    mov ax, MAKE_TEST_FUNCTION
    jmp .compare
.elifdef:
    mov ax, MAKE_TEST_ALTERNATE
    jmp .compare
.elifndef:
    mov ax, MAKE_TEST_ALTERNATE | MAKE_TEST_INVERT
    jmp .compare
.elif:
    mov ax, MAKE_TEST_ALTERNATE | MAKE_TEST_FUNCTION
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
    test dl, MAKE_TEST_FUNCTION
    jz .name_start
    push si
    mov bx, U(make_defined_token)
    call asm_prefix
    jnc .function_argument
    mov bx, U(make_empty_token)
    call asm_prefix
    jc .try_exists
    or dl, MAKE_TEST_EMPTY
    jmp .function_argument
.try_exists:
    mov bx, U(make_exists_token)
    call asm_prefix
    jc .strings
    or dl, MAKE_TEST_EXISTS
.function_argument:
    call skip_spaces
    cmp byte [si], '('
    jne .strings
    add sp, 2
    inc si
    call skip_spaces
    test dl, MAKE_TEST_EXISTS
    jnz .exists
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
    test dl, MAKE_TEST_FUNCTION
    jz .end_argument
    test dl, MAKE_TEST_EMPTY
    jnz .empty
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
    jmp .select
.empty:
    ; Reuse the directive's bytes to turn its argument into a reference.
    push dx
    cmp byte [si], ':'
    je .modifier
    push si
    call skip_spaces
    cmp byte [si], ')'
    jne .empty_close_error
    inc si
    call make_condition_end
    pop si
    jc .empty_error
    mov byte [si], ')'
    inc si
    jmp .reference
.modifier:
    mov si, di
    call make_condition_count
    mov ah, ')'
    mov dx, MAKE_REFERENCE_DEPTH
    call make_reference_end
    jc .empty_error
    push si
    call make_condition_end
    pop si
    jc .empty_error
.reference:
    mov byte [si], 0
    lea si, [di-2]
    mov word [si], '$('
    pop dx
    call make_condition_skipped
    jnz .nonempty
    push dx
    mov di, U(build_args)
    call make_condition_expand
.evaluated:
    pop dx
    jc .bad
    xor ax, ax
    cmp di, U(build_args)
    jne .select
    inc ax
    jmp .select
.empty_close_error:
    pop si
.empty_error:
    pop dx
    jmp .bad
.nonempty:
    xor ax, ax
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
.exists:
    push dx
    call make_condition_skipped
    call make_condition_exists
    jmp .predicate
.strings:
    pop si
    push dx
    call make_condition_skipped
    call make_condition_compare
.predicate:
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

; An alternate ignores its own disabled bit until an earlier arm wins.
make_condition_skipped:
    mov al, [U(make_condition_disabled)]
    test dl, MAKE_TEST_ALTERNATE
    jz .result
    shr al, 1
    test byte [U(make_condition_arms)], MAKE_ARM_TAKEN
    jz .result
    or al, 1
.result:
    test al, al
    ret

make_condition_end:
    call skip_spaces
    je .done
    cmp byte [si], '#'
    je .done
    stc
    ret
.done:
    clc
    ret

; A path may be quoted or expanded, and is relative to make's directory.
make_condition_exists:
    mov [U(make_condition_inactive)], al
    mov bx, si
    xor dx, dx
.scan:
    lodsb
    test al, al
    jz .bad
    cmp dl, 39
    je .quoted
    cmp al, 92
    je .escape
    test dl, dl
    jnz .quoted
    cmp al, ')'
    je .close
    cmp al, 39
    je .quote
    cmp al, '"'
    jne .scan
.quote:
    mov dl, al
    jmp .scan
.quoted:
    cmp al, dl
    jne .scan
    xor dl, dl
    jmp .scan
.escape:
    cmp byte [si], 0
    je .bad
    inc si
    jmp .scan
.close:
    mov byte [si-1], 0
    call make_condition_end
    jc .bad
    mov si, bx
    call shell_path_word
    jc .bad
    jnz .bad
    cmp byte [U(make_condition_inactive)], 0
    jne .absent
    mov si, dx
    mov di, U(build_args)
    call make_condition_expand
    jc .bad
    cmp di, U(build_args)
    je .absent
    mov byte [di], 0
    mov si, U(build_args)
    call file_kind
    jc .absent
    mov al, 1
    clc
    ret
.absent:
    xor ax, ax
    ret
.bad:
    stc
    ret

; Expand two operands in a live branch. AL is nonzero in a skipped arm.
make_condition_compare:
    mov [U(make_condition_inactive)], al
    mov byte [U(make_condition_quoted)], 0
    call make_condition_word
    jc .bad
    push dx
    lodsb
    cmp al, '<'
    je .op_less
    cmp al, '>'
    je .op_greater
    cmp al, '='
    je .op_equal
    cmp al, '!'
    jne .discard
    mov al, MAKE_LESS | MAKE_GREATER
    jmp .require_equals
.op_equal:
    mov al, MAKE_EQUAL
.require_equals:
    cmp byte [si], '='
    jne .discard
    inc si
    jmp .operator
.op_less:
    mov al, MAKE_LESS
    jmp .allow_equals
.op_greater:
    mov al, MAKE_GREATER
.allow_equals:
    cmp byte [si], '='
    jne .operator
    or al, MAKE_EQUAL
    inc si
.operator:
    mov [U(make_condition_operator)], al
    cmp byte [si], ' '
    ja .discard
    call skip_spaces
    call make_condition_word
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
    cmp byte [U(make_condition_quoted)], 0
    jne .string
    push si
    call make_condition_number
    pop si
    jc .string
    push si
    push dx
    push ax
    mov si, U(build_args)
    call make_condition_number
    pop bx
    pop cx
    pop si
    jc .string
    cmp dx, cx
    jl .less
    jg .greater
    cmp ax, bx
    jb .less
    ja .greater
    jmp .equal
.less:
    mov al, MAKE_LESS
    jmp .result
.greater:
    mov al, MAKE_GREATER
    jmp .result
.string:
    mov al, [U(make_condition_operator)]
    cmp al, MAKE_EQUAL
    je .string_compare
    cmp al, MAKE_LESS | MAKE_GREATER
    jne .bad
.string_compare:
    mov di, U(build_args)
    call same
    je .equal
    mov al, MAKE_LESS | MAKE_GREATER
    jmp .result
.equal:
    mov al, MAKE_EQUAL
.result:
    and al, [U(make_condition_operator)]
    jz .done
    mov al, 1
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

make_condition_word:
    cmp byte [si], '"'
    je .quoted
    cmp byte [si], 39
    jne shell_string_word
.quoted:
    mov byte [U(make_condition_quoted)], 1
    jmp shell_string_word

; Parse an unquoted signed 32-bit decimal or hexadecimal operand.
make_condition_number:
    push bp
    xor bp, bp
    cmp byte [si], '-'
    jne .plus
    inc bp
    inc si
    jmp .base
.plus:
    cmp byte [si], '+'
    jne .base
    inc si
.base:
    mov cx, 10
    cmp byte [si], '0'
    jne .start
    mov al, [si+1]
    or al, 32
    cmp al, 'x'
    jne .start
    add si, 2
    mov cl, 16
.start:
    xor bx, bx
    xor di, di
.digit:
    lodsb
    sub al, '0'
    cmp al, 9
    jbe .value
    sub al, 'A'-'0'
    and al, ~32
    cmp al, 5
    ja .bad
    add al, 10
.value:
    cmp al, cl
    jae .bad
    xor ah, ah
    push ax
    mov ax, di
    mul cx
    mov di, ax
    mov ax, bx
    mov bx, dx
    mul cx
    add di, dx
    adc bx, 0
    pop dx
    add ax, dx
    adc di, 0
    adc bx, 0
    test bx, bx
    jnz .bad
    mov bx, ax
    cmp byte [si], 0
    jne .digit
    mov dx, di
    test bp, bp
    jz .positive
    cmp dx, 0x8000
    ja .bad
    jb .negative
    test ax, ax
    jnz .bad
.negative:
    neg ax
    adc dx, 0
    neg dx
    jmp .ready
.positive:
    test dx, dx
    js .bad
.ready:
    pop bp
    clc
    ret
.bad:
    pop bp
    stc
    ret

make_condition_expand:
    call make_condition_count
    mov dx, MAKE_REFERENCE_DEPTH
    jmp make_recipe_text

make_condition_count:
    mov bx, si
.byte:
    cmp byte [bx], 0
    je .length
    inc bx
    jmp .byte
.length:
    sub bx, si
    mov cx, bx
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
make_empty_token db "empty",0
make_exists_token db "exists",0
make_condition_operator db 0
make_condition_inactive db 0
make_condition_quoted db 0
make_condition_depth dw 0
make_condition_disabled dw 0
make_condition_arms dw 0
