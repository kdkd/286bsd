make_first_target:
    mov si, U(make_manifest_buffer)
    mov cx, [U(make_manifest_size)]
.line:
    call next_text_line
    jc .error
    test bx, bx
    jz .line
    cmp byte [di], '#'
    je .line
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [di], 9
    je .line
    call make_phony_rule
    jnc .line
    push si
    push cx
    mov si, di
    mov cx, bx
.scan:
    lodsb
    cmp al, '='
    je .assignment
    cmp al, ':'
    je .possible_rule
    loop .scan
    jmp .assignment
.possible_rule:
    cmp cx, 1
    jbe .rule
    cmp byte [si], '='
    je .assignment
.rule:
    pop cx
    pop si
    jmp .select
.assignment:
    pop cx
    pop si
    jmp .line
.select:
%endif
    mov si, di
    xor cx, cx
.name:
    cmp byte [di], ':'
    je .copy
    cmp byte [di], ' '
%ifdef CF_COMMAND_OVERLAYS
    jbe .after_name
%else
    jbe .error
%endif
    inc di
    inc cx
    cmp cx, FILE_NAME
    jae .error
    dec bx
    jnz .name
%ifdef CF_COMMAND_OVERLAYS
    jmp .error
.after_name:
    cmp byte [di], ' '
    je .skip_blank
    cmp byte [di], 9
    jne .separator
.skip_blank:
    inc di
    dec bx
    jnz .after_name
    jmp .error
.separator:
    cmp byte [di], ':'
    je .copy
%endif
.error:
    stc
    ret
.copy:
    test cx, cx
    jz .error
    mov di, U(make_default_name)
    rep movsb
    mov byte [di], 0
    mov si, U(make_default_name)
    clc
    ret
