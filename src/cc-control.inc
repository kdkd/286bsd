; A statement block ends at its closing brace. Branches use a short
; conditional jump over a 16-bit near jump, both available on the 286.
%macro CC_BEGIN_LOOP 0
    push word [U(cc_loop_start)]
    push word [U(cc_breaks)]
    mov [U(cc_loop_start)], di
    and word [U(cc_breaks)], byte 0
%endmacro

cc_block:
.next:
    mov bx, U(token_close)
    call cc_token
    jnc .done
    call cc_statement
    jnc .next
.done:
    ret

cc_statement:
%ifdef CF_COMMAND_OVERLAYS
    call cc_register_hint
    jnc .storage
    mov bx, U(token_auto)
    call cc_token
    jc .ordinary_type
.storage:
    call cc_integer_type
    jnc cc_declare
    call cc_char_type
    jnc cc_declare_char
    ret
.ordinary_type:
%endif
    call cc_integer_type
    jnc cc_declare
%ifdef CF_COMMAND_OVERLAYS
    call cc_char_type
    jnc cc_declare_char
%endif
    mov bx, U(cc_statement_words)
    call cc_find_token
    jc .assignment
    jmp ax
.return:
%ifdef CF_COMMAND_OVERLAYS
    mov al, [U(cc_return_type)]
    test al, CC_FUNC_RET_VOID
    jnz .return_ready
    test al, CC_FUNC_RET_POINTER
    je .return_int
    call cc_pointer_in_ax
    jmp .return_ready
.return_int:
%endif
    call cc_expression
.return_ready:
    jc .error
    call cc_end_statement
    jc .error
    call cc_room
    jc .error
    jmp cc_return_code
.exit_call:
    mov ax, W(worker_exit)
    call cc_integer_function
    jc .error
    jmp cc_end_statement
.while:
    CC_BEGIN_LOOP
    call cc_control_body
    jc .loop_restore
    push bx
    call cc_loop_end
    pop bx
    jc .loop_restore
    call cc_patch
    jmp .loop_restore
.for:
    mov bx, U(token_lparen)
    call cc_token
    jnc short .for_ready
    jmp near .error
.for_ready:
%ifdef CF_EXTENDED_IO
    jmp cc_for_clauses
%else
    mov bx, U(token_semi)
    call cc_token
    jc .error
    call cc_token
    jc .error
    call cc_right_paren
    jc .error
    CC_BEGIN_LOOP
    call cc_statement
    jc .loop_restore
    call cc_loop_end
%endif
.loop_restore:
    pop word [U(cc_breaks)]
    pop word [U(cc_loop_start)]
    ret
.if:
    call cc_control_body
    jc .error
    push bx
    mov bx, U(token_else)
    call cc_token
    jc .no_else
    pop bx
    call cc_else_jump
    jc .error
    push dx
    call cc_statement
    jc .pop_error
    pop bx
    jmp cc_patch
.no_else:
    pop bx
    jmp cc_patch
.assignment:
%ifdef CF_COMMAND_OVERLAYS
    call cc_has_prefix_bump
    jz .prefix_bump
    call cc_defined_call
    jnc .defined
%endif
    call cc_find_fd_call
%ifdef CF_COMMAND_OVERLAYS
    jc .name
%else
    jc .nullary
%endif
    call ax
    jc .error
    jmp cc_end_statement
%ifndef CF_COMMAND_OVERLAYS
.nullary:
    call cc_find_nullary
    jc .name
    call cc_nullary_function
    jc .error
    jmp cc_end_statement
%endif
.name:
    call cc_identifier
    jc .error
    call cc_lookup
    jnc cc_assign
%ifdef CF_COMMAND_OVERLAYS
    call cc_find_array
%else
    call cc_array_symbol
%endif
    je cc_array_write
%ifdef CF_COMMAND_OVERLAYS
    call cc_find_scalar_global
    jc .helper
    call cc_update_global
    jc .error
    jmp cc_end_statement
.helper:
%endif
    call cc_user_call
    jc .error
    jmp cc_end_statement
