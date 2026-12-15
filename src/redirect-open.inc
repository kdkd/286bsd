overlay_open_stdout_redirect:
    mov si, [U(redirect_path)]
    mov al, [U(redirect_append)]
    jmp open_internal_redirect

; Return the stderr route in AX and the owned descriptor in DX.
; Negative AX reports an open failure to the caller.
overlay_open_stderr_redirect:
    xor dx, dx
    mov al, [U(redirect_append)]
    mov ah, [U(redirect_error_fd)]
    test al, REDIRECT_STDERR
    jnz .duplicate
    test ah, REDIRECT_ERROR_PATH
    jnz .open_path
    xor al, al
    ret
.duplicate:
    mov ah, [U(stdout_descriptor)]
    shr ah, REDIRECT_FD_SHIFT
    xor al, al
    cmp ah, 2
    jne .done
    mov ax, [U(stderr_to_null)]
.done:
    ret
.open_path:
    mov si, [U(redirect_error_path)]
    mov al, ah
    call open_internal_redirect
    test ax, ax
    js .done
    mov dx, ax
    shl ax, 8
    ret

open_internal_redirect:
    mov bx, VFS_FD_INTERNAL
    call open_redirect_file
    test ax, ax
    jns .done
    test cx, O_EXCL
    jz .open_error
    mov si, U(redirect_protected)
    call print_stderr
    mov ax, -1
    ret
.open_error:
    call write_error
    neg ax
.done:
    ret

; Open SI for writing on descriptor BX using the redirect flags in AL.
; O_EXCL protects the path at open time. System devices are immutable.
open_redirect_file:
    push ax
    xor cx, cx
    call resolve_path
    pop ax
    jc .invalid
    test al, REDIRECT_APPEND
    jnz .append
    test al, REDIRECT_FORCE
    jnz .truncate
    test byte [U(script_options)], SCRIPT_NOCLOBBER
    jz .truncate
    push bx
    push si
    call file_kind
    pop si
    pop bx
    jc .exclusive
    cmp dx, FS_DEVICE
    je .truncate
.exclusive:
    mov cx, O_WRONLY | O_CREAT | O_EXCL
    jmp .open
.append:
    mov cx, O_WRONLY | O_CREAT | O_APPEND
    jmp .open
.truncate:
    mov cx, O_WRONLY | O_CREAT | O_TRUNC
.open:
    mov dx, si
    sys SYS_FD_OPEN
    ret
.invalid:
    mov ax, -1
    ret

redirect_protected db "sh: cannot create redirect target (noclobber)",13,10,0
