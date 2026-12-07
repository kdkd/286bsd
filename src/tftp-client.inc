; Receive TFTP data into an isolated shell scratch buffer.
%define TFTPC_REQUEST 1
%define TFTPC_ACK 2
%define TFTPC_READY 3
%define TFTPC_FAILED 4
%define TFTPC_LINGER 5
%define TFTPC_NEXT 6
%define TFTPC_DRAIN 7

%ifdef NO_NIC
proc_tftp_get:
    jmp syscall.invalid
tftpc_poll:
tftpc_input:
    ret
%else
proc_tftp_get:
    cmp bx, 2*TTY_COUNT
    jae syscall.invalid
    cmp byte [nic_present], 0
    je syscall.invalid
    mov cx, [bp+F_CX]
    test cx, cx
    jz .status
    cmp byte [tftpc_state], 0
    je .start
    cmp byte [tftpc_state], TFTPC_LINGER
    jne .busy
.start:
    cmp byte [dhcp_status], 0
    jne .busy
    cmp cx, TFTPC_META+2
    jb syscall.invalid
    cmp cx, TFTPC_META+FILE_NAME
    ja syscall.invalid
    mov si, [bp+F_DX]
    mov ax, si
    add ax, cx
    jc syscall.invalid
    cmp ax, USER_BYTES
    ja syscall.invalid
    mov byte [tftpc_state], 0
    mov ax, [user_alias+bx]
    push ds
    mov ds, ax
    mov di, tftpc_server
    movsw
    movsw
    movsw
    sub cx, TFTPC_META
    mov ax, STACK_SEG
    mov es, ax
    mov di, TFTPC_NAME_OFFSET
    rep movsb
    pop ds
    cmp byte [ss:di-1], 0
    jne syscall.invalid
    cmp word [tftpc_destination], USER_BYTES-FILE_CAPACITY
    ja syscall.invalid
    sub di, TFTPC_NAME_OFFSET
    mov [tftpc_length], di
    mov ax, [tftpc_server]
    mov dx, [tftpc_server+2]
    cmp al, 0
    je syscall.invalid
    cmp al, 127
    je syscall.invalid
    cmp al, 224
    jae syscall.invalid
%ifdef CF_NETMASK
    call ipv4_next_hop
    jc syscall.invalid
%else
    cmp ax, [local_ip]
    jne .gateway
    cmp dl, [local_ip+2]
    je .hop
.gateway:
    mov ax, [gateway_ip]
    mov dx, [gateway_ip+2]
    test ax, ax
    jz syscall.invalid
.hop:
    cmp dh, 0
    je syscall.invalid
    cmp dh, 255
    je syscall.invalid
%endif
    mov [tftpc_hop], ax
    mov [tftpc_hop+2], dx
    mov [tftpc_owner], bx
%ifdef CF_SPLIT_SHELL
    mov byte [tftpc_stream], 0
    mov word [tftpc_block], 0
    cmp word [bp+F_BX], 1
    jne .port
    inc byte [tftpc_stream]
.port:
%endif
    mov ax, [tftpc_next_port]
    inc word [tftpc_next_port]
    and ax, 1023
    add ax, 55000
    xchg al, ah
    mov [tftpc_port], ax
    mov ax, [ticks]
    mov [tftpc_started], ax
    mov word [tftpc_retry], 0
    mov byte [tftpc_state], TFTPC_REQUEST
.waiting:
    mov ax, -2
    jmp sys_return
.status:
    cmp bx, [tftpc_owner]
    jne syscall.invalid
%ifdef CF_SPLIT_SHELL
    cmp word [bp+F_BX], 2
    jne .pending
    mov byte [tftpc_state], 0
    jmp vfs_empty
.pending:
%endif
    cmp byte [tftpc_state], TFTPC_READY
    je .ready
    cmp byte [tftpc_state], TFTPC_FAILED
    je .failed
    cmp byte [tftpc_state], TFTPC_REQUEST
    je .waiting
    cmp byte [tftpc_state], TFTPC_ACK
    je .waiting
