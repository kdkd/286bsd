; One listener admits a pending connection into an available native slot.
tcp_user_bind:
    mov di, [ss:di+2]
    cmp byte [ss:di+tcp_state], TCP_LISTEN
    jne syscall.invalid
    test byte [ss:di+tcp_user_flags], TCP_FAULT
    jnz syscall.invalid
    cmp word [ss:di+tcp_local_port], 0
    jne syscall.invalid
    cmp word [udp_arguments], UDP_INET_BYTES
    jne syscall.invalid
    mov ax, [udp_arguments+2]
    call udp_user_sockaddr
    jc syscall.invalid
    xor cx, cx
    mov ax, [es:si+4]
    mov dx, [es:si+6]
    or ax, dx
    jz .port
    cmp word [es:si+4], 0x007f
    jne .interface
    cmp dx, 0x0100
    jne syscall.invalid
    mov cl, TCP_BOUND_LOOP
    jmp .port
.interface:
    mov ax, [local_ip]
    cmp ax, [es:si+4]
    jne syscall.invalid
    mov ax, [local_ip+2]
    cmp ax, dx
    jne syscall.invalid
    mov cl, TCP_BOUND_EXACT
.port:
    mov ax, [es:si+2]
    test ax, ax
    jz .ephemeral
    call tcp_user_port_used
    jc syscall.invalid
    xchg al, ah
    cmp ax, FTP_CONTROL_PORT
    je syscall.invalid
    cmp ax, FTP_PASSIVE_PORT
    je syscall.invalid
    cmp ax, 23
    je syscall.invalid
    cmp ax, 80
    je syscall.invalid
    cmp ax, 1024
    jae .wire
    tty_slot bx
    cmp word [session_user+bx], 1
    jne syscall.invalid
.wire:
    xchg al, ah
    jmp .bound
.ephemeral:
    call tcp_user_ephemeral
.bound:
    mov [ss:di+tcp_local_port], ax
    or [ss:di+tcp_user_flags], cl
    jmp vfs_empty

proc_tcp_listen:
    call vfs_descriptor
    jc syscall.invalid
    cmp byte [ss:di], VFS_TCP
    jne syscall.invalid
    mov si, [ss:di+2]
    cmp byte [ss:si+tcp_state], TCP_LISTEN
    jne syscall.invalid
    test byte [ss:si+tcp_user_flags], TCP_FAULT
    jnz syscall.invalid
    cmp byte [tcp_listener_open], 0
    jne syscall.invalid
    test word [bp+F_DX], 0x8000
    jnz syscall.invalid
    mov ax, [ss:si+tcp_local_port]
    test ax, ax
    jnz .ready
    call tcp_user_ephemeral
.ready:
    mov [tcp_listener_port], ax
    mov al, [ss:si+tcp_user_flags]
    and al, TCP_BOUND_EXACT | TCP_BOUND_LOOP
    mov [tcp_listener_bind], al
    mov byte [tcp_listener_open], 1
    mov word [ss:si+tcp_local_port], 0
    mov byte [ss:si+tcp_user_flags], 0
    mov word [ss:di], VFS_TCP_LISTENER
    jmp vfs_empty

proc_tcp_accept:
    mov cx, 6
    call udp_user_arguments
    jc syscall.invalid
    mov si, [udp_arguments+4]
    call vfs_descriptor_number
    jc syscall.invalid
    cmp byte [ss:di], VFS_TCP_LISTENER
    jne syscall.invalid
    cmp word [tcp_listener_port], 0
    je syscall.invalid
    mov ax, [udp_arguments+2]
    test ax, ax
    jz .pending
    mov cx, UDP_INET_BYTES
    call udp_user_span
    jc syscall.invalid
    mov ax, [udp_arguments]
    test ax, ax
    jz syscall.invalid
    mov cx, 2
    call udp_user_span
    jc syscall.invalid
    mov si, ax
    cmp word [es:si], UDP_INET_BYTES
    jb syscall.invalid
