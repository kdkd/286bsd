; Write the target and source before following the active includes.
cc_dependency_start:
    pusha
    call cc_dependency_name
    jc .done
    mov bx, di
    call bsd_last_slash
    sub bx, 2
    cmp bx, di
    jbe .bad_name
    cmp word [bx], '.c'
    jne .bad_name
    mov byte [bx], 0
    push bx
    mov si, di
    call print
    pop bx
    mov byte [bx], '.'
    say cc_dependency_suffix
    popa
    pusha
    call print
    clc
    jmp .done
.bad_name:
    mov word [U(cc_diagnostic)], U(cc_dependency_error)
    stc
.done:
    popa
    ret

; The caller still owns the pathname and compiler registers.
cc_dependency_header:
    cmp byte [U(cc_preprocess_only)], 2
    jne .skip
    pusha
    call cc_dependency_name
    jc .done
    push si
    say cc_dependency_space
    pop si
    call print
    clc
.done:
    popa
    ret
.skip:
    clc
    ret

; Reject bytes that would turn a name into separate make syntax.
cc_dependency_name:
    push si
.next:
    lodsb
    test al, al
    jz .valid
    cmp al, ' '
    jbe .invalid
    mov di, U(cc_dependency_metacharacters)
    mov cx, cc_dependency_metacharacters_end-cc_dependency_metacharacters
    repne scasb
    jne .next
.invalid:
    pop si
    mov word [U(cc_diagnostic)], U(cc_dependency_error)
    stc
    ret
.valid:
    lea di, [si-1]
    pop si
    ret

cc_dependency_space db ' ',0
cc_dependency_suffix db ".o: ",0
cc_dependency_error db "cc: invalid dependency name",13,10,0
cc_dependency_metacharacters db '#$:;!=',92
cc_dependency_metacharacters_end:
