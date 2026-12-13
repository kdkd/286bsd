; Native connections use the same queues as the TCP services.
%define TCP_USER_FIRST_PORT 49152
%define TCP_USER_PORTS 1024
%define TCP_USER_ARP_TIMEOUT 300
%define TCP_USER_CLOSE_TIMEOUT 600

tcp_user_socket:
    mov ax, [worker_call_words]
    test ax, ax
    jz .protocol
    cmp ax, 6
    jne syscall.invalid
.protocol:
    call tcp_user_free_slot
    jc syscall.invalid
    call vfs_free_descriptor
    jc syscall.invalid
    mov word [ss:di], VFS_TCP
    mov byte [ss:di+VFS_MODE], O_RDWR
    mov [ss:di+2], si
    mov byte [ss:si+tcp_user_flags], TCP_FD
    jmp vfs_open_result

tcp_user_free_slot:
    mov si, tcp_clients
.scan:
    cmp byte [ss:si+tcp_state], TCP_LISTEN
    jne .next
    test byte [ss:si+tcp_user_flags], TCP_FD
    jz .found
.next:
    add si, TCP_SESSION_SIZE
    cmp si, TCP_NATIVE_END
    jb .scan
    stc
    ret
.found:
    clc
    ret

proc_tcp_connect:
    mov cx, 6
    call worker_read_args
    jc .invalid
    mov si, [worker_call_words+4]
    call vfs_descriptor_number
    jc .invalid
    cmp byte [ss:di], VFS_TCP
    jne .invalid
    mov di, [ss:di+2]
    cmp word [worker_call_words], UDP_INET_BYTES
    jne .invalid
    mov ax, [worker_call_words+2]
    call udp_user_sockaddr
    jc .invalid
    test byte [ss:di+tcp_user_flags], TCP_FAULT
    jnz .invalid
    mov cl, [ss:di+tcp_state]
    test cl, cl
    jz .start
    mov ax, [es:si+2]
    cmp ax, [ss:di+peer_port]
    jne .invalid
    mov ax, [es:si+4]
    cmp ax, [ss:di+peer_ip]
    jne .invalid
    mov ax, [es:si+6]
    cmp ax, [ss:di+peer_ip+2]
    jne .invalid
    cmp cl, TCP_OPEN
    je vfs_empty
    cmp cl, TCP_CLOSING
    je .invalid
    jmp syscall.retry
.invalid:
    jmp syscall.invalid
.start:
    cmp word [es:si+2], 0
    je .invalid
    mov ax, [es:si+4]
    mov dx, [es:si+6]
    test al, al
    jz .invalid
    cmp al, 224
    jae .invalid
    cmp ax, 0x007f
    jne .interface
    cmp dx, 0x0100
    jne .invalid
    test byte [ss:di+tcp_user_flags], TCP_BOUND_EXACT
    jnz .invalid
    jmp .endpoint
.interface:
    cmp al, 127
    je .invalid
    test byte [ss:di+tcp_user_flags], TCP_BOUND_LOOP
    jnz .invalid
    call tcp_local_address
    je .endpoint
    cmp byte [nic_present], 0
    je .invalid
    push si
    call ipv4_next_hop
    pop si
    jc .invalid
    mov [ss:di+tcp_user_hop], ax
    mov [ss:di+tcp_user_hop+2], dx
.endpoint:
    mov ax, [es:si+2]
    mov [ss:di+peer_port], ax
    mov ax, [es:si+4]
    mov [ss:di+peer_ip], ax
    mov ax, [es:si+6]
    mov [ss:di+peer_ip+2], ax
    mov ax, [ss:di+tcp_local_port]
    test ax, ax
    jnz .local_port
    call tcp_user_ephemeral
.local_port:
    mov [ss:di+tcp_local_port], ax
    mov ax, di
    call tcp_buffer_offset
    mov [ss:di+tcp_buffer], ax
    mov ax, [ticks]
    mov [ss:di+tcp_user_started], ax
    sub ax, 50
    mov [ss:di+last_send], ax
    mov byte [ss:di+tcp_state], TCP_RESOLVING
    jmp syscall.retry

tcp_user_ephemeral:
    mov ax, [tcp_user_next_port]
    inc word [tcp_user_next_port]
    and word [tcp_user_next_port], TCP_USER_PORTS-1
    add ax, TCP_USER_FIRST_PORT
    xchg al, ah
    call tcp_user_port_used
    jc tcp_user_ephemeral
    ret

; AX is in wire order. Both active connections and binds reserve ports.
tcp_user_port_used:
    push si
    call tcp_listener_lookup
    test si, si
    jnz .found
    mov si, tcp_clients
.scan:
    cmp ax, [ss:si+tcp_local_port]
    je .found
    add si, TCP_SESSION_SIZE
    cmp si, TCP_NATIVE_END
    jb .scan
    pop si
    clc
    ret
.found:
    pop si
    stc
    ret

tcp_user_poll:
    cmp byte [bp+tcp_state], TCP_RESOLVING
    je .resolve
    cmp word [bp+tcp_user_listener], 0
    jne tcp_poll
    test byte [bp+tcp_user_flags], TCP_READ_CLOSED
    jne .discard
    test byte [bp+tcp_user_flags], TCP_FD
    jne tcp_poll
