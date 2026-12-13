; NE2000 with programmed I/O, polled at 100 Hz. One unacknowledged
; outgoing TCP segment per terminal. Packet fields use network order.
%assign TCP_COUNT TTY_COUNT-1
%define TCP_SLOTS TCP_BUFFER_SLOTS
%define tcp_sessions STACK_BOOKKEEPING
%define FTP_CONTROL_PORT 21
%define FTP_PASSIVE_PORT 2120
%define ftp_control (tcp_sessions+TCP_COUNT*TCP_SESSION_SIZE)
%define ftp_data (ftp_control+TCP_SESSION_SIZE)
%ifdef CF_HTTP
%define http_socket (ftp_data+TCP_SESSION_SIZE)
%endif
%ifdef CF_NATIVE_SOCKETS
%define tcp_clients (http_socket+TCP_SESSION_SIZE)
%define TCP_NATIVE_END (tcp_clients+TCP_NATIVE_SLOTS*TCP_SESSION_SIZE)
%define TCP_SERVICE_END tcp_clients
; Native connections reuse fields that belong to Telnet negotiation.
%define tcp_user_flags iac_state
%define tcp_user_started iac_data
%define tcp_user_hop (iac_data+2)
%define tcp_user_listener (iac_data+6)
%define TCP_FD 1
%define TCP_FAULT 2
%define TCP_EOF 4
%define TCP_READ_CLOSED 8
%define TCP_BOUND_EXACT 16
%define TCP_BOUND_LOOP 32
; Listening descriptors use their file position and size fields for state.
%define LISTENER_PORT 2
%define LISTENER_NEXT VFS_SIZE
%define LISTENER_PENDING VFS_POS
%define LISTENER_BIND VFS_SIZE_HIGH
%else
%define TCP_SERVICE_END (tcp_sessions+TCP_SLOTS*TCP_SESSION_SIZE)
%endif
%define NIC NE2K_BASE
%define NIC_ISR_PRX 0x01
%define NIC_ISR_OVW 0x10
%define TX_PAGE 0x40
%define RX_START 0x46
%define RX_STOP 0x80
%define INPUT_SIZE TCP_IN_BYTES
%define OUTPUT_SIZE TCP_OUT_BYTES
%define TCP_MSS TCP_SEND_BYTES
%define RX_FRAME_BYTES 640
%define NETBUF_INPUT 0
%define NETBUF_OUTPUT INPUT_SIZE
%assign NETBUF_PENDING INPUT_SIZE+OUTPUT_SIZE
%define ETH_TYPE 12
%define IP 14
%define TCP 34
%assign TX_FRAME_BYTES TCP+8+4+512+2
%ifdef CF_NATIVE_SOCKETS
    rx_packet equ start
    tx_packet equ rx_packet+RX_FRAME_BYTES+2
    net_packet_bytes equ RX_FRAME_BYTES+2+TX_FRAME_BYTES
%endif
%define TCP_FIN 1
%define TCP_SYN 2
%define TCP_RST 4
%define TCP_PSH 8
%define TCP_ACK 16
%define TCP_LISTEN 0
%define TCP_SYN_RECEIVED 1
%define TCP_OPEN 2
%define TCP_CLOSING 3
%define TCP_SYN_SENT 4
%define TCP_RESOLVING 5

%macro nic_out 2
    mov dx, NIC+%1
    mov al, %2
    out dx, al
%endmacro

%macro nic_next 1
    inc dx
    mov al, %1
    out dx, al
%endmacro

nic_init:
    mov dx, NIC+0x1f
    in al, dx
    out dx, al
    nic_out 0, 0x21
    in al, dx
    cmp al, 0x21
    jne .absent
    mov si, nic_setup
    call nic_write_table
    xor bx, bx
    mov di, rx_packet
    mov cx, 32
    call nic_read
    mov si, rx_packet
    mov di, mac
    mov cx, 6
.prom:
    movsb
    inc si
    loop .prom
    mov si, nic_ring_setup
    call nic_write_table
    mov si, mac
    mov dx, NIC+1
    mov cx, 6
.par:
    lodsb
    out dx, al
    inc dx
    loop .par
    mov si, nic_start_setup
    call nic_write_table
    mov byte [rx_next], RX_START+1
    mov byte [nic_present], 1
.absent:
    ret

; Each table contains register/value pairs, followed by a terminator.
nic_write_table:
    lodsb
    cmp al, 0xff
    je .done
    mov dx, NIC
    add dl, al
%if (NIC & 255) > 224
    adc dh, 0
%endif
    lodsb
    out dx, al
    jmp short nic_write_table
.done:
    ret

nic_setup:
    db 14, 0x49                ; 16-bit remote DMA, normal operation
    db 10, 0, 11, 0
    db 12, 0x20                ; monitor until setup is complete
    db 13, 2, 15, 0, 7, 0xff  ; internal loopback, masked IRQs
    db 0xff
nic_ring_setup:
    db 0, 0x21, 1, RX_START, 2, RX_STOP, 3, RX_START, 4, TX_PAGE
    db 0, 0x61, 0xff
nic_start_setup:
    db 7, RX_START+1, 0, 0x22, 7, 0xff, 13, 0
    db 12, 4                   ; physical and broadcast
    db 0xff

