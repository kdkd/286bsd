%define IF_SKIP 1
%define IF_TAKEN 2
%define IF_OUTER 4
%define IF_ELSE 8
%define IF_EXPECT_THEN 16
%define IF_CASE 32
%define IF_CASE_PATTERN 64
%define IF_FOR 128
%define IF_LIMIT 8
%define LOOP_WHILE 1
%define LOOP_UNTIL 2
%define LOOP_RETEST 4
%define LOOP_FINISHED 8

script_command:
    mov bx, [U(script_depth)]
    test bx, bx
    jz .keyword
    test byte [U(script_arms)+bx-2], IF_CASE
    jnz .control
.keyword:
    mov ax, [si]
    mov di, U(script_control_prefixes)
    mov cx, (script_control_prefixes_end-script_control_prefixes)/2
    repne scasw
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
.inline:
    push ax
    call script_probe_function
    pop dx
    cmp dl, 6
    je .inline_end
    test ax, ax
    js short .keyword
    ret
.inline_end:
    test ax, ax
    jns .end_arm
    call .ordinary
.end_arm:
    mov bx, [U(script_depth)]
    or byte [U(script_arms)+bx-2], IF_CASE_PATTERN | IF_SKIP
    ret
.control:
    call script_prepare_control
    test ax, ax
    jz .ordinary
    cmp ax, 3
    je .condition
    cmp ax, 4
    je .status
    cmp ax, 7
    je .capture_case
    ; The remaining actions at or above 5 are case arm commands.
    cmp ax, 5
    jae .inline
.failed:
    mov byte [U(script_stop)], 1
    ret
.capture_case:
    call substitute_pipeline
    jc .failed
    mov [U(last_status)], dx
    mov cx, ax
    call script_commit_case
    cmp ax, 4
    je .status
    jmp .failed
.condition:
    inc byte [U(script_test_context)]
    call script_invoke
    dec byte [U(script_test_context)]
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
script_control_prefixes dw 'if','el','th','fi','ca','es',';;','fo','do','br','co','wh','un'
script_control_prefixes_end:
script_brace_next db 0
script_depth dw 0
script_arms times IF_LIMIT dw 0
script_results times IF_LIMIT dw 0
script_control_end:
