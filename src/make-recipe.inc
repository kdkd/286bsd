; Expand one bounded recipe line into the resident command buffer.
overlay_make_recipe:
    mov di, U(build_args)
    mov dx, 8
    call make_recipe_text
    jc .invalid
    mov byte [di], 0
    jmp ok
.invalid:
    say make_expansion_error
    mov ax, 2
    ret

; SI:CX is an input span, DI is the moving output pointer and DX is the
; remaining nesting limit. Recursive expansion handles variable aliases.
make_recipe_text:
    jcxz .done
.next:
    lodsb
    dec cx
    cmp al, '$'
    jne .literal
    jcxz .literal
    mov ah, [si]
    cmp ah, '$'
    je .dollar
    cmp ah, '@'
    je .target
    cmp ah, '<'
    je .dependency
    cmp ah, '('
    je .paren
    cmp ah, '{'
    jne .literal
    mov ah, '}'
    jmp .name
.paren:
    mov ah, ')'
.name:
    inc si
    dec cx
    mov bx, si
.closer:
    jcxz .bad
    lodsb
    dec cx
    cmp al, ah
    jne .closer
    push si
    push cx
    mov cx, si
    sub cx, bx
    dec cx
    mov si, bx
    call make_recipe_variable
    dec dx
    jz .depth
    call make_recipe_text
    inc dx
    jmp .rest
.depth:
    stc
.rest:
    pop cx
    pop si
    jc .bad
    jmp .advance
.dollar:
    inc si
    dec cx
.literal:
    cmp di, U(build_args)+LINE_MAX
    jae .bad
    stosb
.advance:
    jcxz .done
    jmp .next
.done:
    clc
    ret
.bad:
    stc
    ret
.target:
    mov bx, [U(make_rule_name)]
    mov ah, ':'
    jmp .automatic
.dependency:
    mov bx, U(make_rule_text)
    xor ah, ah
.automatic:
    inc si
    dec cx
.copy:
    mov al, [bx]
    cmp al, ' '
    jbe .advance
    cmp al, ah
    je .advance
    cmp di, U(build_args)+LINE_MAX
    jae .bad
    stosb
    inc bx
    jmp .copy

; Resolve a simple NAME = value assignment. A later assignment wins.
; The manifest and value spans stay intact until the recipe completes.
make_recipe_variable:
    push di
    push dx
    mov [U(make_variable_name)], si
    mov [U(make_variable_size)], cx
    mov word [U(make_value_size)], 0
    test cx, cx
    jz .result
    cmp cx, 2
    jne .manifest
    cmp word [si], 'CC'
    jne .manifest
    mov word [U(make_value)], U(make_default_cc)
    mov word [U(make_value_size)], 2
.manifest:
    mov si, U(make_manifest_buffer)
    mov cx, [U(make_manifest_size)]
.line:
    call next_text_line
    jc .result
    mov dx, [U(make_variable_size)]
    cmp bx, dx
    jbe .line
    cmp byte [di], 9
    je .line
    push si
    push cx
    mov si, [U(make_variable_name)]
    mov cx, dx
    repe cmpsb
    jne .restore
    sub bx, dx
    call .spaces
    jz .restore
    cmp byte [di], '='
    jne .restore
    inc di
    dec bx
    call .spaces
    mov [U(make_value)], di
    mov [U(make_value_size)], bx
.restore:
    pop cx
    pop si
    jmp .line
.spaces:
    test bx, bx
    jz .nonspace
    cmp byte [di], ' '
    je .skip_space
    cmp byte [di], 9
    jne .nonspace
.skip_space:
    inc di
    dec bx
    jmp .spaces
.nonspace:
    test bx, bx
    ret
.result:
    mov si, [U(make_value)]
    mov cx, [U(make_value_size)]
    pop dx
    pop di
    ret

make_default_cc db "cc"
make_expansion_error db "make: invalid, recursive, or long recipe expansion",13,10,0
make_variable_name dw 0
make_variable_size dw 0
make_value dw 0
make_value_size dw 0