; BX NIC memory address, CX even byte count, ES:DI destination.
nic_read:
    nic_out 0, 0x22
    call nic_dma_setup
    nic_out 0, 0x0a
    mov dx, NIC+16
    shr cx, 1
    rep insw
    nic_out 0, 0x22
    ret

; BX NIC memory address, CX byte count.
nic_dma_setup:
    nic_out 7, 0x40
    nic_next bl
    nic_next bh
    nic_next cl
    nic_next ch
    ret

; CF reports transmit hardware still busy.
nic_send:
    mov dx, NIC
    in al, dx
    test al, 5                 ; A stopped adapter or a transmit in progress.
    jnz .busy
    cmp cx, 60
    jae .size_ok
    mov di, tx_packet
    add di, cx
    neg cx
    add cx, 60
    xor ax, ax
    rep stosb
    mov cx, 60
.size_ok:
    push cx
    inc cx
    and cx, 0xfffe
    push bx
    mov bx, TX_PAGE*256
    call nic_dma_setup
    pop bx
    nic_out 0, 0x12
    mov dx, NIC+16
    mov si, tx_packet
    shr cx, 1
    rep outsw
    pop cx
    nic_out 0, 0x22
    nic_out 4, TX_PAGE
    nic_next cl
    nic_next ch
    nic_out 0, 0x26
%ifdef CF_NATIVE_SOCKETS
    add word [nic_output_packets], 1
    adc word [nic_output_packets+2], 0
%else
    inc word [nic_output_packets]
%endif
    clc
    ret
.busy:
    stc
    ret

net_poll:
%ifdef CF_NATIVE_SOCKETS
    call tcp_loop_receive
    cmp byte [nic_present], 1
    jb .transmit
    ja .restart
    mov dx, NIC+7              ; Page zero interrupt status, with IRQs masked.
    in al, dx
    test al, NIC_ISR_OVW
    jnz .overrun
    test al, NIC_ISR_PRX
    jnz .drain
    cmp byte [nic_rx_pending], 0
    jne .drain
    test byte [ticks], 7       ; Check the ring every 80 ms even without PRX.
    jnz .transmit
.drain:
    mov al, NIC_ISR_PRX         ; Clear before draining so new arrivals latch.
    out dx, al
%else
    cmp byte [nic_present], 0
    je .done
%endif
    mov bp, 4
.receive:
    push bp
    call receive_packet
    pop bp
%ifdef CF_NATIVE_SOCKETS
    jc .empty
    dec bp
    jnz .receive
    mov byte [nic_rx_pending], 1
    jmp short .transmit
.empty:
    mov byte [nic_rx_pending], 0
    jmp short .transmit
.overrun:
    nic_out 0, 0x21             ; Stop the adapter before resetting the ring.
    ; Allow two full 10 ms intervals even with a timer delivery pending.
    mov byte [nic_present], -3
    add word [nic_rx_overruns], 1
    adc word [nic_rx_overruns+2], 0
    ret
.restart:
    inc byte [nic_present]
    jnz .done
    ; Reload the ring and station address. TCP can retransmit unacked data.
    jmp nic_init
%else
    jc .transmit
    dec bp
    jnz .receive
%endif
.transmit:
    mov bp, tcp_sessions
.next_session:
    call tcp_poll
    add bp, TCP_SESSION_SIZE
    cmp bp, TCP_SERVICE_END
    jb .next_session
%ifdef CF_NATIVE_SOCKETS
.next_native:
    call tcp_user_poll
    add bp, TCP_SESSION_SIZE
    cmp bp, TCP_NATIVE_END
    jb .next_native
%endif
    call ftp_poll
%ifdef CF_HTTP
    call http_poll
%endif
%ifdef CF_NATIVE_SOCKETS
    cmp byte [nic_present], 0
    je .done
%endif
    call tftp_poll
    call tftpc_poll
    call icmp_poll
    call dns_poll
    call dhcp_poll
.done:
    ret

receive_packet:
    nic_out 0, 0x62
    mov dx, NIC+7
    in al, dx
    mov ah, al
    nic_out 0, 0x22
    cmp ah, [rx_next]
    je .empty
    mov bh, [rx_next]
    xor bl, bl
    mov di, rx_header
    mov cx, 4
    call nic_read
    mov al, [rx_header+1]
    cmp al, RX_START
    jb .reset_ring
    cmp al, RX_STOP
    jb .advance
.reset_ring:
    mov al, ah
.advance:
    mov [rx_next], al
    mov cx, [rx_header+2]
    sub cx, 4                   ; omit FCS
    cmp cx, 14
    jb .release
    cmp cx, RX_FRAME_BYTES
    ja .release
    test byte [rx_header], 1
    jz .release
    mov [rx_length], cx
    inc cx
    and cx, 0xfffe
    mov di, rx_packet
    mov bl, 4
    mov ax, RX_STOP*256
    sub ax, bx
    cmp cx, ax
    jbe .last_chunk
    sub cx, ax
    push cx
    mov cx, ax
    call nic_read
    pop cx
    mov bx, RX_START*256
.last_chunk:
    call nic_read
.release:
    mov al, [rx_next]
    cmp al, RX_START
    jne .boundary
    mov al, RX_STOP
.boundary:
    dec al
    mov dx, NIC+3
    out dx, al
    cmp word [rx_length], 0
    je .handled
%ifdef CF_NATIVE_SOCKETS
    add word [nic_input_packets], 1
    adc word [nic_input_packets+2], 0
%else
    inc word [nic_input_packets]