.pending:
    mov si, [tcp_pending_accept]
    test si, si
    jz syscall.retry
    cmp byte [ss:si+tcp_state], TCP_OPEN
    jne syscall.retry
    call vfs_free_descriptor
    jc syscall.invalid
    mov word [ss:di], VFS_TCP
    mov byte [ss:di+VFS_MODE], O_RDWR
    mov [ss:di+2], si
    mov word [tcp_pending_accept], 0
    or byte [ss:si+tcp_user_flags], TCP_FD
    cmp word [udp_arguments+2], 0
    je vfs_open_result
    push di
    mov di, [udp_arguments]
    mov word [es:di], UDP_INET_BYTES
    mov di, [udp_arguments+2]
    mov ax, UDP_INET_HEADER
    stosw
    add si, peer_port
    ss movsw
    sub si, peer_port+2-peer_ip
    ss movsw
    ss movsw
    xor ax, ax
    mov cx, 4
    rep stosw
    pop di
    jmp vfs_open_result

tcp_user_listen_input:
    test ax, ax
    jz .done
    cmp word [rx_packet+IP+16], 0x007f
    jne .interface
    test byte [tcp_listener_bind], TCP_BOUND_EXACT
    jnz .done
    jmp .pending
.interface:
    test byte [tcp_listener_bind], TCP_BOUND_LOOP
    jnz .done
.pending:
    cmp word [tcp_pending_accept], 0
    jne .done
    call tcp_user_free_slot
    jc .done
    mov bp, si
    xor dx, dx
    jmp tcp_listen
.done:
    jmp tcp_loop_reject

tcp_user_listener_close:
    mov byte [tcp_listener_open], 0
    mov word [tcp_listener_port], 0
    mov si, [tcp_pending_accept]
    test si, si
    jnz tcp_user_abort
    ret

tcp_listener_lease_lost:
    mov si, tcp_clients
.bound:
    cmp byte [ss:si+tcp_state], TCP_LISTEN
    jne .next
    test byte [ss:si+tcp_user_flags], TCP_BOUND_EXACT
    jz .next
    mov word [ss:si+tcp_local_port], 0
    or byte [ss:si+tcp_user_flags], TCP_FAULT
.next:
    add si, TCP_SESSION_SIZE
    cmp si, TCP_NATIVE_END
    jb .bound
.listener:
    test byte [tcp_listener_bind], TCP_BOUND_EXACT
    je .done
    mov word [tcp_listener_port], 0
.done:
    ret

tcp_user_listener_netstat:
    cmp word [tcp_listener_port], 0
    je .done
    mov si, netstat_tcp
    cmp byte [tcp_listener_bind], 0
    je .wildcard
    mov si, tcp_listener_label
    call tty_puts
    mov si, local_ip
    test byte [tcp_listener_bind], TCP_BOUND_LOOP
    jz .address
    mov si, tcp_loop_address
.address:
    call kaddress
    mov al, '.'
    call tty_putchar
    jmp .port
.wildcard:
    call tty_puts
.port:
    mov ax, [tcp_listener_port]
    xchg al, ah
    call kdecimal
    mov si, tcp_listener_state
    jmp tty_puts
.done:
    ret

; The built-in listeners use either two or four digits for their port.
tcp_print_builtin_listener:
    mov si, netstat_tcp
    call tty_puts
    call kdecimal
    mov si, tcp_listener_state
    cmp ax, 100
    jae .state
    mov si, tcp_listener_padding
.state:
    jmp tty_puts

tcp_listener_label db "tcp   ",0
tcp_listener_padding db "  "
tcp_listener_state db "              *.*                  LISTEN",13,10,0

%macro tcp_user_listener_bss 0
tcp_listener_port resw 1
tcp_listener_bind resb 1
tcp_listener_open resb 1
tcp_pending_accept resw 1
%endmacro
