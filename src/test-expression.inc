; Status 0 is true and 1 is false. Both operands are checked for syntax.
test_or:
    call test_and
.next:
    cmp ax, 2
    je .done
    mov dx, '-o'
    call test_connective
    jnc .done
    push ax
    call test_and
    pop dx
    cmp ax, 2
    je .done
    and ax, dx
    jmp .next
.done:
    ret

test_and:
    call test_factor
.next:
    cmp ax, 2
    je .done
    mov dx, '-a'
    call test_connective
    jnc .done
    push ax
    call test_factor
    pop dx
    cmp ax, 2
    je .done
    or ax, dx
    jmp .next
.done:
    ret

; Consume the connective in DX only when the next complete word matches.
test_connective:
    cmp bp, [U(test_end)]
    jae .absent
    mov si, [ds:bp]
    cmp word [si], dx
    jne .absent
    cmp byte [si+2], 0
    jne .absent
    add bp, 2
    stc
    ret
.absent:
    clc
    ret

test_factor:
    cmp byte [U(test_depth)], 12
    jae test_invalid
    inc byte [U(test_depth)]
    call .primary
    dec byte [U(test_depth)]
    ret
.primary:
    cmp bp, [U(test_end)]
    jae test_invalid
    mov bx, bp
    mov si, [bx]
    lea di, [bp+4]
    cmp di, [U(test_end)]
    jae .single_or_unary
    push si
    mov si, [bx+2]
    call test_binary_probe
    pop si
    jc .binary
.single_or_unary:
    lea di, [bp+2]
    cmp di, [U(test_end)]
    jae .single
    cmp word [si], '!'
    je .negate
    cmp word [si], '('
    je .group
    cmp word [si], '-a'
    je .single
    cmp word [si], '-o'
    je .single
    cmp byte [si], '-'
    jne .single
    cmp byte [si+2], 0
    jne .single
    mov di, U(test_unary)
    add bp, 4
    jmp .evaluate
.binary:
    mov di, U(test_binary)
    add bp, 6
    jmp .evaluate
.single:
    cmp byte [U(test_groups)], 0
    je .string
    cmp word [si], ')'
    je test_invalid
.string:
    mov di, U(test_nonempty)
    add bp, 2
.evaluate:
    mov byte [U(test_negate)], 0
    push bp
    call di
    pop bp
    ret
.negate:
    add bp, 2
    call test_factor
    cmp ax, 2
    je .done
    xor al, 1
.done:
    ret
.group:
    add bp, 2
    inc byte [U(test_groups)]
    call test_or
    dec byte [U(test_groups)]
    cmp ax, 2
    je .done
    cmp bp, [U(test_end)]
    jae test_invalid
    mov si, [ds:bp]
    cmp word [si], ')'
    jne test_invalid
    add bp, 2
    ret

; An explicit binary test takes precedence over a unary-looking operand.
test_binary_probe:
    call test_string_operator
    jc .present
    cmp byte [si], '-'
    jne .absent
    cmp byte [si+3], 0
    jne .absent
    mov ax, [si+1]
    cmp ax, 'nt'
    je .present
    cmp ax, 'ot'
    je .present
    mov di, U(test_numbers)
    mov cx, 6
    repne scasw
    jne .absent
.present:
    stc
    ret
.absent:
    clc
    ret

; Return a complete string comparison operator in AX.
test_string_operator:
    mov ax, [si]
    cmp ax, '='
    je test_binary_probe.present
    cmp ax, '<'
    je test_binary_probe.present
    cmp ax, '>'
    je test_binary_probe.present
    cmp ax, '=='
    je .double
    cmp ax, '!='
    jne test_binary_probe.absent
.double:
    cmp byte [si+2], 0
    je test_binary_probe.present
    jmp test_binary_probe.absent