%endif
    call ethernet_input
    mov word [rx_length], 0
.handled:
    clc
    ret
.empty:
    stc
    ret

ethernet_input:
    mov ax, [rx_packet+ETH_TYPE]
    cmp ax, 0x0608
    je arp_input
    cmp ax, 0x0008
    je ipv4_input
    ret

arp_input:
    cmp word [rx_length], 42
    jb .done
    cmp word [rx_packet+14], 0x0100
    jne .done
    cmp word [rx_packet+16], 0x0008
    jne .done
    cmp word [rx_packet+18], 0x0406
    jne .done
    mov ax, [local_ip]
%ifdef CF_DHCP_LEASE
    test ax, ax
    jz .done
%endif
    cmp word [rx_packet+38], ax
    jne .done
    mov ax, [local_ip+2]
    cmp word [rx_packet+40], ax
    jne .done
%ifdef CF_NATIVE_SOCKETS
    add word [arp_input_packets], 1
    adc word [arp_input_packets+2], 0
%endif
    cmp word [rx_packet+20], 0x0200
    je icmp_arp_reply
    cmp word [rx_packet+20], 0x0100
    jne .done
    call arp_remember
    mov si, rx_packet+6
    call ethernet_reply
    mov si, rx_packet+12
    mov di, tx_packet+12
    mov cx, 8
    rep movsb
    mov word [di], 0x0200
    add di, 2
    mov si, mac
    mov cx, 5
    rep movsw                  ; MAC followed by our IPv4 address
    mov si, rx_packet+22
    mov cx, 5
    rep movsw
    mov cx, 42
    call nic_send
.done:
    ret

ethernet_reply:
    mov di, tx_packet
    mov cx, 3
    rep movsw
ethernet_source:
    mov si, mac
    mov cx, 3
    rep movsw
    ret

ipv4_input:
    cmp word [rx_length], IP+20
    jb .done
    cmp byte [rx_packet+IP], 0x45
    jne .done
    test word [rx_packet+IP+6], 0xffbf
    jnz .done
%ifdef CF_NATIVE_SOCKETS
    cmp byte [tcp_loop_input], 0
    je .hardware
    mov ax, [rx_packet+IP+16]
    mov dx, [rx_packet+IP+18]
    call tcp_local_address
    je .ip_length
    jmp .done
.hardware:
%endif
    mov ax, [local_ip]
    cmp word [rx_packet+IP+16], ax
    jne .dhcp
    mov ax, [local_ip+2]
    cmp word [rx_packet+IP+18], ax
    je .ip_length
.dhcp:
    cmp byte [rx_packet+IP+9], 17
    jne .done
    cmp word [rx_length], 42
    jb .done
    cmp word [rx_packet+36], DHCP_WIRE
    jne .done
    cmp byte [dhcp_status], 0
%ifdef CF_DHCP_LEASE
    jne .broadcast
    cmp byte [dhcp_lease_state], LEASE_RENEW
    jb .done
    cmp byte [dhcp_lease_state], LEASE_REBIND
    ja .done
.broadcast:
%else
    je .done
%endif
    cmp word [rx_packet+IP+16], -1
    jne .offered
    cmp word [rx_packet+IP+18], -1
    je .ip_length
.offered:
    mov ax, [dhcp_ip]
    cmp word [rx_packet+IP+16], ax
    jne .done
    mov ax, [dhcp_ip+2]
    cmp word [rx_packet+IP+18], ax
    jne .done
.ip_length:
%ifdef CF_NATIVE_SOCKETS
    cmp byte [tcp_loop_input], 0
    jne .online
%endif
%ifdef CF_DHCP_LEASE
    cmp word [local_ip], 0
    jne .online
    cmp byte [rx_packet+IP+9], 17
    jne .done
    cmp word [rx_length], 42
    jb .done
    cmp word [rx_packet+36], DHCP_WIRE
    jne .done
.online:
%endif
    mov ax, [rx_packet+IP+2]
    xchg al, ah
    cmp ax, 20
    jb .done
    mov dx, [rx_length]
    sub dx, IP
    cmp ax, dx
    ja .done
    sub ax, 20
    mov [segment_length], ax
    mov si, rx_packet+IP
    mov cx, 20
    xor ax, ax
    call checksum
    cmp ax, 0xffff
    jne .done
%ifdef CF_NATIVE_SOCKETS
    cmp byte [tcp_loop_input], 0
    jne .tcp_header
    add word [ipv4_input_packets], 1
    adc word [ipv4_input_packets+2], 0
    cmp byte [rx_packet+IP+9], 1
    je .icmp
    cmp byte [rx_packet+IP+9], 17
    je .udp
%else
    cmp byte [rx_packet+IP+9], 1
    je icmp_input
    cmp byte [rx_packet+IP+9], 17
    je udp_input
%endif
    cmp byte [rx_packet+IP+9], 6
    jne .done
%ifdef CF_NATIVE_SOCKETS
    mov ax, [rx_packet+IP+12]
    cmp al, 127
    je .done
    mov dx, [rx_packet+IP+14]
    call tcp_local_address
    je .done
    add word [tcp_input_packets], 1
    adc word [tcp_input_packets+2], 0
