%define ICMP 34
%define ICMP_BYTES 16
%define PING_ARP 1
%define PING_SEND 2
%define PING_WAIT 3
%define PING_OK 4
%define PING_EXPIRED 5
%define PING_HOP 6
%define PING_REJECT 7

arp_remember:
    pusha
    mov si, rx_packet+22
    mov di, arp_cached_mac
    mov cx, 5
    rep movsw
    mov byte [arp_cached], 1
    popa
    ret

icmp_arp_reply:
    mov si, mac
    mov di, rx_packet+32
    mov cx, 3
    repe cmpsw
    jne .done
    call arp_remember
    cmp byte [ping_state], PING_ARP
    jne .done
    call arp_matches_ping
    jne .done
    mov byte [ping_state], PING_SEND
.done:
    ret

arp_matches_ping:
    mov ax, [arp_cached_ip]
    cmp ax, [ping_next_hop]
    jne .done
    mov ax, [arp_cached_ip+2]
    cmp ax, [ping_next_hop+2]
.done:
    ret

icmp_input:
    mov cx, [segment_length]
    cmp cx, 8
    jb .done
    cmp cx, 256
    ja .done
    mov si, rx_packet+ICMP
    xor ax, ax
    call checksum
    cmp ax, 0xffff
    jne .done
    cmp word [rx_packet+ICMP], 8         ; type 8, code 0
    je icmp_echo_reply
%ifdef CF_NATIVE_SOCKETS
    cmp word [rx_packet+ICMP], 11        ; TTL exceeded in transit
    je icmp_trace_reply
    cmp byte [rx_packet+ICMP], 3         ; destination unreachable
    je icmp_trace_reply
%endif
    cmp word [rx_packet+ICMP], 0
    jne .done
    cmp byte [ping_state], PING_WAIT
    jne .done
    mov ax, [rx_packet+IP+12]
    cmp ax, [ping_target]
    jne .done
    mov ax, [rx_packet+IP+14]
    cmp ax, [ping_target+2]
    jne .done
    mov ax, [ping_ident]
    cmp ax, [rx_packet+ICMP+4]
    jne .done
    mov ax, [ping_sequence]
    cmp word [rx_packet+ICMP+6], ax
    jne .done
    mov ax, [ticks]
    sub ax, [ping_sent]
    mov [ping_elapsed], ax
    mov byte [ping_state], PING_OK
.done:
    ret

%ifdef CF_NATIVE_SOCKETS
; Routers quote the original IPv4 header and ICMP echo identifier.
icmp_trace_reply:
    cmp byte [ping_state], PING_WAIT
    jne .done
    cmp byte [ping_trace], 0
    je .done
    cmp word [segment_length], 36
    jb .done
    mov si, rx_packet+ICMP+8
    cmp byte [si], 0x45
    jne .done
    cmp byte [si+9], 1
    jne .done
    mov ax, [local_ip]
    cmp [si+12], ax
    jne .done
    mov ax, [local_ip+2]
    cmp [si+14], ax
    jne .done
    mov ax, [ping_target]
    cmp [si+16], ax
    jne .done
    mov ax, [ping_target+2]
    cmp [si+18], ax
    jne .done
    cmp word [si+20], 8
    jne .done
    mov ax, [ping_ident]
    cmp [si+24], ax
    jne .done
    mov ax, [ping_sequence]
    cmp [si+26], ax
    jne .done
    mov ax, [rx_packet+IP+12]
    mov [ping_router], ax
    mov ax, [rx_packet+IP+14]
    mov [ping_router+2], ax
    mov ax, [ticks]
    sub ax, [ping_sent]
    mov [ping_elapsed], ax
    mov al, PING_HOP
    cmp byte [rx_packet+ICMP], 3
    jne .report
    mov al, PING_REJECT
.report:
    mov [ping_state], al
.done:
    ret
%endif

icmp_echo_reply:
    mov si, rx_packet+6
    call ethernet_reply
    mov si, rx_packet+IP+12
    mov cx, [segment_length]
    call make_icmp_header
    mov si, rx_packet+ICMP
    mov cx, [segment_length]
    rep movsb
    mov byte [tx_packet+ICMP], 0
    mov cx, [segment_length]
    jmp send_icmp

; SI destination IPv4, CX ICMP body size. DI set by ethernet_reply.
make_icmp_header:
    push si
    mov ax, 0x0008
    stosw
    mov ax, 0x0045
    stosw
    mov ax, cx
    add ax, 20
    xchg al, ah
    stosw
    xor ax, ax
    stosw
    stosw
    mov ax, 0x0140
    stosw
    xor ax, ax
    stosw
    mov si, local_ip
    movsw
    movsw
    pop si
    movsw
    movsw
    ret

