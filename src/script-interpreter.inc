overlay_script_interpreter:
    call .blanks
    sub cx, 7
    jb .not_script
    mov di, U(script_interpreter)
    push cx
    mov cx, 7
    repe cmpsb
    pop cx
    jne .not_script
    call .blanks
    jcxz .script
    cmp byte [si], 13
    je .script
    cmp byte [si], 10
    jne .not_script
.script:
    jmp ok
.not_script:
    mov ax, 1
    ret
.blanks:
    jcxz .end
    cmp byte [si], ' '
    je .advance
    cmp byte [si], 9
    jne .end
.advance:
    inc si
    loop .blanks
.end:
    ret
script_interpreter db "/bin/sh"