%ifdef CF_COMMAND_OVERLAYS
.defined:
    call cc_user_call.invoke
    jc .error
    jmp cc_end_statement
.prefix_bump:
    call cc_prefix_bump
    jc .error
    jmp cc_end_statement
%endif
.pop_error:
    pop ax
.error:
    stc
.done:
    ret

cc_statement_words:
    dw U(token_open), U(cc_block)
%ifdef CF_COMMAND_OVERLAYS
    dw U(token_semi), U(cc_statement.done)
%endif
    dw U(token_return), U(cc_statement.return)
    dw U(token_exit), U(cc_statement.exit_call)
%ifdef CF_COMMAND_OVERLAYS
    dw U(token_star), U(cc_deref_write)
%else
    dw U(token_char), U(cc_declare_array)
%endif
%ifndef CF_COMMAND_OVERLAYS
    dw U(token_puts), U(cc_puts)
    dw U(token_fputs), U(cc_fputs)
    dw U(token_putchar), U(cc_putchar)
    dw U(token_sleep), U(cc_sleep)
%endif
    dw U(token_while), U(cc_statement.while)
%ifdef CF_COMMAND_OVERLAYS
    dw U(token_do), U(cc_do_statement)
%endif
    dw U(token_for), U(cc_statement.for)
    dw U(token_if), U(cc_statement.if)
    dw U(cc_switch_token), U(cc_switch)
    dw U(token_break), U(cc_break)
    dw U(token_continue), U(cc_continue)
    dw 0

%ifdef CF_COMMAND_OVERLAYS
; The initial jump skips the continue trampoline. Once the body is
; compiled, patch the trampoline to the trailing condition.
cc_do_statement:
    call cc_room
    jc .done
    mov ax, 0x03eb              ; Short jump over the three-byte trampoline.
    stosw
    CC_BEGIN_LOOP
    mov al, 0xe9
    stosb
    push di                     ; Continue trampoline displacement.
    stosw
    push di                     ; First instruction of the body.
    call cc_statement
    jc .discard_both
    pop dx
    pop bx
    push dx
    call cc_patch
    mov bx, U(token_while)
    call cc_token
    jc .discard_body
    call cc_control_test
    jc .discard_body
    push bx
    call cc_end_statement
    pop bx
    jc .discard_body
    pop word [U(cc_loop_start)]
    push bx
    call cc_loop_end
    pop bx
    jc .restore
    call cc_patch
.restore:
    jmp cc_statement.loop_restore
.discard_both:
    pop ax
.discard_body:
    pop ax
    stc
    jmp .restore
.done:
    ret
%endif

%ifdef CF_EXTENDED_IO
; Lay out the condition, update, and body in source order. The first
; iteration skips the update, and continue returns to it.
cc_for_clauses:
    mov bx, U(token_semi)
    call cc_for_action
    jc cc_call_error
    CC_BEGIN_LOOP
    mov bx, U(token_semi)
    call cc_token
    jnc .no_condition
    call cc_logic
    jc cc_statement.loop_restore
    push bx
    call cc_end_statement
    pop bx
    jc cc_statement.loop_restore
    jmp .update
.no_condition:
    xor bx, bx
.update:
    push bx                     ; optional false exit patch
    call cc_right_paren
    jnc .body
    call cc_room
    jc .discard_exit
    mov al, 0xe9
    stosb
    push di                     ; jump over the update on entry
    stosw
    push di                     ; continue target
    call cc_for_action
    jc .discard_update
    call cc_jump_loop
    jc .discard_update
    pop word [U(cc_loop_start)]
    pop bx
    call cc_patch
.body:
    call cc_statement
    jc .discard_exit
    call cc_loop_end
    jc .discard_exit
    pop bx
    test bx, bx
    jz cc_statement.loop_restore
    call cc_patch
    jmp cc_statement.loop_restore
.discard_update:
    add sp, 4
.discard_exit:
    pop bx
    stc
    jmp cc_statement.loop_restore

; Accept an empty clause or updates to existing variables.
cc_for_action:
    push bx
    call cc_token
    jnc .restore
