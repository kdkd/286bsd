; Read the first line even when a packed script crosses a sector boundary.
script_check_shebang:
    push si
    call resolve_path
    jc .not_script
    push si
    call stream_open
    pop si
    jc .buffered
    mov bx, LINE_MAX+1
    call stream_read_prefix
    jc .not_script
    test bx, bx
    jnz .line
    ; A full probe does not establish the end of the first line.
    mov byte [di], 1
    inc cx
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

; Read up to BX bytes into the unused launch area after stream_open.
; Return SI/CX, the end in DI, and any unused capacity in BX.
stream_read_prefix:
    mov di, U(native_launch)
; DI can select another destination outside the stream's read buffer.
stream_read_prefix_at:
    push di
.read:
    push bx
    push di
    call [U(stream_read)]
    pop di
    pop bx
    jc .error
    jcxz .prefix
    cmp cx, bx
    jbe .copy
    mov cx, bx
.copy:
    sub bx, cx
    rep movsb
    test bx, bx
    jnz .read
.prefix:
    pop si
    mov cx, di
    sub cx, si
    ret
.error:
    pop si
    ret
