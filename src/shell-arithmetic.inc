; The expression starts after $((. Leave SI after the closing pair.
shell_arithmetic:
    mov byte [U(shell_arithmetic_depth)], 0
    call shell_arithmetic_sum
    jc .done
    cmp word [si], '))'
    jne shell_arithmetic_error
    add si, 2
    clc
.done:
    ret

shell_arithmetic_sum:
    call shell_arithmetic_product
    jc .done
.next:
    call skip_spaces
    mov cl, [si]
    cmp cl, '+'
    je .operand
    cmp cl, '-'
    jne .complete
.operand:
    inc si
    push cx
    push ax
    call shell_arithmetic_product
    pop bx
    pop cx
    jc .done
    cmp cl, '-'
    je .subtract
    add ax, bx
    jo shell_arithmetic_error
    jmp .next
.subtract:
    sub bx, ax
    jo shell_arithmetic_error
    mov ax, bx
    jmp .next
.complete:
    clc
.done:
    ret

shell_arithmetic_product:
    call shell_arithmetic_unary
    jc .done
.next:
    call skip_spaces
    mov cl, [si]
    cmp cl, '*'
    je .operand
    cmp cl, '/'
    je .operand
    cmp cl, '%'
    jne .complete
.operand:
    inc si
    push cx
    push ax
    call shell_arithmetic_unary
    pop bx
    pop cx
    jc .done
    cmp cl, '*'
    je .multiply
    xchg ax, bx
    test bx, bx
    jz shell_arithmetic_error
    cmp ax, 0x8000
    jne .divide
    cmp bx, -1
    jne .divide
    xor dx, dx
    cmp cl, '%'
    jne shell_arithmetic_error
    jmp .remainder
.divide:
    cwd
    idiv bx
    cmp cl, '%'
    jne .next
.remainder:
    mov ax, dx
    jmp .next
.multiply:
    imul bx
    jo shell_arithmetic_error
    jmp .next
.complete:
    clc
.done:
    ret

shell_arithmetic_unary:
    cmp byte [U(shell_arithmetic_depth)], 12
    jae shell_arithmetic_error
    inc byte [U(shell_arithmetic_depth)]
    call .value
    dec byte [U(shell_arithmetic_depth)]
    ret
.value:
    call skip_spaces
    mov di, si
    cmp byte [di], '+'
    je .signed
    cmp byte [di], '-'
    jne .check_digit
.signed:
    inc di
.check_digit:
    mov al, [di]
    sub al, '0'
    cmp al, 9
    jbe .digits
    cmp byte [si], '+'
    je .positive
    cmp byte [si], '-'
    je .negative
    cmp byte [si], '('
    je .group
    jmp .variable
.digits:
    inc di
    mov al, [di]
    sub al, '0'
    cmp al, 9
    jbe .digits
    ; Reuse the signed decoder with a temporary terminator.
    mov cl, [di]
    push cx
    push di
    mov byte [di], 0
    call shell_signed_integer
    pop si
    pop cx
    mov [si], cl
    ret
.positive:
    inc si
    jmp shell_arithmetic_unary
.negative:
    inc si
    call shell_arithmetic_unary
    jc .done
    neg ax
    jo shell_arithmetic_error
    clc
.done:
    ret
.group:
    inc si
    call shell_arithmetic_sum
    jc .done
    cmp byte [si], ')'
    jne shell_arithmetic_error
    inc si
    clc
    ret
.variable:
    cmp word [si], '$?'
    je .status
    cmp byte [si], '$'
    jne .name
    inc si
.name:
    call shell_name
    jc .done
    push si
    call shell_checked_value
    jc .variable_done
    xor ax, ax
    cmp byte [si], 0
    je .variable_done
    call shell_signed_integer
.variable_done:
    pop si
    ret
.status:
    mov ax, [U(last_status)]
    add si, 2
    clc
    ret

shell_arithmetic_error:
    stc
    ret

shell_arithmetic_depth db 0
shell_arithmetic_message db "sh: invalid arithmetic expansion",13,10,0