.update:
%ifdef CF_COMMAND_OVERLAYS
    call skip_spaces
    call cc_has_prefix_bump
    jnz .name
    call cc_prefix_bump
    jmp .finish
.name:
%endif
    call cc_identifier
    jc .restore
    call cc_lookup
%ifdef CF_COMMAND_OVERLAYS
    jnc .local
    call cc_array_symbol
    je .invalid
    call cc_find_scalar_global
    jc .restore
    call cc_update_global
    jmp .finish
.local:
%else
    jc .restore
%endif
    call cc_update_local
.finish:
%ifdef CF_COMMAND_OVERLAYS
    jc .restore
    mov bx, U(token_comma)
    call cc_token
    jnc .update
    pop bx
    jmp cc_token
.invalid:
    stc
%else
    pop bx
    jc .done
    jmp cc_token
%endif
.restore:
    pop bx
.done:
    ret
%endif

cc_break:
    cmp word [U(cc_breaks)], -1
    je cc_call_error
    call cc_jump_statement
    jc .done
    mov al, 0xe9
    stosb
    mov ax, [U(cc_breaks)]
    mov [U(cc_breaks)], di
    stosw
.done:
    ret

cc_continue:
    cmp word [U(cc_loop_start)], 0
    je cc_call_error
    call cc_jump_statement
    jc .done
    jmp cc_jump_loop
.done:
    ret

cc_jump_statement:
    mov bx, U(token_semi)
    call cc_token
    jc .done
    jmp cc_room
.done:
    ret

cc_loop_end:
    call cc_jump_loop
    jc .failed
    mov bx, [U(cc_breaks)]
    jmp cc_patch_chain
.failed:
    ret

; Follow unresolved near-jump operands and patch each to DI.
cc_patch_chain:
.patch:
    test bx, bx
    jz .done
    mov dx, [bx]
    call cc_patch
    mov bx, dx
    jmp .patch
.done:
    ret

cc_jump_loop:
    call cc_room
    jc .done
    mov al, 0xe9
    stosb
    mov ax, [U(cc_loop_start)]
    sub ax, di
    sub ax, 2
%ifdef CF_COMMAND_OVERLAYS
    ; Loop targets have already been emitted. A short jump ends one byte earlier.
    cmp ax, -129
    jb .emit
    inc ax
    mov ah, al
    mov al, 0xeb
    dec di
.emit:
%endif
    stosw
    clc
.done:
    ret

; Emit the test and body, leaving the final false jump operand in BX.
cc_control_body:
    call cc_control_test
    jc .done
    push bx
    call cc_statement
    pop bx
.done:
    ret

cc_control_test:
    mov bx, U(token_lparen)
    call cc_token
    jc .done
    call cc_logic
    jc .done
    push bx
    call cc_right_paren
    pop bx
.done:
    ret

; A conjunction tests left to right. Its first false term jumps to the
; next disjunction, or to the caller's false exit when no alternatives remain.
cc_logic:
%ifdef CF_COMMAND_OVERLAYS
    call cc_assignment_or_value
    jc cc_condition_value.done
    call cc_condition_value
    jc .done
    call cc_logic_from_condition
    jc .done
    call skip_spaces
    cmp byte [si], '?'
    jne .plain
    call cc_ternary_arms
    jc .done
    jmp cc_test_ax
.plain:
    clc
.done:
    ret

cc_test_ax:
    xor ax, ax
    call cc_condition_value
    jc cc_condition_value.done
    jmp cc_false_jump

cc_logic_from_condition:
    push word [U(cc_logic_false)]
    push word [U(cc_logic_true)]
%endif
    mov word [U(cc_logic_false)], 0
    mov word [U(cc_logic_true)], 0
%ifdef CF_COMMAND_OVERLAYS
    jmp .term
%endif
.next:
    call cc_condition
    jc .done
.term:
    call cc_false_jump
    jc .done
    cmp word [si], '&&'
    je .and
    cmp word [si], '||'
    je .or
    push bx
    sub di, 3                 ; earlier false terms use this final near jump
    mov bx, [U(cc_logic_false)]
    call cc_patch_chain
    add di, 3
    mov bx, [U(cc_logic_true)]
    call cc_patch_chain
    pop bx
    clc
