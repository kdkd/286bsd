; Read the first line even when a packed script crosses a sector boundary.
script_check_shebang:
    push si
    call resolve_path
    jc .not_script
    push si
    call stream_open
    pop si
    jc .buffered
    ; Executable lookup has not started a native launch.
    mov di, U(native_launch)
    mov bx, LINE_MAX+1
.read:
    push bx
    push di
    call [U(stream_read)]
    pop di
    pop bx
    jc .not_script
    jcxz .prefix
    cmp cx, bx
    jbe .copy
    mov cx, bx
.copy:
    sub bx, cx
    rep movsb
    test bx, bx
    jnz .read
    ; A full probe does not establish the end of the first line.
    mov byte [di], 1
    inc di
.prefix:
    mov cx, di
    mov si, U(native_launch)
    sub cx, si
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