send_icmp:
    push cx
    mov si, tx_packet+IP
    mov cx, 20
    xor ax, ax
    call checksum
    not ax
    mov [tx_packet+IP+10], ax
    pop cx
    push cx
    mov word [tx_packet+ICMP+2], 0
    mov si, tx_packet+ICMP
    xor ax, ax
    call checksum
    not ax
    mov [tx_packet+ICMP+2], ax
    pop cx
    add cx, ICMP
    jmp nic_send

icmp_poll:
    cmp byte [ping_state], PING_ARP
    jb .done
    cmp byte [ping_state], PING_WAIT
    ja .done
    mov ax, [ticks]
    sub ax, [ping_started]
    cmp ax, 200
    jae .timeout
    cmp byte [ping_state], PING_ARP
    je .arp
    cmp byte [ping_state], PING_SEND
    je .send
.done:
    ret
.timeout:
    mov byte [ping_state], PING_EXPIRED
    ret
.arp:
    cmp ax, [ping_arp_at]
    jb .done
    add word [ping_arp_at], 50
    mov si, ping_next_hop
    jmp arp_request
.send:
    call arp_matches_ping
    jne .again
    mov si, arp_cached_mac
    call ethernet_reply
    mov si, ping_target
    mov cx, ICMP_BYTES
    call make_icmp_header
%ifdef CF_NATIVE_SOCKETS
    mov al, [ping_ttl]
    mov [tx_packet+IP+8], al
%endif
    mov ax, 8
    stosw
    xor ax, ax
    stosw
    mov ax, [ping_ident]
    stosw
    mov ax, [ping_sequence]
    stosw
    mov si, ping_payload
    mov cx, 4
    rep movsw
    mov cx, ICMP_BYTES
    call send_icmp
    jc .done
    mov ax, [ticks]
    mov [ping_sent], ax
    mov byte [ping_state], PING_WAIT
    ret
.again:
    mov byte [ping_state], PING_ARP
    ret

; SI points to the on-link IPv4 address to resolve.
arp_request:
    push si
    mov si, arp_broadcast
    call ethernet_reply
    mov ax, 0x0608
    stosw
    mov ax, 0x0100
    stosw
    mov ax, 0x0008
    stosw
    mov ax, 0x0406
    stosw
    mov ax, 0x0100
    stosw
    mov si, mac
    mov cx, 5
    rep movsw
    xor ax, ax
    stosw
    stosw
    stosw
    pop si
    movsw
    movsw
    mov cx, 42
    jmp nic_send

proc_ping:
    cmp word [bp+F_CX], 4
    je .cancel
    cmp word [bp+F_CX], 1
    jne .start
    cmp bx, [ping_owner]
    jne syscall.invalid
    cmp byte [ping_state], PING_OK
    je .success
%ifdef CF_NATIVE_SOCKETS
    xor ax, ax
    cmp byte [ping_state], PING_HOP
    je .router
    inc ax
    cmp byte [ping_state], PING_REJECT
    je .router
%endif
    cmp byte [ping_state], PING_EXPIRED
    je .expired
    mov ax, -2
    jmp sys_return
.success:
%ifdef CF_NATIVE_SOCKETS
    mov word [bp+F_CX], 0
.elapsed:
%endif
    mov ax, [ping_elapsed]
    mov byte [ping_state], 0
    jmp sys_return
%ifdef CF_NATIVE_SOCKETS
.router:
    inc ax
    mov [bp+F_CX], ax
    mov ax, [ping_router]
    mov [bp+F_BX], ax
    mov ax, [ping_router+2]
    mov [bp+F_DX], ax
    jmp .elapsed
%endif
.expired:
    mov byte [ping_state], 0
    mov ax, -3
    jmp sys_return
.cancel:
    cmp bx, [ping_owner]
    jne syscall.invalid
    mov byte [ping_state], 0
    xor ax, ax
    jmp sys_return
.start:
    mov ax, [bp+F_BX]
    mov dx, [bp+F_DX]
%ifdef CF_NATIVE_SOCKETS
    cmp word [bp+F_CX], PING_OP_TRACE
    jne .normal
    mov cx, [bp+F_DI]
    dec cx
    cmp cx, 63
    ja syscall.invalid
    jmp .loopback_check