.tcp_header:
%endif
    cmp word [segment_length], 20
    jb .done
    mov di, rx_packet
    mov cx, [segment_length]
    call tcp_checksum
    cmp ax, 0xffff
    jne .done
    xor ax, ax
    mov al, [rx_packet+TCP+12]
    shr ax, 2
    and ax, 0x003c
    cmp ax, 20
    jb .done
    mov cx, [segment_length]
    sub cx, ax
    jb .done
    mov [incoming_length], cx
    add ax, rx_packet+TCP
    mov [incoming_payload], ax
    mov al, [rx_packet+TCP+13]
    mov [incoming_flags], al
    mov si, rx_packet+TCP+4
    call read_seq
    mov [incoming_seq], ax
    mov [incoming_seq+2], dx
    jmp tcp_dispatch
%ifdef CF_NATIVE_SOCKETS
.icmp:
    add word [icmp_input_packets], 1
    adc word [icmp_input_packets+2], 0
    jmp icmp_input
.udp:
    add word [udp_input_packets], 1
    adc word [udp_input_packets+2], 0
    jmp udp_input
%endif
.done:
    ret

; Sum network words, using little-endian addition so the resulting
; checksum can be stored directly. AX is the running one's-complement sum.
checksum:
    shr cx, 1
    pushf
    jcxz .tail
.word:
    add ax, [si]
    adc ax, 0
    add si, 2
    loop .word
.tail:
    popf
    jnc .done
    xor bx, bx
    mov bl, [si]
    add ax, bx
    adc ax, 0
.done:
    ret

; DI Ethernet frame, CX TCP length.
tcp_checksum:
    push cx
    xchg cl, ch
    mov ax, 0x0600
    add ax, cx
    adc ax, 0
    lea si, [di+IP+12]
    mov cx, 8
    call checksum
    pop cx
    lea si, [di+TCP]
    jmp checksum

read_seq:
    lodsw
    xchg al, ah
    mov dx, ax
    lodsw
    xchg al, ah
    ret

write_seq:
    xchg ax, dx
    xchg al, ah
    stosw
    mov ax, dx
    xchg al, ah
    stosw
    ret

tcp_dispatch:
    mov ax, [rx_packet+TCP+2]
%ifdef CF_NATIVE_SOCKETS
    mov bp, tcp_clients
.native:
    call tcp_user_match
    je tcp_user_input
    add bp, TCP_SESSION_SIZE
    cmp bp, TCP_NATIVE_END
    jb .native
    call tcp_listener_lookup
    test si, si
    jnz tcp_user_listen_input
%endif
    cmp ax, FTP_CONTROL_PORT << 8
    je .ftp_control
    cmp ax, ((FTP_PASSIVE_PORT & 255) << 8) | (FTP_PASSIVE_PORT >> 8)
    je .ftp_data
%ifdef CF_HTTP
    cmp ax, 80 << 8
    je .http
%endif
    cmp ax, 0x1700
    jne .done
    mov bp, tcp_sessions
    mov dx, 1
    xor di, di
.search:
    cmp byte [bp+tcp_state], TCP_LISTEN
    jne .peer
    test di, di
    jnz .next
    mov di, bp
    mov cx, dx
    jmp .next
.peer:
    mov ax, [rx_packet+TCP]
    cmp ax, [bp+peer_port]
    jne .next
    mov ax, [rx_packet+IP+12]
    cmp ax, [bp+peer_ip]
    jne .next
    mov ax, [rx_packet+IP+14]
    cmp ax, [bp+peer_ip+2]
    je tcp_input
.next:
    add bp, TCP_SESSION_SIZE
    inc dx
%if TTY_COUNT > CONVENTIONAL_TTYS
    cmp dx, [boot_tty_limit]
%else
    cmp dx, TTY_COUNT
%endif
    jb .search
    test di, di
    jz .done
    mov bp, di
    mov dx, cx
    jmp tcp_listen
%ifdef CF_HTTP
.http:
    mov bp, http_socket
    xor dx, dx
    jmp .single
%endif
.ftp_control:
    mov bp, ftp_control
    xor dx, dx
    jmp .single
.ftp_data:
    mov bp, ftp_data
    xor dx, dx
    cmp byte [ftp_armed], 0
    je .done
    mov ax, [rx_packet+IP+12]
    cmp ax, [ss:ftp_control+peer_ip]
    jne .done
    mov ax, [rx_packet+IP+14]
    cmp ax, [ss:ftp_control+peer_ip+2]
    jne .done
.single:
    cmp byte [bp+tcp_state], TCP_LISTEN
    je tcp_listen
    mov ax, [rx_packet+TCP]
    cmp ax, [bp+peer_port]
    jne .done
    mov ax, [rx_packet+IP+12]
    cmp ax, [bp+peer_ip]
    jne .done
    mov ax, [rx_packet+IP+14]
    cmp ax, [bp+peer_ip+2]
    je tcp_input
.done:
%ifdef CF_NATIVE_SOCKETS
    jmp tcp_loop_reject
%else
    ret
%endif

tcp_input:
    test byte [incoming_flags], TCP_RST
    jnz tcp_reset
    test byte [incoming_flags], TCP_SYN
    jnz .done
    cmp byte [bp+tcp_state], TCP_SYN_RECEIVED
    jne .ack
    mov ax, [incoming_seq]
    cmp ax, [bp+recv_next]
    jne .done
    mov ax, [incoming_seq+2]
    cmp ax, [bp+recv_next+2]
    jne .done
