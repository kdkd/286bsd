; Peek at the first line even when a disk script is too large to buffer.
overlay_script_shebang:
    push si
    call resolve_path
    jc .not_script
    push si
    call stream_open
    pop si
    jc .buffered
    call [U(stream_read)]
    jc .not_script
    jmp .line
.buffered:
    call open_resolved
    jc .not_script
.line:
    cmp cx, 9
    jb .not_script
    cmp word [si], '#!'
    jne .not_script
    add si, 2
    sub cx, 2
    call .blanks
    cmp cx, 7
    jb .not_script
    mov di, U(script_interpreter)
    push cx
    mov cx, 7
    repe cmpsb
    pop cx
    jne .not_script
    sub cx, 7
    call .blanks
    jcxz .script
    cmp byte [si], 13
    je .script
    cmp byte [si], 10
    jne .not_script
.script:
    pop si
    jmp ok
.not_script:
    pop si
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
    dec cx
    jmp .blanks
.end:
    ret

script_interpreter db "/bin/sh"

overlay_script_usage:
    say script_usage_text
    mov ax, 1
    ret

script_usage_text db "usage: sh [-efux] [-o OPTION] FILE [ARG ...] | sh [-efux] [-o OPTION] -c COMMAND",13,10
                  db "       sh [-efux] [-o OPTION] -s [ARG ...] < FILE",13,10,0
