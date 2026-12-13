; Each listening descriptor admits one pending connection into a native slot.
tcp_user_bind:
    mov di, [ss:di+2]
    cmp byte [ss:di+tcp_state], TCP_LISTEN
    jne syscall.invalid
    test byte [ss:di+tcp_user_flags], TCP_FAULT
    jnz syscall.invalid
    cmp word [ss:di+tcp_local_port], 0
    jne syscall.invalid
    cmp word [worker_call_words], UDP_INET_BYTES
    jne syscall.invalid
    mov ax, [worker_call_words+2]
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
    jc .invalid
    cmp byte [ss:di], VFS_TCP
    jne .invalid
    mov si, [ss:di+2]
    cmp byte [ss:si+tcp_state], TCP_LISTEN
    jne .invalid
    test byte [ss:si+tcp_user_flags], TCP_FAULT
    jnz .invalid
    test word [bp+F_DX], 0x8000
    jnz .invalid
    mov ax, [ss:si+tcp_local_port]
    test ax, ax
    jnz .ready
    call tcp_user_ephemeral
.ready:
    mov [ss:di+LISTENER_PORT], ax
    mov al, [ss:si+tcp_user_flags]
    and al, TCP_BOUND_EXACT | TCP_BOUND_LOOP
    mov [ss:di+LISTENER_BIND], al
    mov ax, di
    xchg ax, [tcp_listeners]
    mov [ss:di+LISTENER_NEXT], ax
    mov word [ss:di+LISTENER_PENDING], 0
    mov word [ss:si+tcp_local_port], 0
    mov byte [ss:si+tcp_user_flags], 0
    mov word [ss:di], VFS_TCP_LISTENER
    jmp vfs_empty
.invalid:
    jmp syscall.invalid

proc_tcp_accept:
    mov cx, 6
    call worker_read_args
    jc .invalid
    mov si, [worker_call_words+4]
    call vfs_descriptor_number
    jc .invalid
    cmp byte [ss:di], VFS_TCP_LISTENER
    jne .invalid
    cmp word [ss:di+LISTENER_PORT], 0
    je .invalid
    mov ax, [worker_call_words+2]
    test ax, ax
    jz .pending
    mov cx, UDP_INET_BYTES
    call worker_span
    jc .invalid
    mov ax, [worker_call_words]
    test ax, ax
    jz .invalid
    mov cx, 2
    call worker_span
    jc .invalid
    mov si, ax
    cmp word [es:si], UDP_INET_BYTES
    jb .invalid
    jmp .pending
.invalid:
    jmp syscall.invalid
.pending:
    call tcp_listener_open
    jc worker_wait_socket
    call vfs_free_descriptor
    jc .invalid
    mov word [ss:di], VFS_TCP
    mov byte [ss:di+VFS_MODE], O_RDWR
    mov [ss:di+2], si
    xor ax, ax
    xchg ax, [ss:si+tcp_user_listener]
    mov bx, ax
    mov word [ss:bx+LISTENER_PENDING], 0
    or byte [ss:si+tcp_user_flags], TCP_FD
    cmp word [worker_call_words+2], 0
    je vfs_open_result
    push di
    mov di, [worker_call_words]
    mov word [es:di], UDP_INET_BYTES
    mov di, [worker_call_words+2]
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

; Return the connected slot in SI, or carry while no handshake is complete.
tcp_listener_open:
    mov si, [ss:di+LISTENER_PENDING]
    test si, si
    jz .pending
    cmp byte [ss:si+tcp_state], TCP_OPEN
    jne .pending
    ret
.pending:
    stc
    ret

; AX is the destination port in wire order. SI is zero if no listener owns it.
tcp_listener_lookup:
    xor si, si
    test ax, ax
    jz .done
    mov si, [tcp_listeners]
.next:
    test si, si
    jz .done
    cmp ax, [ss:si+LISTENER_PORT]
    je .done
    mov si, [ss:si+LISTENER_NEXT]
    jmp .next
.done:
    ret

tcp_user_listen_input:
    cmp word [rx_packet+IP+16], 0x007f
    jne .interface
    test byte [ss:si+LISTENER_BIND], TCP_BOUND_EXACT
    jnz .done
    jmp .pending
.interface:
    test byte [ss:si+LISTENER_BIND], TCP_BOUND_LOOP
    jnz .done
.pending:
    mov di, si
    cmp word [ss:di+LISTENER_PENDING], 0
    jne .done
    call tcp_user_free_slot
    jc .done
    mov bp, si
    xor dx, dx
    jmp tcp_listen
.done:
    jmp tcp_loop_reject

tcp_user_listener_close:
    mov ax, [ss:di+LISTENER_NEXT]
    mov si, [tcp_listeners]
    cmp si, di
    jne .find_previous
    mov [tcp_listeners], ax
    jmp .abort_pending
.find_previous:
    mov bx, [ss:si+LISTENER_NEXT]
    cmp bx, di
    je .unlink
    mov si, bx
    jmp .find_previous
.unlink:
    mov [ss:si+LISTENER_NEXT], ax
.abort_pending:
    mov si, [ss:di+LISTENER_PENDING]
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
    mov si, [tcp_listeners]
.check:
    test si, si
    jz .done
    test byte [ss:si+LISTENER_BIND], TCP_BOUND_EXACT
    jz .advance
    mov word [ss:si+LISTENER_PORT], 0
.advance:
    mov si, [ss:si+LISTENER_NEXT]
    jmp .check
.done:
    ret

tcp_user_listener_netstat:
    mov di, [tcp_listeners]
.next:
    test di, di
    jz .done
    cmp word [ss:di+LISTENER_PORT], 0
    je .advance
    push di
    call .print_listener
    pop di
.advance:
    mov di, [ss:di+LISTENER_NEXT]
    jmp .next
.print_listener:
    push word [ss:di+LISTENER_PORT]
    mov si, netstat_tcp
    mov al, [ss:di+LISTENER_BIND]
    test al, al
    je .wildcard
    push ax
    mov si, tcp_listener_label
    call tty_puts
    pop ax
    mov si, local_ip
    test al, TCP_BOUND_LOOP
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
    pop ax
    xchg al, ah
    call kdecimal
    mov si, tcp_listener_state
    jmp tty_puts
.done:
    ret

tcp_listener_label db "tcp   ",0

%macro tcp_user_listener_bss 0
tcp_listeners resw 1
%endmacro
