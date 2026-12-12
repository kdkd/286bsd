; Generate a body followed by its dispatch. Case bodies retain normal
; fall-through, and a synthetic jump after the final body skips dispatch.
%define SWITCH_ANCHOR 0
%define SWITCH_DEFAULT 2
%define SWITCH_COUNT 4
%define SWITCH_CASES 6
%define SWITCH_LIMIT 8
%define SWITCH_BYTES (SWITCH_CASES+SWITCH_LIMIT*4)

cc_switch_entry_error:
    stc
    ret

cc_switch:
    cmp word [U(cc_switch_base)], U(cc_switch_tables)+SWITCH_BYTES
    jae cc_switch_entry_error
    mov bx, U(token_lparen)
    call cc_token
    jc cc_switch_entry_error
    call cc_expression
    jc cc_switch_entry_error
    call cc_right_paren
    jc cc_switch_entry_error
    mov bx, U(token_open)
    call cc_token
    jc cc_switch_entry_error
    call cc_room
    jc cc_switch_entry_error
    add word [U(cc_switch_base)], SWITCH_BYTES
    push word [U(cc_breaks)]
    mov word [U(cc_breaks)], 0
    mov bx, [U(cc_switch_base)]
    mov al, 0xe9
    stosb
    mov [bx+SWITCH_ANCHOR], di
    xor ax, ax
    mov [bx+SWITCH_DEFAULT], ax
    mov [bx+SWITCH_COUNT], ax
    stosw
.body:
    mov bx, U(token_close)
    call cc_token
    jnc .dispatch
    mov bx, U(cc_case_token)
    call cc_token
    jnc .case
    mov bx, U(cc_default_token)
    call cc_token
    jnc .default
    call cc_statement
    jc .bad
    jmp .body
.case:
%ifdef CF_COMMAND_OVERLAYS
    call cc_constant_expression
%else
    call switch_case_value
%endif
    jc .bad
    push ax
    mov bx, U(cc_colon_token)
    call cc_token
    pop ax
    jc .bad
    mov bx, [U(cc_switch_base)]
    mov cx, [bx+SWITCH_COUNT]
    cmp cx, SWITCH_LIMIT
    jae .bad
    add bx, SWITCH_CASES
    jcxz .record
.duplicate:
    cmp ax, [bx]
    je .bad
    add bx, 4
    loop .duplicate
.record:
    mov [bx], ax
    mov [bx+2], di
    mov bx, [U(cc_switch_base)]
    inc word [bx+SWITCH_COUNT]
    jmp .body
.default:
    mov bx, U(cc_colon_token)
    call cc_token
    jc .bad
    mov bx, [U(cc_switch_base)]
    cmp word [bx+SWITCH_DEFAULT], 0
    jne .bad
    mov [bx+SWITCH_DEFAULT], di
    jmp .body
.dispatch:
    call cc_room
    jc .bad
    mov al, 0xe9
    stosb
    push di
    xor ax, ax
    stosw
    mov bx, [U(cc_switch_base)]
    mov bx, [bx+SWITCH_ANCHOR]
    call cc_patch
    mov bx, [U(cc_switch_base)]
    mov cx, [bx+SWITCH_COUNT]
    add bx, SWITCH_CASES
    jcxz .fallback
.compare:
    call cc_room
    jc .bad_dispatch
    mov al, 0x3d              ; cmp ax, imm16
    stosb
    mov ax, [bx]
    stosw
    mov ax, 0x0375            ; jne to the next comparison
    stosw
    mov ax, [bx+2]
    call switch_jump_to_ax
    add bx, 4
    loop .compare
.fallback:
    mov bx, [U(cc_switch_base)]
    mov ax, [bx+SWITCH_DEFAULT]
    test ax, ax
    jz .finish
    call cc_room
    jc .bad_dispatch
    call switch_jump_to_ax
.finish:
    pop bx
    call cc_patch
    mov bx, [U(cc_breaks)]
    call cc_patch_chain
    clc
    jmp .restore
.bad_dispatch:
    pop bx
.bad:
    stc
.restore:
    pushf
    sub word [U(cc_switch_base)], SWITCH_BYTES
    popf
    pop word [U(cc_breaks)]
    ret

%ifndef CF_COMMAND_OVERLAYS
switch_case_value:
    call skip_spaces
    cmp byte [si], 39
    jne cc_number
    jmp cc_character
%endif

switch_jump_to_ax:
    push ax
    mov al, 0xe9
    stosb
    pop ax
    sub ax, di
    sub ax, 2
    stosw
    ret

cc_switch_base dw U(cc_switch_tables)-SWITCH_BYTES
cc_switch_token db "switch",0
cc_case_token db "case",0
cc_default_token db "default",0
cc_colon_token db ":",0