%ifdef CF_SPLIT_SHELL
    cmp byte [tftpc_state], TFTPC_NEXT
    je .waiting
    cmp byte [tftpc_state], TFTPC_DRAIN
    jne syscall.invalid
    mov byte [tftpc_state], TFTPC_ACK
    jmp .waiting
%else
    jmp syscall.invalid
%endif
.failed:
    mov byte [tftpc_state], 0
    mov ax, -3
    jmp sys_return
.ready:
%ifdef CF_SPLIT_SHELL
    cmp byte [tftpc_stream], 0
    je .final
    cmp word [tftpc_size], TFTP_BLOCK
    jne .final
    mov byte [tftpc_state], TFTPC_DRAIN
    mov ax, [tftpc_size]
    jmp sys_return
.final:
%endif
    mov byte [tftpc_state], TFTPC_LINGER
    mov ax, [tftpc_size]
    jmp sys_return
.busy:
    mov ax, -4
    jmp sys_return

tftpc_poll:
    mov al, [tftpc_state]
    cmp al, TFTPC_LINGER
    je .linger
    cmp al, TFTPC_REQUEST
    je .timeout
%ifdef CF_SPLIT_SHELL
    cmp al, TFTPC_NEXT
    je .timeout
%endif
    cmp al, TFTPC_ACK
    jne .done
.timeout:
    mov ax, [ticks]
    sub ax, [tftpc_started]
    cmp ax, 500
    jae .failed
%ifdef CF_SPLIT_SHELL
    cmp byte [tftpc_state], TFTPC_NEXT
    je .done
%endif
    cmp byte [tftpc_state], TFTPC_ACK
    je .ack
    cmp ax, [tftpc_retry]
    jb .done
    add ax, 75
    mov [tftpc_retry], ax
    cmp byte [arp_cached], 0
    je .arp
    mov ax, [arp_cached_ip]
    cmp ax, [tftpc_hop]
    jne .arp
    mov ax, [arp_cached_ip+2]
    cmp ax, [tftpc_hop+2]
    jne .arp
    mov si, arp_cached_mac
    call ethernet_reply
    mov cx, [tftpc_length]
    add cx, 8+2+6
    mov si, tftpc_server
    call make_icmp_header
    mov dx, 69 << 8
    call tftpc_udp_header
    mov ax, 0x0100
    stosw
    mov si, TFTPC_NAME_OFFSET
    mov cx, [tftpc_length]
    ss rep movsb
    mov si, tftp_octet
    mov cx, 6
    rep movsb
    jmp send_udp
.arp:
    mov si, tftpc_hop
    jmp arp_request
.ack:
    call tftpc_send_ack
    jc .done
    mov byte [tftpc_state], TFTPC_READY
%ifdef CF_SPLIT_SHELL
    cmp byte [tftpc_stream], 0
    je .acked
    cmp word [tftpc_size], TFTP_BLOCK
    jne .acked
    mov byte [tftpc_state], TFTPC_NEXT
.acked:
%endif
    mov ax, [ticks]
    mov [tftpc_started], ax
    ret
.linger:
    mov ax, [ticks]
    sub ax, [tftpc_started]
    cmp ax, 200
    jb .done
    mov byte [tftpc_state], 0
.done:
    ret
.failed:
    mov byte [tftpc_state], TFTPC_FAILED
    ret

tftpc_input:
    cmp byte [tftpc_state], 0
    je .done
    cmp byte [tftpc_state], TFTPC_FAILED
    je .done
    mov ax, [rx_packet+IP+12]
    cmp ax, [tftpc_server]
    jne .done
    mov ax, [rx_packet+IP+14]
    cmp ax, [tftpc_server+2]
    jne .done
    cmp word [rx_packet+UDP], 0
    je .done
    cmp byte [tftpc_state], TFTPC_REQUEST
%ifdef CF_SPLIT_SHELL
    je .first
    cmp byte [tftpc_state], TFTPC_NEXT
    jne .duplicate
    mov ax, [rx_packet+UDP]
    cmp ax, [tftpc_peer_port]
    jne .done
    cmp word [rx_packet+TFTP], 0x0500
    je .failed
    cmp word [rx_packet+TFTP], 0x0300
    jne .done
    mov ax, [rx_packet+TFTP+2]
    xchg al, ah
    cmp ax, [tftpc_block]
    je .duplicate
    dec ax
    cmp ax, [tftpc_block]
    jne .done
    jmp .accept