.ack:
    test byte [incoming_flags], TCP_ACK
    jz .done
    mov ax, [rx_packet+TCP+14]
    xchg al, ah
    mov [bp+peer_window], ax
    cmp byte [bp+pending_flags], 0
    je .payload
    mov si, rx_packet+TCP+8
    call read_seq
    mov cx, [bp+pending_length]
    test byte [bp+pending_flags], TCP_SYN|TCP_FIN
    jz .ack_length
    inc cx
.ack_length:
    mov bx, [bp+send_next]
    mov si, [bp+send_next+2]
    add bx, cx
    adc si, 0
    cmp ax, bx
    jne .payload
    cmp dx, si
    jne .payload
    mov [bp+send_next], ax
    mov [bp+send_next+2], dx
    mov al, [bp+pending_flags]
    mov byte [bp+pending_flags], 0
    test al, TCP_FIN
    jz .syn
%ifdef CF_NATIVE_SOCKETS
    cmp bp, tcp_clients
    jae .payload
%endif
    jmp tcp_reset
.syn:
    test al, TCP_SYN
    jz .payload
    mov byte [bp+tcp_state], TCP_OPEN
%ifdef CF_NATIVE_SOCKETS
    cmp bp, tcp_clients
    jae .payload
%endif
    cmp bp, ftp_control
    jb .terminal
%ifdef CF_HTTP
    cmp bp, http_socket
    je .http
%endif
    call ftp_connected
    jmp .payload
%ifdef CF_HTTP
.http:
    call http_connected
    jmp .payload
%endif
.terminal:
    mov al, 255
    call net_put_byte
    mov al, 251                ; WILL ECHO
    call net_put_byte
    mov al, 1
    call net_put_byte
    mov al, 255
    call net_put_byte
    mov al, 251                ; WILL SUPPRESS-GO-AHEAD
    call net_put_byte
    mov al, 3
    call net_put_byte
    call telnet_offer
    mov bx, [bp+tcp_tty]
    shl bx, 1
    xor dx, dx
    call init_process
.payload:
    cmp byte [bp+tcp_state], TCP_OPEN
%ifdef CF_NATIVE_SOCKETS
    je .receive
    cmp bp, tcp_clients
    jb .done
    cmp byte [bp+tcp_state], TCP_CLOSING
%endif
    jne .done
%ifdef CF_NATIVE_SOCKETS
.receive:
%endif
    mov cx, [incoming_length]
    test byte [incoming_flags], TCP_FIN
    jnz .need_ack
    jcxz .done
.need_ack:
    mov byte [bp+ack_needed], 1
    mov ax, [incoming_seq]
    cmp ax, [bp+recv_next]
    jne .done
    mov ax, [incoming_seq+2]
    cmp ax, [bp+recv_next+2]
    jne .done
    mov ax, INPUT_SIZE
    sub ax, [bp+input_count]
    cmp cx, ax
    ja .done
    add [bp+recv_next], cx
    adc word [bp+recv_next+2], 0
    add [bp+input_count], cx
    mov si, [incoming_payload]
    mov bx, [bp+input_tail]
    jcxz .finish
    push es
    mov ax, NETBUF_SEG
    mov es, ax
.put_byte:
    lodsb
    mov di, bx
    add di, [bp+tcp_buffer]
    mov [es:di+NETBUF_INPUT], al
    inc bx
    and bx, INPUT_SIZE-1
    loop .put_byte
    pop es
    mov [bp+input_tail], bx
.finish:
    test byte [incoming_flags], TCP_FIN
    jz .done
    add word [bp+recv_next], 1
    adc word [bp+recv_next+2], 0
%ifdef CF_NATIVE_SOCKETS
    cmp bp, tcp_clients
    jae tcp_user_peer_fin
%endif
%ifdef CF_HTTP
    cmp bp, http_socket
    je http_peer_fin
%endif
    mov byte [bp+tcp_close], 1
    cmp bp, ftp_control
    jae .done
    call tcp_detach
.done:
    ret

tcp_listen:
%ifdef CF_NATIVE_SOCKETS
    cmp byte [tcp_loop_input], 0
    jne .flags
%endif
    cmp byte [dhcp_status], 0
    jne .done
.flags:
    mov al, [incoming_flags]
    and al, TCP_SYN|TCP_ACK|TCP_RST|TCP_FIN
    cmp al, TCP_SYN
    jne .done
%ifdef CF_NATIVE_SOCKETS
    mov al, INETD_TELNET
    cmp bp, ftp_control
    jb .service
    mov al, INETD_FTP
    je .service
    mov al, INETD_HTTP
    cmp bp, http_socket
    jne .native
.service:
    test [inetd_disabled], al
    jnz .done
.native:
    cmp bp, tcp_clients
    jb .store
    mov [ss:di+LISTENER_PENDING], bp
    mov [bp+tcp_user_listener], di
.store:
%endif
    mov [bp+tcp_tty], dx
    mov ax, bp
%ifdef CF_NATIVE_SOCKETS
    call tcp_buffer_offset
%else
    sub ax, tcp_sessions
    xor dx, dx
    mov cx, TCP_SESSION_SIZE
    div cx
    imul ax, ax, TCP_BUFFER_BYTES
%endif
    mov [bp+tcp_buffer], ax
    mov ax, [rx_packet+TCP+2]
    mov [bp+tcp_local_port], ax
    push es
    mov ax, STACK_SEG
    mov es, ax
    mov si, rx_packet+6
    lea di, [bp+peer_mac]
    mov cx, 3
    rep movsw
    mov si, rx_packet+IP+12
    movsw
    movsw
    pop es
    mov ax, [rx_packet+TCP]
    mov [bp+peer_port], ax
    mov ax, [incoming_seq]
    mov dx, [incoming_seq+2]
    add ax, 1
    adc dx, 0
    mov [bp+recv_next], ax
    mov [bp+recv_next+2], dx
    mov ax, [ticks]
    mov [bp+send_next], ax
    inc word [sequence_epoch]
    mov ax, [sequence_epoch]
    mov [bp+send_next+2], ax
    mov byte [bp+tcp_state], TCP_SYN_RECEIVED
    mov al, TCP_SYN|TCP_ACK
    xor cx, cx
    jmp tcp_queue
.done:
%ifdef CF_NATIVE_SOCKETS
    jmp tcp_loop_reject
%else
    ret
%endif

%ifdef CF_NATIVE_SOCKETS
tcp_buffer_offset:
    sub ax, tcp_sessions
    xor dx, dx
    mov cx, TCP_SESSION_SIZE
    div cx
    imul ax, ax, TCP_BUFFER_BYTES
    ret
%endif

tcp_reset:
%ifdef CF_NATIVE_SOCKETS
    cmp bp, tcp_clients
    jae tcp_user_reset
%endif
%ifdef CF_HTTP
    cmp bp, http_socket
    jne .ordinary
    call http_release
    jmp .clear
.ordinary:
%endif
    cmp bp, ftp_control
    jb .terminal
    call ftp_detach
    jmp .clear
.terminal:
    call tcp_detach
.clear:
    mov di, bp
tcp_clear:
    push es
    mov ax, STACK_SEG
    mov es, ax
    mov cx, TCP_SESSION_SIZE
    xor ax, ax
    rep stosb
    pop es
    ret

tcp_detach:
    mov bx, [bp+tcp_tty]
    shl bx, 1
    call drop_session
    ret

tcp_poll:
    cmp byte [bp+tcp_state], TCP_LISTEN
    je .done
    cmp byte [bp+pending_flags], 0
    je .new
    cmp byte [bp+send_tries], 0
    je .send
    mov ax, [ticks]
    sub ax, [bp+last_send]
    cmp ax, 50
    jb .maybe_ack
    cmp byte [bp+send_tries], 12
    jae tcp_reset
.send:
    mov al, [bp+pending_flags]
    mov cx, [bp+pending_length]
    jmp tcp_transmit_pending
.new:
    cmp byte [bp+tcp_state], TCP_OPEN
    jne .maybe_ack
    mov cx, [bp+output_count]
    jcxz .maybe_fin
    cmp cx, [bp+peer_window]
    jbe .mss
    mov cx, [bp+peer_window]
.mss:
    jcxz .maybe_ack
    cmp cx, TCP_MSS
    jbe .copy
    mov cx, TCP_MSS
.copy:
    mov di, [bp+tcp_buffer]
    add di, NETBUF_PENDING
    mov bx, [bp+output_head]
    push cx
    push es
    mov ax, NETBUF_SEG
    mov es, ax
    sub [bp+output_count], cx
.byte:
    mov si, bx
    add si, [bp+tcp_buffer]
    mov al, [es:si+NETBUF_OUTPUT]
    stosb
    inc bx
    and bx, OUTPUT_SIZE-1
    loop .byte
    pop es
    mov [bp+output_head], bx
    pop cx
    mov al, TCP_ACK|TCP_PSH
    jmp tcp_queue
.maybe_fin:
    cmp byte [bp+tcp_close], 0
    je .maybe_ack
    mov byte [bp+tcp_state], TCP_CLOSING
    mov al, TCP_FIN|TCP_ACK
    jmp tcp_queue
.maybe_ack:
    cmp byte [bp+ack_needed], 0
    je .done
    xor cx, cx
    mov al, TCP_ACK
    call tcp_send
.done:
    ret

tcp_queue:
    mov [bp+pending_flags], al
    mov [bp+pending_length], cx
    mov byte [bp+send_tries], 0
tcp_transmit_pending:
    call tcp_send
    jc .busy
    inc byte [bp+send_tries]
    mov ax, [ticks]
    mov [bp+last_send], ax
.busy:
    ret

tcp_send:
    mov [out_flags], al
    mov [out_length], cx
    lea si, [bp+peer_mac]
    mov di, tx_packet
    mov cx, 3
    ss rep movsw
    call ethernet_source
    mov ax, 0x0008
    stosw
    mov ax, 0x0045
    stosw
    mov ax, [out_length]
    add ax, 40
    test byte [out_flags], TCP_SYN
    jz .ip_length
    add ax, 4
.ip_length:
    xchg al, ah
    stosw
    xor ax, ax
    stosw
    stosw
    mov ax, 0x0640
    stosw
    xor ax, ax
    stosw
    mov si, local_ip
%ifdef CF_NATIVE_SOCKETS
    cmp word [bp+peer_ip], 0x007f
    jne .ip_source
    cmp word [bp+peer_ip+2], 0x0100
    jne .ip_source
    mov si, tcp_loop_address