.discard:
    mov word [bp+input_count], 0
    test byte [bp+tcp_user_flags], TCP_FD
    jne tcp_poll
    cmp byte [bp+tcp_state], TCP_CLOSING
    jne tcp_poll
    cmp byte [bp+pending_flags], 0
    jne tcp_poll
    test byte [bp+tcp_user_flags], TCP_EOF
    je .closing
    cmp byte [bp+ack_needed], 0
    je tcp_reset
.closing:
    mov ax, [ticks]
    sub ax, [bp+last_send]
    cmp ax, TCP_USER_CLOSE_TIMEOUT
    jae tcp_reset
    jmp tcp_poll
.resolve:
    mov ax, [ticks]
    sub ax, [bp+tcp_user_started]
    cmp ax, TCP_USER_ARP_TIMEOUT
    jae tcp_reset
    mov ax, [bp+peer_ip]
    mov dx, [bp+peer_ip+2]
    call tcp_local_address
    je .syn
    cmp byte [arp_cached], 0
    je .request
    mov ax, [bp+tcp_user_hop]
    cmp ax, [arp_cached_ip]
    jne .request
    mov ax, [bp+tcp_user_hop+2]
    cmp ax, [arp_cached_ip+2]
    jne .request
    push es
    mov ax, STACK_SEG
    mov es, ax
    lea di, [bp+peer_mac]
    mov si, arp_cached_mac
    mov cx, 3
    rep movsw
    pop es
.syn:
    mov ax, [ticks]
    mov [bp+send_next], ax
    inc word [sequence_epoch]
    mov ax, [sequence_epoch]
    mov [bp+send_next+2], ax
    mov byte [bp+tcp_state], TCP_SYN_SENT
    mov al, TCP_SYN
    xor cx, cx
    jmp tcp_queue
.request:
    mov ax, [ticks]
    sub ax, [bp+last_send]
    cmp ax, 50
    jb .done
    mov ax, [bp+tcp_user_hop]
    mov [tcp_route], ax
    mov ax, [bp+tcp_user_hop+2]
    mov [tcp_route+2], ax
    mov si, tcp_route
    call arp_request
    jc .done
    mov ax, [ticks]
    mov [bp+last_send], ax
.done:
    ret

; Compare the local port and remote endpoint, preserving AX.
tcp_user_match:
    cmp ax, [bp+tcp_local_port]
    jne .return
    cmp byte [bp+tcp_state], TCP_SYN_RECEIVED
    jb .unmatched
    cmp byte [bp+tcp_state], TCP_RESOLVING
    je .unmatched
    push ax
    mov ax, [rx_packet+TCP]
    cmp ax, [bp+peer_port]
    jne .restore
    mov ax, [rx_packet+IP+12]
    cmp ax, [bp+peer_ip]
    jne .restore
    mov ax, [rx_packet+IP+14]
    cmp ax, [bp+peer_ip+2]
.restore:
    pop ax
.return:
    ret
.unmatched:
    cmp bp, 0
    ret

tcp_user_input:
    cmp byte [bp+tcp_state], TCP_SYN_SENT
    je .syn
    test byte [incoming_flags], TCP_RST
    jz .data
    mov ax, [incoming_seq]
    cmp ax, [bp+recv_next]
    jne .done
    mov ax, [incoming_seq+2]
    cmp ax, [bp+recv_next+2]
    jne .done
    jmp tcp_reset
.data:
    test byte [incoming_flags], TCP_SYN
    jnz .repeated_syn
    test byte [bp+tcp_user_flags], TCP_EOF
    je tcp_input
    cmp word [incoming_length], 0
    je tcp_input
    mov byte [bp+ack_needed], 1
.done:
    ret
.repeated_syn:
    ; A lost final handshake ACK can cause the peer to repeat its SYN.
    mov al, [incoming_flags]
    and al, TCP_ACK|TCP_FIN
    cmp al, TCP_ACK
    jne .done
    mov ax, [incoming_seq]
    mov dx, [incoming_seq+2]
    add ax, 1
    adc dx, 0
    cmp ax, [bp+recv_next]
    jne .done
    cmp dx, [bp+recv_next+2]
    jne .done
    mov byte [bp+ack_needed], 1
    ret
.syn:
    test byte [incoming_flags], TCP_ACK
    jz .done
    mov si, rx_packet+TCP+8
    call read_seq
    mov bx, [bp+send_next]
    mov cx, [bp+send_next+2]
    add bx, 1
    adc cx, 0
    cmp ax, bx
    jne .done
    cmp dx, cx
    jne .done
    test byte [incoming_flags], TCP_RST
    jnz tcp_reset
    mov bl, [incoming_flags]
    and bl, TCP_SYN|TCP_ACK|TCP_FIN
    cmp bl, TCP_SYN|TCP_ACK
    jne .done
    mov [bp+send_next], ax
    mov [bp+send_next+2], dx
    mov ax, [incoming_seq]
    mov dx, [incoming_seq+2]
    add ax, 1
    adc dx, 0
    mov [bp+recv_next], ax
    mov [bp+recv_next+2], dx
    mov ax, [rx_packet+TCP+14]
    xchg al, ah
    mov [bp+peer_window], ax
    mov byte [bp+pending_flags], 0
    mov byte [bp+tcp_state], TCP_OPEN
    mov byte [bp+ack_needed], 1
    ret

