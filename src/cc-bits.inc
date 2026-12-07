; A parser returns AL zero for a value in the generated AX, or a short
; jump opcode when the generated flags already describe a comparison.
cc_expression:
    call cc_scalar_value
    jc .done
    call skip_spaces
    cmp byte [si], '?'
    jne .plain
    call cc_test_ax
    jc .done
    jmp cc_ternary_arms
.plain:
    clc
.done:
    ret

cc_scalar_value:
    call cc_assignment_or_value
    jc cc_boolean.done
    cmp word [si], '&&'
    je cc_logical_value
    cmp word [si], '||'
    je cc_logical_value

cc_boolean:
    test al, al
    jz .done
    call cc_room
    jc .done
    mov dl, al
    mov al, 0xb8              ; mov ax, 1 (keeps the comparison flags)
    stosb
    mov ax, 1
    stosw
    mov al, dl
    mov ah, 1                 ; skip DEC for a true comparison
    stosw
    mov al, 0x48
    stosb
    xor ax, ax
.done:
    ret

; BX holds the false jump. Both arms leave their result in AX and the
; true arm jumps over the false one at run time.
cc_ternary_arms:
    inc si
    push bx
    call cc_expression
    jc .discard
    mov bx, U(cc_colon_token)
    call cc_token
    jc .discard
    pop bx
    call cc_else_jump
    jc .done
    push dx
    call cc_expression
    pop bx
    jc .done
    jmp cc_patch
.discard:
    pop bx
.done:
    ret

; Assignment is right-associative and binds less tightly than comparisons.
cc_assignment_or_value:
    push si
    call cc_identifier
    jc .other
    call skip_spaces
    cmp byte [si], '='
    jne .other
    cmp byte [si+1], '='
    je .other
    call cc_lookup
    jnc .local
    call cc_find_global
    jc .other
    add sp, 2
    inc si
    call cc_global_value
    jmp .result
.local:
    call cc_pointer_symbol
    jnz .other
    add sp, 2
    inc si
    call cc_local_value
.result:
    jc .done
    xor ax, ax
.done:
    ret
.other:
    pop si
    jmp cc_bitwise_or

cc_logical_value:
    call cc_condition_value
    jc .done
    call cc_logic_from_condition
    jc .done
    call cc_room
    jc .done
    mov al, 0xb8              ; mov ax, 1 on the true path
    stosb
    mov ax, 1
    stosw
    mov ax, 0x02eb            ; skip the false result
    stosw
    call cc_patch
    mov ax, 0xc031            ; xor ax, ax on the false path
    stosw
.done:
    ret

%macro cc_bitwise 5
%1:
    call %2
    jc .done
.next:
    call skip_spaces
    cmp byte [si], %3
    jne .end
%if %3 = '|' || %3 = '&'
    cmp byte [si+1], %3
    je .end
%endif
    inc si
    call cc_boolean
    jc .done
    call cc_room
    jc .done
    push di
    mov al, 0x50              ; push ax
    stosb
    call %2
    jc .rhs
    call cc_boolean
.rhs:
    pop bx
    jc .done
    call cc_rhs_immediate
    jc .register
    mov al, %4
    stosb
    mov ax, cx
    stosw
    jmp .value
.register:
    call cc_room
    jc .done
    mov bl, %5
    call cc_binary
.value:
    xor ax, ax
    jmp .next
.end:
    clc
.done:
    ret
%endmacro

cc_bitwise cc_bitwise_or, cc_bitwise_xor, '|', 0x0d, 0x09
cc_bitwise cc_bitwise_xor, cc_bitwise_and, '^', 0x35, 0x31
cc_bitwise cc_bitwise_and, cc_equality, '&', 0x25, 0x21

; Walk either the equality table or the higher-precedence relational
; table. A comparison can remain a branch until another operator needs it.
%macro cc_compare_level 3
%1:
    call %2
    jc .done
.next:
    call skip_spaces
    push ax
    mov bx, U(%3)
.choose:
    mov dx, [bx]
    test dx, dx
    jz .end
    push bx
    mov bx, dx
    call asm_prefix
    pop bx
    jnc .matched
    add bx, 4
    jmp .choose
.matched:
    pop ax
    push word [bx+2]
    call cc_boolean
    jc .comparison
    call cc_room
    jc .comparison
    push di
    mov al, 0x50
    stosb
    call %2
    jc .rhs
    call cc_boolean
.rhs:
    pop bx
    jc .comparison
    call cc_emit_cmp
.comparison:
    pop dx
    jc .done
    mov al, dl
    jmp .next
.end:
    pop ax
    clc
.done:
    ret
%endmacro

cc_compare_level cc_equality, cc_relational, cc_equalities
cc_compare_level cc_relational, cc_shift_value, cc_relations

cc_shift_value:
    call cc_shift
    jc .done
    xor ax, ax
.done:
    ret

cc_emit_cmp:
    call cc_rhs_immediate
    jc .register
    mov al, 0x3d              ; cmp ax, imm16
    stosb
    mov ax, cx
    stosw
    clc
    ret
.register:
    call cc_room
    jc .done
    mov bl, 0x39              ; cmp ax, bx
    call cc_binary
    clc
.done:
    ret