.first:
%else
    jne .duplicate
%endif
    cmp word [rx_packet+TFTP], 0x0500
    je .failed
    cmp word [rx_packet+TFTP], 0x0300
    jne .done
    cmp word [rx_packet+TFTP+2], 0x0100
    jne .done
.accept:
    sub cx, 12
%ifdef CF_SPLIT_SHELL
    cmp byte [tftpc_stream], 0
    je .small
    cmp cx, TFTP_BLOCK
    ja .failed
    jmp .data
.small:
%endif
    cmp cx, FILE_CAPACITY
    ja .failed
.data:
    mov [tftpc_size], cx
    mov ax, [rx_packet+UDP]
    mov [tftpc_peer_port], ax
    push cx
    mov si, rx_packet+6
    mov di, tftpc_peer_mac
    mov cx, 3
    rep movsw
    pop cx
    mov bx, [tftpc_owner]
    push es
    mov es, [user_alias+bx]
    mov di, [tftpc_destination]
    mov si, rx_packet+TFTP+4
    rep movsb
    pop es
    mov byte [tftpc_state], TFTPC_ACK
%ifdef CF_SPLIT_SHELL
    inc word [tftpc_block]
    cmp byte [tftpc_stream], 0
    je .done
    cmp word [tftpc_size], TFTP_BLOCK
    jne .done
    ; Hold the full block until the shell has written it to its output.
    mov byte [tftpc_state], TFTPC_READY
%endif
    ret
.duplicate:
    cmp word [rx_packet+TFTP], 0x0300
    jne .done
%ifdef CF_SPLIT_SHELL
    mov ax, [rx_packet+TFTP+2]
    xchg al, ah
    cmp ax, [tftpc_block]
%else
    cmp word [rx_packet+TFTP+2], 0x0100
%endif
    jne .done
    mov ax, [rx_packet+UDP]
    cmp ax, [tftpc_peer_port]
%ifdef CF_SPLIT_SHELL
    jne .done
    cmp word [tftpc_size], TFTP_BLOCK
    jne .duplicate_ack
    cmp byte [tftpc_state], TFTPC_READY
    je .done
    cmp byte [tftpc_state], TFTPC_DRAIN
    je .done
.duplicate_ack:
    jmp tftpc_send_ack
%else
    je tftpc_send_ack
%endif
.done:
    ret
.failed:
    mov byte [tftpc_state], TFTPC_FAILED
    ret

tftpc_send_ack:
    mov si, tftpc_peer_mac
    call ethernet_reply
    mov si, tftpc_server
    mov cx, 12
    call make_icmp_header
    mov dx, [tftpc_peer_port]
    call tftpc_udp_header
    mov ax, 0x0400
    stosw
%ifdef CF_SPLIT_SHELL
    mov ax, [tftpc_block]
    xchg al, ah
%else
    mov ax, 0x0100
%endif
    stosw
    jmp send_udp

tftpc_udp_header:
    mov byte [tx_packet+IP+9], 17
    mov ax, [tftpc_port]
    stosw
    mov ax, dx
    stosw
    mov ax, cx
    xchg al, ah
    stosw
    xor ax, ax
    stosw
    ret
%endif

%macro tftpc_bss 0
tftpc_state resb 1
tftpc_owner resw 1
%ifndef NO_NIC
tftpc_port resw 1
tftpc_next_port resw 1
tftpc_started resw 1
tftpc_retry resw 1
tftpc_hop resd 1
tftpc_length resw 1
tftpc_size resw 1
tftpc_peer_port resw 1
tftpc_peer_mac resb 6
tftpc_server resd 1
tftpc_destination resw 1
%ifdef CF_SPLIT_SHELL
tftpc_block resw 1
tftpc_stream resb 1
%endif
%endif
%endmacro