.ip_source:
%endif
    movsw
    movsw
    lea si, [bp+peer_ip]
    ss movsw
    ss movsw
    mov ax, [bp+tcp_local_port]
    stosw
    mov ax, [bp+peer_port]
    stosw
    mov ax, [bp+send_next]
    mov dx, [bp+send_next+2]
    call write_seq
    mov ax, [bp+recv_next]
    mov dx, [bp+recv_next+2]
    call write_seq
    mov al, 0x50
    test byte [out_flags], TCP_SYN
    jz .tcp_offset
    mov al, 0x60
.tcp_offset:
    mov ah, [out_flags]
    stosw
    mov ax, INPUT_SIZE
    sub ax, [bp+input_count]
    xchg al, ah
    stosw
    xor ax, ax
    stosw
    stosw
    test byte [out_flags], TCP_SYN
    jz .payload
    mov ax, 0x0402              ; maximum segment size option
    stosw
    mov ax, ((INPUT_SIZE >> 8) | ((INPUT_SIZE & 255) << 8))
    stosw
.payload:
    mov si, [bp+tcp_buffer]
    add si, NETBUF_PENDING
    mov cx, [out_length]
    push ds
    mov ax, NETBUF_SEG
    mov ds, ax
    rep movsb
    pop ds
    mov si, tx_packet+IP
    mov cx, 20
    xor ax, ax
    call checksum
    not ax
    mov [tx_packet+IP+10], ax
    mov di, tx_packet
    mov cx, [out_length]
    add cx, 20
    test byte [out_flags], TCP_SYN
    jz .tcp_length
    add cx, 4
.tcp_length:
    push cx
    call tcp_checksum
    not ax
    mov [tx_packet+TCP+16], ax
    pop cx
    add cx, TCP
%ifdef CF_NATIVE_SOCKETS
    mov ax, [bp+peer_ip]
    mov dx, [bp+peer_ip+2]
    call tcp_local_address
    jne .hardware
    call tcp_loop_send
    jmp .sent
.hardware:
%endif
    call nic_send
.sent:
    jc .done
    mov byte [bp+ack_needed], 0
.done:
    ret

%ifdef CF_NATIVE_SOCKETS
; AX:DX in wire order. ZF indicates a local TCP endpoint.
tcp_local_address:
    cmp ax, 0x007f
    jne .interface
    cmp dx, 0x0100
    ret
.interface:
    cmp ax, [local_ip]
    jne .done
    cmp dx, [local_ip+2]
.done:
    ret

; Delay delivery until the poller can use the receive scratch, so sending
; an ACK from the input path never reenters that path.
tcp_loop_send:
    cmp word [tcp_loop_length], 0
    jne .busy
    cmp cx, TCP_LOOP_BYTES
    ja .busy
    add word [loop_output_packets], 1
    adc word [loop_output_packets+2], 0
    mov [tcp_loop_length], cx
    push es
    push word NETBUF_SEG
    pop es
    mov si, tx_packet
    mov di, TCP_LOOP_OFFSET
    rep movsb
    pop es
    clc
    ret
.busy:
    stc
    ret

tcp_loop_receive:
    mov cx, [tcp_loop_length]
    jcxz .done
    add word [loop_input_packets], 1
    adc word [loop_input_packets+2], 0
    mov [rx_length], cx
    mov word [tcp_loop_length], 0
    push es
    push ds
    push ds
    pop es
    push word NETBUF_SEG
    pop ds
    mov si, TCP_LOOP_OFFSET
    mov di, rx_packet
    rep movsb
    pop ds
    mov byte [tcp_loop_input], 1
    call ipv4_input
    mov byte [tcp_loop_input], 0
    pop es
.done:
    ret

; A closed local port answers with a reset. The temporary send record
; uses the normal TCP packet builder without occupying a connection slot.
tcp_loop_reject:
    cmp byte [tcp_loop_input], 0
    je .done
    test byte [incoming_flags], TCP_RST
    jnz .done
    push bp
    sub sp, TCP_SESSION_SIZE
    mov bp, sp
    mov di, bp
    call tcp_clear
    mov ax, [rx_packet+TCP]
    mov [bp+peer_port], ax
    mov ax, [rx_packet+TCP+2]
    mov [bp+tcp_local_port], ax
    mov ax, [rx_packet+IP+12]
    mov [bp+peer_ip], ax
    mov ax, [rx_packet+IP+14]
    mov [bp+peer_ip+2], ax
    test byte [incoming_flags], TCP_ACK
    jz .acknowledge
    mov si, rx_packet+TCP+8
    call read_seq
    mov [bp+send_next], ax
    mov [bp+send_next+2], dx
    mov al, TCP_RST
    jmp .send
.acknowledge:
    mov ax, [incoming_seq]
    mov dx, [incoming_seq+2]
    add ax, [incoming_length]
    adc dx, 0
    test byte [incoming_flags], TCP_SYN | TCP_FIN
    jz .ack_number
    add ax, 1
    adc dx, 0
.ack_number:
    mov [bp+recv_next], ax
    mov [bp+recv_next+2], dx
    mov al, TCP_RST | TCP_ACK
.send:
    xor cx, cx
    call tcp_send
    add sp, TCP_SESSION_SIZE
    pop bp
.done:
    ret

tcp_loop_address db 127,0,0,1
%endif

; DL is the nonzero terminal number. Preserve the syscall frame BP.
net_session:
    push ax
    push dx
    mov al, dl
    dec al
    xor ah, ah
    mov bp, TCP_SESSION_SIZE
    mul bp
    mov bp, ax
    add bp, tcp_sessions
    pop dx
    pop ax
    ret