%ifdef CF_COMMAND_OVERLAYS
    jmp .done
%else
    ret
%endif
.and:
    call .link_false
    add si, 2
    jmp .next
.or:
    call .link_false
    call cc_room
    jc .done
    mov al, 0xe9
    stosb
    mov ax, [U(cc_logic_true)]
    mov [U(cc_logic_true)], di
    stosw
    mov bx, [U(cc_logic_false)]
    call cc_patch_chain
    mov word [U(cc_logic_false)], 0
    add si, 2
    jmp .next
.link_false:
    mov ax, [U(cc_logic_false)]
    mov [bx], ax
    mov [U(cc_logic_false)], bx
%ifdef CF_COMMAND_OVERLAYS
    ret
%endif
.done:
%ifdef CF_COMMAND_OVERLAYS
    pop word [U(cc_logic_true)]
    pop word [U(cc_logic_false)]
%endif
    ret

; A true short jump skips the near jump reserved for the false exit.
cc_false_jump:
    call cc_room
    jc .done
    mov ah, 3
    stosw
    mov al, 0xe9
    stosb
    mov bx, di
    xor ax, ax
    stosw
.done:
    ret

; Finish the true arm and patch the earlier false jump to its alternate.
cc_else_jump:
    call cc_room
    jc .done
    mov al, 0xe9
    stosb
    mov dx, di
    xor ax, ax
    stosw
    jmp cc_patch
.done:
    ret

cc_patch:
    mov ax, di
    sub ax, bx
    sub ax, 2
    mov [bx], ax
    clc
    ret

cc_condition:
%ifdef CF_COMMAND_OVERLAYS
    call cc_bitwise_or
    jc cc_condition_value.done
cc_condition_value:
    test al, al
    jnz .done
%else
    call cc_expression
    jc .done
    call skip_spaces
    mov bx, U(cc_relations)
.choose:
    mov dx, [bx]
    test dx, dx
    jz .truth
    push bx
    mov bx, dx
    call asm_prefix
    pop bx
    jc .next
    call cc_room
    jc .done
    push di
    mov al, 0x50
    stosb
    push word [bx+2]
    call cc_expression
    pop dx
    pop bx
    jc .done
    call cc_rhs_immediate
    jc .register
    mov al, 0x3d               ; cmp ax, imm16
    stosb
    mov ax, cx
    stosw
    jmp .branch_code
.register:
    call cc_room
    jc .done
    mov ax, 0xc389
    stosw
    mov al, 0x58
    stosb
    mov ax, 0xd839             ; cmp ax, bx
    stosw
.branch_code:
    mov al, dl
    clc
.done:
    ret
.next:
    add bx, 4
    jmp .choose
%endif
.truth:
    call cc_room
    jc .done
    mov ax, 0xc085             ; test ax, ax
    stosw
    mov al, 0x75
    clc
    ret
%ifdef CF_COMMAND_OVERLAYS
.done:
    ret
%endif

token_exit db "exit",0
token_if db "if",0
token_else db "else",0
token_while db "while",0
%ifdef CF_COMMAND_OVERLAYS
token_do db "do",0
%endif
token_for db "for",0
token_break db "break",0
token_continue db "continue",0
cc_loop_start dw 0
cc_breaks dw -1
cc_logic_false dw 0
cc_logic_true dw 0
%ifdef CF_COMMAND_OVERLAYS
cc_equalities:
%else
cc_relations:
%endif
    dw U(rel_equal), 0x74
    dw U(rel_not_equal), 0x75
%ifdef CF_COMMAND_OVERLAYS
    dw 0
cc_relations:
%endif
    dw U(rel_less_equal), 0x7e
    dw U(rel_greater_equal), 0x7d
    dw U(rel_less), 0x7c
    dw U(rel_greater), 0x7f
    dw 0
rel_equal db "==",0
rel_not_equal db "!=",0
rel_less_equal db "<=",0
rel_greater_equal db ">=",0
rel_less db "<",0
rel_greater db ">",0

%include "cc-switch.inc"
