; Peek at the first line even when a disk script is too large to buffer.
script_check_shebang:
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
    sub cx, 2
    jb .not_script
    cmp word [si], '#!'
    jne .not_script
    add si, 2
    call script_validate_shebang
    pop si
    ret
.not_script:
    pop si
    mov ax, 1
    ret

script_interpreter db "/bin/sh"
