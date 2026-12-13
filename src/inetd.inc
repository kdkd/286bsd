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
    test al, INETD_TFTP
    jz .enable
    push ax
    mov ax, 69 << 8
    call udp_port_available
    pop ax
    jnc syscall.invalid
.enable:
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
    mov di, inetd_tcp_ports
.tcp:
    mov ax, [di]
    test [inetd_disabled], al
    jnz .next
    mov al, ah
    xor ah, ah
    call tcp_print_builtin_listener
.next:
    add di, 2
    cmp di, inetd_tcp_ports_end
    jb .tcp
    test byte [inetd_disabled], INETD_TFTP
    jnz .done
    mov si, netstat_tftp_listener
    jmp tty_puts
.done:
    ret

inetd_tcp_ports db INETD_TELNET,23, INETD_HTTP,80, INETD_FTP,21
inetd_tcp_ports_end:
