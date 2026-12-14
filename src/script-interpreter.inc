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

; Restore the outer command and close the private output stream.
overlay_end_group_substitution:
    lea si, [bp+2]
    mov di, U(eval_buffer)
    call copy_string
    mov dx, [ss:bp+2+GROUP_SUBSTITUTION_OUTPUT_SAVE]
    mov [U(stderr_to_null)], dx
    call drop_script_input
    mov dx, [bp]
    mov bx, CAPTURE_GROUP_END
    sys SYS_CAPTURE
    mov byte [U(group_capture_active)], 0
    ret
