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
    jne short .try_or
    jmp near cc_logical_value
.try_or:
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

; Scalar assignments return the new value and associate from the right.
cc_assignment_or_value:
    push si
    call cc_identifier
    jc .other
    call skip_spaces
    cmp byte [si+1], '='
    jne .single
    push si
    call cc_compound_opcode
    pop si
    jnc .lookup
    jmp .other
.single:
    cmp byte [si], '='
    jne .other
.lookup:
    call cc_lookup
    jnc .local
    call cc_find_scalar_global
    jc .other
    pop dx
    call cc_update_global
    jmp .result
.local:
    call cc_pointer_symbol
    jnz .other
    pop dx
    call cc_update_local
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

%macro cc_bitwise 4
%1:
    call %2
    mov bx, U(%%operator)
    jmp cc_bitwise_next
%%operator:
    db %3, %4
    dw U(%2)
%endmacro

cc_bitwise cc_bitwise_or, cc_bitwise_xor, '|', 0x09
cc_bitwise cc_bitwise_xor, cc_bitwise_and, '^', 0x31
cc_bitwise cc_bitwise_and, cc_equality, '&', 0x21

; BX names the operator and its higher-precedence parser. Save it only
; when a right operand must be parsed, leaving the no-operator path cheap.
cc_bitwise_next:
    jc cc_bitwise_done
    call skip_spaces
    mov dl, [bx]
    cmp [si], dl
    jne cc_bitwise_end
    cmp dl, '^'
    je .consume
    cmp [si+1], dl
    je cc_bitwise_end
.consume:
    inc si
    push bx
    call cc_begin_binary
    jc .discard
    pop dx
    push dx
    push bx
    mov bx, dx
    call word [bx+2]
    call cc_boolean_rhs
    pop bx
    pop dx
    jc cc_bitwise_done
    push bx
    mov bx, dx
    mov al, [bx+1]
    pop bx
    push dx
    call cc_binary_rhs
    pop bx
    mov ax, 0
    jmp cc_bitwise_next
.discard:
    pop bx
    ret
cc_bitwise_end:
    clc
cc_bitwise_done:
    ret

; Walk either the equality table or the higher-precedence relational
; table. A comparison can remain a branch until another operator needs it.
%macro cc_compare_level 3
%1:
    call %2
    jc .done
.next:
    mov bx, U(%3)
    call cc_find_relation
    jc .end
    push word [bx+2]
    call cc_begin_binary
    jc .comparison
    push bx
    call %2
    call cc_boolean_rhs
    pop bx
    jc .comparison
    call cc_emit_cmp
.comparison:
    pop dx
    jc .done
    mov al, dl
    jmp .next
.end:
    clc
.done:
    ret
%endmacro

cc_compare_level cc_equality, cc_relational, cc_equalities
cc_compare_level cc_relational, cc_shift_value, cc_relations

cc_find_relation:
    call skip_spaces
    push ax
.next:
    mov dx, [bx]
    test dx, dx
    jz .missing
    push bx
    mov bx, dx
    call asm_prefix
    pop bx
    jnc .found
    add bx, 4
    jmp .next
.missing:
    stc
.found:
    pop ax
    ret

; Materialize the left operand and remember the generated push at BX.
cc_begin_binary:
    call cc_boolean
    jc .done
    call cc_room
    jc .done
    mov bx, di
    mov al, 0x50
    stosb
.done:
    ret

cc_boolean_rhs:
    jnc cc_boolean
    ret

cc_shift_value:
    call cc_shift
    jc .done
    xor ax, ax
.done:
    ret

cc_emit_cmp:
    mov al, 0x39              ; cmp ax, bx
    jmp cc_binary_rhs
