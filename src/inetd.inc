; Service changes affect new connections. Active protocol state is intact.
proc_inetd:
    mov cx, [bp+F_CX]
    test cx, cx
    jz .status
    cmp cx, 2
    ja syscall.invalid
    test bx, bx
    jnz syscall.invalid
    cmp word [session_user], 1
    jne syscall.invalid
    mov ax, [bp+F_BX]
    test ax, ax
    jz syscall.invalid
    test ax, ~INETD_ALL
    jnz syscall.invalid
    cmp cx, 2
    je .off
    not al
    and [inetd_disabled], al
    jmp .status
.off:
    or [inetd_disabled], al
.status:
    xor ax, ax
    mov al, [inetd_disabled]
    jmp sys_return

inetd_print_ports:
    test byte [inetd_disabled], INETD_TELNET
    jnz .http
    mov si, inetd_port_telnet
    call tty_puts
.http:
    test byte [inetd_disabled], INETD_HTTP
    jnz .ftp
    mov si, inetd_port_http
    call tty_puts
.ftp:
    test byte [inetd_disabled], INETD_FTP
    jnz .tftp
    mov si, inetd_port_ftp
    call tty_puts
.tftp:
    test byte [inetd_disabled], INETD_TFTP
    jnz .done
    mov si, inetd_port_tftp
    jmp tty_puts
.done:
    ret

inetd_port_telnet db "tcp   *.23                *.*                  LISTEN",13,10,0
inetd_port_http db "tcp   *.80                *.*                  LISTEN",13,10,0
inetd_port_ftp db "tcp   *.21                *.*                  LISTEN",13,10,0
inetd_port_tftp db "udp   *.69                *.*",13,10,0