.normal:
%endif
    cmp word [bp+F_CX], 0
    je .loopback_check
    cmp word [bp+F_CX], 2
    je .gateway
    cmp word [bp+F_CX], 3
    jne syscall.invalid
    mov ax, [local_ip]
    mov dx, [local_ip+2]
    jmp .ether
.gateway:
    mov ax, [gateway_ip]
    mov dx, [gateway_ip+2]
    jmp .ether
.loopback_check:
    cmp ax, 0x007f
    jne .ether
    cmp dx, 0x0100
    jne syscall.invalid
    jmp .loopback
.ether:
    cmp byte [nic_present], 0
    je syscall.invalid
    cmp al, 0
    je syscall.invalid
    cmp al, 127
    je syscall.invalid
    cmp al, 224
    jae syscall.invalid
    cmp byte [ping_state], 0
    jne .busy
%ifdef CF_NETMASK
    cmp ax, [local_ip]
    jne .route
    cmp dx, [local_ip+2]
    je .loopback
.route:
    push ax
    push dx
    call ipv4_next_hop
    mov [ping_next_hop], ax
    mov [ping_next_hop+2], dx
    pop dx
    pop ax
    jc .unreachable
%else
    cmp ax, [local_ip]
    jne .off_link
    cmp dl, [local_ip+2]
    jne .off_link
    cmp dx, [local_ip+2]
    je .loopback
    cmp dh, 0
    je syscall.invalid
    cmp dh, 255
    je syscall.invalid
    mov [ping_next_hop], ax
    mov [ping_next_hop+2], dx
    jmp .begin
.off_link:
    mov cx, [gateway_ip]
    jcxz .unreachable
    mov [ping_next_hop], cx
    mov cx, [gateway_ip+2]
    mov [ping_next_hop+2], cx
%endif
.begin:
    mov [ping_owner], bx
    mov [ping_target], ax
    mov [ping_target+2], dx
%ifdef CF_NATIVE_SOCKETS
    mov byte [ping_trace], 0
    mov byte [ping_ttl], 64
    cmp word [bp+F_CX], PING_OP_TRACE
    jne .timestamp
    mov byte [ping_trace], 1
    mov al, [bp+F_DI]
    mov [ping_ttl], al
.timestamp:
%endif
    mov ax, [ticks]
    mov [ping_started], ax
    inc word [ping_ident]
    mov ax, [bp+F_SI]
    xchg al, ah
    mov [ping_sequence], ax
    mov word [ping_arp_at], 0
    mov byte [ping_state], PING_ARP
    cmp byte [arp_cached], 0
    je .started
    call arp_matches_ping
    jne .started
    mov byte [ping_state], PING_SEND
.started:
    mov ax, -2
    jmp sys_return
.loopback:
%ifdef CF_NATIVE_SOCKETS
    mov word [bp+F_CX], 0
%endif
    xor ax, ax
    jmp sys_return
.unreachable:
    jmp syscall.invalid
.busy:
    mov ax, -4
    jmp sys_return

proc_arp:
    call get_tty
    cmp byte [arp_cached], 0
    je .empty
    mov si, arp_cached_ip
    mov cx, 4
.ip:
    lodsb
    xor ah, ah
    call kdecimal
    dec cx
    jz .link
    mov al, '.'
    call tty_putchar
    jmp .ip
.link:
    mov si, arp_at
    call tty_puts
    xor di, di
.mac:
    mov al, [arp_cached_mac+di]
    push ax
    shr al, 4
    call proc_ifconfig.hex
    pop ax
    and al, 15
    call proc_ifconfig.hex
    inc di
    cmp di, 6
    je .printed
    mov al, ':'
    call tty_putchar
    jmp .mac
.printed:
    mov si, arp_interface
    call tty_puts
    jmp .done
.empty:
    mov si, arp_empty
    call tty_puts
.done:
    xor ax, ax
    jmp sys_return

arp_at db " at ",0
arp_interface db " on ne0",13,10,0
arp_empty db "ARP cache is empty",13,10,0
arp_broadcast times 6 db 255
ping_payload db "286BSD!",0

%macro icmp_bss 0
arp_cached resb 1
arp_cached_mac resb 6
arp_cached_ip resd 1
ping_state resb 1
ping_target resd 1
ping_next_hop resd 1
ping_started resw 1
ping_sent resw 1
ping_arp_at resw 1
ping_owner resw 1
ping_elapsed resw 1
ping_ident resw 1
ping_sequence resw 1
%ifdef CF_NATIVE_SOCKETS
ping_trace resb 1
ping_ttl resb 1
ping_router resd 1
%endif
%endmacro
