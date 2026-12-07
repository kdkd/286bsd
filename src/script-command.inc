%define IF_SKIP 1
%define IF_TAKEN 2
%define IF_OUTER 4
%define IF_ELSE 8
%define IF_EXPECT_THEN 16
%define IF_CASE 32
%define IF_CASE_PATTERN 64
%define IF_FOR 128
%define IF_LIMIT 4
%define LOOP_WHILE 1
%define LOOP_UNTIL 2
%define LOOP_RETEST 4
%define LOOP_FINISHED 8

script_command:
    mov bx, [U(script_depth)]
    test bx, bx
    jz .keyword
    test byte [U(script_arms)+bx-2], IF_CASE_PATTERN
    jnz .control
.keyword:
    mov ax, [si]
    cmp ax, 'if'
    je .control
    cmp ax, 'el'
    je .control
    cmp ax, 'th'
    je .control
    cmp ax, 'fi'
    je .control
    cmp ax, 'ca'
    je .control
    cmp ax, 'es'
    je .control
    cmp ax, ';;'
    je .control
    cmp ax, 'fo'
    je .control
    cmp ax, 'do'
    je .control
    cmp ax, 'br'
    je .control
    cmp ax, 'co'
    je .control
    cmp ax, 'wh'
    je .control
    cmp ax, 'un'
    je .control
.ordinary:
    mov bx, [U(script_depth)]
    test bx, bx
    jz script_invoke
    test byte [U(script_arms)+bx-2], IF_EXPECT_THEN
    jnz script_conditional_error
    test byte [U(script_arms)+bx-2], IF_SKIP
    jnz .status
    push bx
    call script_invoke
    pop bx
    mov [U(script_results)+bx-2], ax
    ret
.control:
    call script_prepare_control
    test ax, ax
    jz .ordinary
    cmp ax, 3
    je .condition
    cmp ax, 4
    je .status
    cmp ax, 5
    je .ordinary
    cmp ax, 6
    je .inline_end
    mov byte [U(script_stop)], 1
    ret
.condition:
    xor cx, cx
    xchg cl, [U(script_errexit)]
    push cx
    call script_invoke
    pop cx
    mov [U(script_errexit)], cl
    cmp byte [U(script_stop)], 0
    jne .condition_return
    mov cx, ax
    call script_commit_condition
    cmp ax, 4
    jne .condition_return
.status:
    mov ax, [U(last_status)]
.condition_return:
    ret
.inline_end:
    call .ordinary
    mov bx, [U(script_depth)]
    or byte [U(script_arms)+bx-2], IF_CASE_PATTERN | IF_SKIP
    ret

script_conditional_error:
    mov byte [U(script_stop)], 1
    say script_conditional_msg
    mov ax, 2
    ret

script_depth dw 0
script_arms times IF_LIMIT dw 0
script_results times IF_LIMIT dw 0
script_case_open db 0