net_close_tty:
    push bp
    call net_session
    mov byte [bp+tcp_close], 1
    pop bp
    ret

net_putchar:
    push bp
    call net_session
    cmp al, 255
    jne .byte
    cmp word [bp+output_count], OUTPUT_SIZE-2
    ja .full
    call net_put_byte
.byte:
    call net_put_byte
    pop bp
    ret
.full:
    pop bp
    stc
    ret

net_put_byte:
    cmp word [bp+output_count], OUTPUT_SIZE
    jae .full
    push bx
    push si
    push es
    mov bx, NETBUF_SEG
    mov es, bx
    mov bx, [bp+output_tail]
    mov si, bx
    add si, [bp+tcp_buffer]
    mov [es:si+NETBUF_OUTPUT], al
    pop es
    inc bx
    and bx, OUTPUT_SIZE-1
    mov [bp+output_tail], bx
    inc word [bp+output_count]
    pop si
    pop bx
    clc
    ret
.full:
    stc
    ret

; Consume Telnet negotiation. The server offers echo and suppress-go-ahead.
net_getchar:
    push bp
    call net_session
    push bx
    push es
    mov ax, NETBUF_SEG
    mov es, ax
.next:
    cmp word [bp+input_count], 0
    je .empty
    mov bx, [bp+input_head]
    mov si, bx
    add si, [bp+tcp_buffer]
    mov al, [es:si+NETBUF_INPUT]
    inc bx
    and bx, INPUT_SIZE-1
    mov [bp+input_head], bx
    dec word [bp+input_count]
    cmp word [bp+input_count], INPUT_SIZE-1
    jne .telnet
    mov byte [bp+ack_needed], 1
.telnet:
    mov bl, [bp+iac_state]
    cmp bl, 250                ; discard subnegotiation through IAC SE
    je .subneg
    cmp bl, 240
    je .subneg_end
    cmp bl, 255
    je .command
    test bl, bl
    jnz .option
    cmp al, 255
    jne .done
    mov [bp+iac_state], al
    jmp .next
.command:
    mov byte [bp+iac_state], 0
    cmp al, 255
    je .done
    cmp al, 244                ; Interrupt Process
    je .interrupt
    cmp al, 237                ; Suspend
    je .suspend
    cmp al, 250
    je .begin_subneg
    cmp al, 251
    jb .next
    cmp al, 254
    jbe .store
    jmp .next
.interrupt:
    mov al, 3
    jmp .done
.suspend:
    mov al, 26
    jmp .done
.begin_subneg:
    mov byte [bp+iac_count], 0
.store:
    mov [bp+iac_state], al
    jmp .next
.option:
    mov byte [bp+iac_state], 0
    cmp bl, 251
    jne .client_do
    cmp al, 31                 ; negotiated NAWS
    je .next
    cmp al, 24                 ; negotiated terminal type
    jne .refuse
    call telnet_ttype_request
    jmp .next
.client_do:
    cmp bl, 253
    jne .next
    cmp al, 1
    je .next
    cmp al, 3
    je .next
.refuse:
    cmp word [bp+output_count], OUTPUT_SIZE-3
    ja .next
    mov bh, al
    mov al, 255
    call net_put_byte
    mov al, 252
    cmp bl, 253
    je .option_reply
    mov al, 254
.option_reply:
    call net_put_byte
    mov al, bh
    call net_put_byte
    jmp .next
.subneg:
    cmp al, 255
    jne .subneg_byte
    mov byte [bp+iac_state], 240
    jmp .next
.subneg_end:
    cmp al, 240
    je .subneg_finish
    mov byte [bp+iac_state], 250
    cmp al, 255
    jne .next
.subneg_byte:
    xor bx, bx
    mov bl, [bp+iac_count]
    cmp bl, TERM_NAME_MAX+3
    jae .next
    mov si, bx
    mov [bp+si+iac_data], al
    inc byte [bp+iac_count]
    jmp .next
.subneg_finish:
    mov byte [bp+iac_state], 0
    call telnet_subneg
    jmp .next
.empty:
    xor al, al
.done:
    xor ah, ah
    pop es
    pop bx
    pop bp
    ret

%macro net_bss 0
nic_present resb 1             ; 1 ready, 0 absent, negative while stopped.
%ifdef CF_NATIVE_SOCKETS
nic_rx_pending resb 1
nic_input_packets resd 1
nic_output_packets resd 1
arp_input_packets resd 1
ipv4_input_packets resd 1
icmp_input_packets resd 1
udp_input_packets resd 1
tcp_input_packets resd 1
loop_input_packets resd 1
loop_output_packets resd 1
tcp_loop_length resw 1
tcp_loop_input resb 1
%else
nic_input_packets resw 1
nic_output_packets resw 1
%endif
rx_next resb 1
rx_header resb 4
rx_length resw 1
segment_length resw 1
incoming_length resw 1
incoming_payload resw 1
incoming_flags resb 1
incoming_seq resd 1
out_flags resb 1
out_length resw 1
sequence_epoch resw 1
%ifdef NO_NIC
; Keep just the ATA sector scratch used by the non-network build.
rx_packet resb 512
tx_packet equ rx_packet
%elifndef CF_NATIVE_SOCKETS
rx_packet resb RX_FRAME_BYTES+2
tx_packet resb TX_FRAME_BYTES
%endif
%endmacro
