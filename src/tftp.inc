; Read-only TFTP with RFC 1350's default 512-byte blocks. The service sends
; one block at a time and retains the offset until the matching ACK arrives.
%define UDP 34
%assign TFTP UDP+8
%define TFTP_TID 1069
%assign TFTP_WIRE (TFTP_TID >> 8) | ((TFTP_TID & 255) << 8)

%ifdef NO_NIC
udp_input:
tftp_poll:
    ret

%macro tftp_bss 0
tftp_active resb 1
%endmacro
%else
udp_input:
    mov cx, [segment_length]
    cmp cx, 8
    jb .done
    mov ax, [rx_packet+UDP+4]
    xchg al, ah
    cmp ax, cx
    jne .done
    cmp word [rx_packet+UDP+6], 0
    je .port
    push cx
    call udp_checksum
    pop cx
    cmp ax, 0xffff
    jne .done
.port:
    mov ax, [rx_packet+UDP+2]
    cmp ax, DHCP_WIRE
    je dhcp_input
    cmp ax, DNS_WIRE
    je dns_input
    cmp cx, 12
%ifdef CF_NATIVE_SOCKETS
    jb udp_user_input
%else
    jb .done
%endif
    cmp ax, [tftpc_port]
    je tftpc_input
    cmp ax, 69 << 8
    je .request
    cmp ax, TFTP_WIRE
    je .ack
%ifdef CF_NATIVE_SOCKETS
    jmp udp_user_input
%endif
.done:
    ret
.request:
%ifdef CF_NATIVE_SOCKETS
    test byte [inetd_disabled], INETD_TFTP
    jnz udp_user_input
%endif
    cmp byte [dhcp_status], 0
    jne .done
    cmp word [rx_packet+TFTP], 0x0100
    jne .done
    cmp byte [tftp_active], 0
    jne .done
    mov si, rx_packet+TFTP+2
    mov cx, [segment_length]
    sub cx, 10
    mov bx, si
    add bx, cx
    mov di, ftp_kernel_name
    call tftp_string
    jnc .mode
    mov si, rx_packet+TFTP+2
    mov di, tftp_fullname
    call tftp_string
    jc .done
.mode:
    mov di, tftp_octet
    call tftp_string
    jc .done
    mov si, rx_packet+6
    mov di, tftp_peer_mac
    mov cx, 3
    rep movsw
    mov si, rx_packet+IP+12
    movsw
    movsw
    mov ax, [rx_packet+UDP]
    mov [tftp_peer_port], ax
    mov word [tftp_offset], 0
    mov word [tftp_number], 1
    mov byte [tftp_tries], 0
    mov byte [tftp_active], 1
    ret
.ack:
    cmp byte [tftp_active], 0
    je .done
    cmp byte [tftp_tries], 0
    je .done
    cmp word [rx_packet+TFTP], 0x0400
    jne .done
    mov ax, [rx_packet+UDP]
    cmp ax, [tftp_peer_port]
    jne .done
    mov ax, [rx_packet+IP+12]
    cmp ax, [tftp_peer_ip]
    jne .done
    mov ax, [rx_packet+IP+14]
    cmp ax, [tftp_peer_ip+2]
    jne .done
    mov ax, [rx_packet+TFTP+2]
    xchg al, ah
    cmp ax, [tftp_number]
    jne .done
    cmp word [tftp_last_size], TFTP_BLOCK
    jne .complete
    add word [tftp_offset], TFTP_BLOCK
    inc word [tftp_number]
    mov byte [tftp_tries], 0
    ret
.complete:
    mov byte [tftp_active], 0
    ret

; Compare against a server-side NUL-terminated string, bounded by UDP length.
tftp_string:
    cmp si, bx
    jae .mismatch
    lodsb
    scasb
    jne .mismatch
    test al, al
    jnz tftp_string
    clc
    ret
.mismatch:
    stc
    ret

udp_checksum:
%ifdef CF_NATIVE_SOCKETS
    mov di, rx_packet
udp_packet_checksum:
%endif
    push cx
    xchg cl, ch
    mov ax, 0x1100
    add ax, cx
    adc ax, 0
%ifdef CF_NATIVE_SOCKETS
    lea si, [di+IP+12]
%else
    mov si, rx_packet+IP+12
%endif
    mov cx, 8
    call checksum
    pop cx
%ifdef CF_NATIVE_SOCKETS
    lea si, [di+UDP]
%else
    mov si, rx_packet+UDP
%endif
    jmp checksum

tftp_poll:
    cmp byte [tftp_active], 0
    je .done
    cmp byte [tftp_tries], 0
    je .send
    mov ax, [ticks]
    sub ax, [tftp_sent_tick]
    cmp ax, 100
    jb .done
    cmp byte [tftp_tries], 6
    jb .send
    mov byte [tftp_active], 0
    ret
.send:
    mov si, tftp_peer_mac
    call ethernet_reply
    mov cx, IMAGE_BYTES
    sub cx, [tftp_offset]
    cmp cx, TFTP_BLOCK
    jbe .size
    mov cx, TFTP_BLOCK
.size:
    mov [tftp_last_size], cx
    add cx, 12
    mov si, tftp_peer_ip
    call make_icmp_header
    mov byte [tx_packet+IP+9], 17
    mov ax, TFTP_WIRE
    stosw
    mov ax, [tftp_peer_port]
    stosw
    mov ax, cx
    xchg al, ah
    stosw
    xor ax, ax                 ; IPv4 UDP checksum is optional
    stosw
    mov ax, 0x0300
    stosw
    mov ax, [tftp_number]
    xchg al, ah
    stosw
    mov cx, [tftp_last_size]
    mov si, [tftp_offset]
    jcxz .transmit
.data:
    call kernel_image_byte
    stosb
    inc si
    loop .data
.transmit:
    call send_udp
    jc .done
    inc byte [tftp_tries]
    mov ax, [ticks]
    mov [tftp_sent_tick], ax
.done:
    ret

; DI is the first byte beyond the completed datagram.
send_udp:
    push di
    mov si, tx_packet+IP
    mov cx, 20
    xor ax, ax
    call checksum
    not ax
    mov [tx_packet+IP+10], ax
    pop cx
    sub cx, tx_packet
    jmp nic_send

tftp_fullname db "/pub/286BSD.COM",0
tftp_octet db "octet",0

%macro tftp_bss 0
tftp_active resb 1
tftp_tries resb 1
tftp_peer_mac resb 6
tftp_peer_ip resd 1
tftp_peer_port resw 1
tftp_number resw 1
tftp_offset resw 1
tftp_last_size resw 1
tftp_sent_tick resw 1
%endmacro
%endif