tcp_user_peer_fin:
    or byte [bp+tcp_user_flags], TCP_EOF
    ret

tcp_user_reset:
    mov di, [bp+tcp_user_listener]
    test di, di
    jz .owner
    mov word [ss:di+LISTENER_PENDING], 0
.owner:
    mov al, [bp+tcp_user_flags]
    and al, TCP_FD
    jz .clear
    or al, TCP_FAULT
.clear:
    push ax
    mov di, bp
    call tcp_clear
    pop ax
    mov [bp+tcp_user_flags], al
    ret

tcp_user_close:
    mov si, [ss:di+2]
    and byte [ss:si+tcp_user_flags], ~TCP_FD
    cmp byte [ss:si+tcp_state], TCP_OPEN
    jne .early
    mov byte [ss:si+tcp_close], 1
    ret
.early:
    cmp byte [ss:si+tcp_state], TCP_CLOSING
    jne tcp_user_abort
    ret

tcp_user_abort:
    ; The work slot can be cleared without changing the caller's frame.
    push bp
    push di
    push cx
    mov bp, si
    call tcp_user_reset
    pop cx
    pop di
    pop bp
    ret

proc_tcp_shutdown:
    call vfs_descriptor
    jc .invalid
    cmp byte [ss:di], VFS_TCP
    jne .invalid
    mov di, [ss:di+2]
    cmp byte [ss:di+tcp_state], TCP_OPEN
    je .connected
    cmp byte [ss:di+tcp_state], TCP_CLOSING
    jne .invalid
.connected:
    mov ax, [bp+F_DX]
    cmp ax, SHUT_RDWR
    ja .invalid
    cmp ax, SHUT_WR
    je .write
    or byte [ss:di+tcp_user_flags], TCP_READ_CLOSED
    mov word [ss:di+input_count], 0
    mov byte [ss:di+ack_needed], 1
    test ax, ax
    jz vfs_empty
.write:
    mov byte [ss:di+tcp_close], 1
    jmp vfs_empty
.invalid:
    jmp syscall.invalid

; A connected socket is ready when it has bytes or when reads return EOF.
; Return the byte count in AX, carry on disconnection and ZF if waiting.
tcp_user_readable:
    mov al, [ss:si+tcp_state]
    sub al, TCP_OPEN
    cmp al, TCP_CLOSING-TCP_OPEN
    ja .fault
    test byte [ss:si+tcp_user_flags], TCP_READ_CLOSED
    jnz .closed
    mov ax, [ss:si+input_count]
    test ax, ax
    jnz .ready
    test byte [ss:si+tcp_user_flags], TCP_EOF
.ready:
    ret
.closed:
    mov ax, 0
    ret
.fault:
    stc
    ret

tcp_user_read:
    mov si, [ss:di+2]
    call tcp_user_readable
    jc syscall.invalid
    jcxz .empty
    jz worker_wait_socket
    test ax, ax
    jz .empty
    cmp cx, ax
    jbe .count
    mov cx, ax
.count:
    push cx
    mov di, [bp+F_DX]
    mov bx, [ss:si+input_head]
    sub [ss:si+input_count], cx
    push si
    mov si, [ss:si+tcp_buffer]
    push ds
    mov ax, NETBUF_SEG
    mov ds, ax
.byte:
    mov al, [bx+si+NETBUF_INPUT]
    stosb
    inc bx
    and bx, INPUT_SIZE-1
    loop .byte
    pop ds
    pop si
    mov [ss:si+input_head], bx
    mov byte [ss:si+ack_needed], 1
    pop ax
    jmp sys_return
.empty:
    jmp vfs_empty

tcp_user_write:
    mov di, [ss:di+2]
    cmp byte [ss:di+tcp_state], TCP_OPEN
    jne syscall.invalid
    cmp byte [ss:di+tcp_close], 0
    jne syscall.invalid
    test cx, cx
    jz vfs_empty
    mov ax, OUTPUT_SIZE
    sub ax, [ss:di+output_count]
    jz syscall.retry
    cmp cx, ax
    jbe .count
    mov cx, ax
.count:
    push cx
    mov si, [bp+F_DX]
    mov bx, [ss:di+output_tail]
    add [ss:di+output_count], cx
    push di
    mov di, [ss:di+tcp_buffer]
    push ds
    push es
    pop ds
    mov ax, NETBUF_SEG
    mov es, ax
.byte:
    lodsb
    mov [es:bx+di+NETBUF_OUTPUT], al
    inc bx
    and bx, OUTPUT_SIZE-1
    loop .byte
    pop ds
    pop di
    mov [ss:di+output_tail], bx
    pop ax
    jmp sys_return

%macro tcp_user_bss 0
tcp_route resd 1
tcp_user_next_port resw 1
%endmacro
