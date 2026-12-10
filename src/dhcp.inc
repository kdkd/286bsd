; DHCP for ISA Ethernet. The current address stays in effect during
; discovery until the selected server acknowledges the request.
%assign DHCP_PAYLOAD UDP+8
%assign DHCP_SERVER_WIRE 67 << 8
%define DHCP_BYTES 300
%define DHCP_OPTIONS 240
%define DHCP_DISCOVER 1
%define DHCP_REQUEST 2
%define DHCP_BOUND 3
%define DHCP_FAILED 4

%ifdef NO_NIC
proc_dhcp:
    jmp syscall.invalid
dhcp_poll:
    ret

%macro dhcp_bss 0
dhcp_status resb 1
dhcp_ip resd 1
%endmacro
%else
proc_dhcp:
    test bx, bx
    jnz syscall.invalid
    cmp byte [nic_present], 0
    je syscall.invalid
    cmp word [bp+F_CX], 0
    jne .poll
%ifdef CF_DHCP_LEASE
    cmp byte [dhcp_lease_state], LEASE_LOST
    je .manual_recovery
    cmp byte [dhcp_lease_state], 0
    jne proc_ifconfig.ne_only
%endif
%ifdef CF_NATIVE_SOCKETS
    xor cx, cx
%endif
    call network_idle
    jne syscall.invalid
    call dhcp_start_exchange
    jmp .pending
%ifdef CF_DHCP_LEASE
.manual_recovery:
    mov byte [dhcp_lease_state], 0
    call dhcp_start_exchange
    jmp .pending
%endif
.poll:
    mov al, [dhcp_status]
    cmp al, DHCP_BOUND
    je .bound
    cmp al, DHCP_FAILED
    jne .pending
    mov byte [dhcp_status], 0
    mov ax, -3
    jmp sys_return
.bound:
    mov byte [dhcp_status], 0
    jmp proc_ifconfig.ne_only
.pending:
    mov ax, -2
    jmp sys_return

dhcp_start_exchange:
    call dhcp_new_id
    mov [dhcp_start], ax
    mov word [dhcp_retry], 0
    mov byte [dhcp_status], DHCP_DISCOVER
    ret

dhcp_new_id:
    mov ax, [ticks]
    add [dhcp_id], ax
    inc word [dhcp_id+2]
    ret

dhcp_poll:
%ifdef CF_DHCP_LEASE
    call dhcp_lease_poll
%endif
    mov al, [dhcp_status]
    test al, al
    jz .done
    cmp al, DHCP_REQUEST
    ja .done
    mov ax, [ticks]
    sub ax, [dhcp_start]
    cmp ax, 600
    jae dhcp_timeout
    cmp ax, [dhcp_retry]
    jb .done
    add ax, 100
    mov [dhcp_retry], ax
    mov si, arp_broadcast
    call ethernet_reply
    mov si, arp_broadcast
    jmp dhcp_transmit
.done:
    ret

dhcp_transmit:
    mov cx, DHCP_BYTES+8
    call make_icmp_header
    mov byte [tx_packet+IP+9], 17
    mov ax, DHCP_WIRE
    stosw
    mov ax, DHCP_SERVER_WIRE
    stosw
    mov ax, (((DHCP_BYTES+8) & 255) << 8) | ((DHCP_BYTES+8) >> 8)
    stosw
    xor ax, ax
    stosw
    mov cx, DHCP_BYTES/2
    rep stosw
    mov word [tx_packet+DHCP_PAYLOAD], 0x0101
    mov byte [tx_packet+DHCP_PAYLOAD+2], 6
    mov ax, [dhcp_id]
    mov [tx_packet+DHCP_PAYLOAD+4], ax
    mov ax, [dhcp_id+2]
    mov [tx_packet+DHCP_PAYLOAD+6], ax
%ifdef CF_DHCP_LEASE
    cmp byte [dhcp_lease_state], LEASE_RENEW
    jb .discover
    cmp byte [dhcp_lease_state], LEASE_REBIND
    ja .discover
    mov ax, [local_ip]
    mov [tx_packet+DHCP_PAYLOAD+12], ax
    mov ax, [local_ip+2]
    mov [tx_packet+DHCP_PAYLOAD+14], ax
    jmp .client
.discover:
%endif
    mov word [tx_packet+IP+12], 0
    mov word [tx_packet+IP+14], 0
    mov byte [tx_packet+DHCP_PAYLOAD+10], 0x80
.client:
    mov si, mac
    mov di, tx_packet+DHCP_PAYLOAD+28
    movsw
    movsw
    movsw
    mov di, tx_packet+DHCP_PAYLOAD+236
    mov ax, 0x8263
    stosw
    mov ax, 0x6353
    stosw
    mov ax, 0x0135
    stosw
%ifdef CF_DHCP_LEASE
    cmp byte [dhcp_lease_state], LEASE_RENEW
    jb .initial_kind
    cmp byte [dhcp_lease_state], LEASE_REBIND
    ja .initial_kind
    mov al, 3
    stosb
    jmp .options
.initial_kind:
%endif
    mov al, 1
    cmp byte [dhcp_status], DHCP_DISCOVER
    je .kind
    mov al, 3
.kind:
    stosb
    cmp al, 3
    jne .options
    mov ax, 0x0432
    stosw
    mov si, dhcp_ip
    movsw
    movsw
    mov ax, 0x0436
    stosw
    mov si, dhcp_server
    movsw
    movsw
.options:
    mov si, dhcp_parameter_list
    mov cx, 6
    rep movsb
    mov di, tx_packet+DHCP_PAYLOAD+DHCP_BYTES
    jmp send_udp
dhcp_timeout:
    mov byte [dhcp_status], DHCP_FAILED
%ifdef CF_DHCP_LEASE
    mov ax, [uptime_seconds]
    add ax, 5
    mov [dhcp_lease_second], ax
%endif
    ret

dhcp_parameter_list db 55,3,1,3,6,255

; The option parser is bounded by the UDP datagram and uses only the first
; router and resolver. This interface accepts a /24 mask.
dhcp_input:
    mov al, [dhcp_status]
    test al, al
%ifdef CF_DHCP_LEASE
    jnz .initial
    cmp byte [dhcp_lease_state], LEASE_RENEW
    jb .done
    cmp byte [dhcp_lease_state], LEASE_REBIND
    ja .done
    jmp .validate
.initial:
%else
    jz .done
%endif
    cmp al, DHCP_REQUEST
    ja .done
.validate:
    cmp word [rx_packet+UDP], DHCP_SERVER_WIRE
    jne .done
    cmp cx, 8+DHCP_OPTIONS+1
    jb .done
    cmp word [rx_packet+DHCP_PAYLOAD], 0x0102
    jne .done
    cmp byte [rx_packet+DHCP_PAYLOAD+2], 6
    jne .done
    mov ax, [rx_packet+DHCP_PAYLOAD+4]
    cmp ax, [dhcp_id]
    jne .done
    mov ax, [rx_packet+DHCP_PAYLOAD+6]
    cmp ax, [dhcp_id+2]
    jne .done
    cmp word [rx_packet+DHCP_PAYLOAD+236], 0x8263
    jne .done
    cmp word [rx_packet+DHCP_PAYLOAD+238], 0x6353
    jne .done
    mov bx, rx_packet+UDP
    add bx, cx
    mov si, mac
    mov di, rx_packet+DHCP_PAYLOAD+28
    mov cx, 3
    repe cmpsw
    jne .done
    xor ax, ax
    mov di, dhcp_msg
    mov cx, (dhcp_reply_end-dhcp_msg)/2
    rep stosw
%ifdef CF_NETMASK
    mov si, dhcp_default_mask
    cmp byte [dhcp_status], DHCP_REQUEST
    jne .live_mask
    mov si, dhcp_pending_mask
    jmp .copy_mask
.live_mask:
    cmp byte [dhcp_status], 0
    jne .copy_mask
    mov si, local_mask
.copy_mask:
    mov di, dhcp_reply_mask
    movsw
    movsw
%endif
    mov si, rx_packet+DHCP_PAYLOAD+DHCP_OPTIONS
.option:
    cmp si, bx
    jae .done
    lodsb
    test al, al
    jz .option
    cmp al, 255
    je .response
    cmp si, bx
    jae .done
    mov dl, al
    xor cx, cx
    lodsb
    mov cl, al
    mov di, si
    add di, cx
    cmp di, bx
    ja .done
    cmp dl, 53
    jne .address_option
    cmp cx, 1
    jne .done
    mov al, [si]
    mov [dhcp_msg], al
    jmp .advance
.address_option:
%ifdef CF_NETMASK
    cmp dl, 1
    je .mask
%endif
    cmp cx, 4
    jb .advance
%ifndef CF_NETMASK
    cmp dl, 1
    jne .router
    cmp word [si], -1
    jne .done
    cmp word [si+2], 0x00ff
    jne .done
    jmp .advance
%endif
.router:
    cmp dl, 3
    jne .dns
    mov dx, dhcp_router
    jmp .store
.dns:
    cmp dl, 6
    jne .server
    mov dx, dhcp_resolver
    jmp .store
.server:
    cmp dl, 54
%ifdef CF_DHCP_LEASE
    jne .lease_option
%else
    jne .advance
%endif
    mov dx, dhcp_reply_server
.store:
    push bx
    mov bx, dx
    mov ax, [si]
    mov [bx], ax
    mov ax, [si+2]
    mov [bx+2], ax
    pop bx
    jmp .advance
%ifdef CF_NETMASK
.mask:
    cmp cx, 4
    jne .done
    mov ax, [si]
    mov dx, [si+2]
    call ipv4_mask_prefix
    jc .done
    mov [dhcp_reply_mask], ax
    mov [dhcp_reply_mask+2], dx
    jmp .advance
%endif
%ifdef CF_DHCP_LEASE
.lease_option:
    mov dx, dhcp_offer_lease
    cmp byte [si-2], 51
    je .store_time
    mov dx, dhcp_offer_renew
    cmp byte [si-2], 58
    je .store_time
    mov dx, dhcp_offer_rebind
    cmp byte [si-2], 59
    jne .advance
.store_time:
    cmp cx, 4
    jne .done
    push bx
    mov bx, dx
    mov ax, [si+2]
    xchg al, ah
    mov [bx], ax
    mov ax, [si]
    xchg al, ah
    mov [bx+2], ax
    pop bx
%endif
.advance:
    mov si, di
    jmp .option
.response:
    mov ax, [dhcp_reply_server]
    mov dx, [dhcp_reply_server+2]
    mov cx, ax
    or cx, dx
    jz .done
    cmp byte [dhcp_status], DHCP_DISCOVER
    jne .request
    cmp byte [dhcp_msg], 2
    jne .done
    mov [dhcp_server], ax
    mov [dhcp_server+2], dx
    mov ax, [rx_packet+DHCP_PAYLOAD+16]
    mov dx, [rx_packet+DHCP_PAYLOAD+18]
%ifdef CF_NETMASK
    mov si, dhcp_reply_mask
    call ipv4_valid_host
    jc .done
    mov di, dhcp_pending_mask
    movsw
    movsw
%else
    cmp al, 0
    je .done
    cmp al, 127
    je .done
    cmp al, 224
    jae .done
    cmp dh, 0
    je .done
    cmp dh, 255
    je .done
%endif
    mov [dhcp_ip], ax
    mov [dhcp_ip+2], dx
    mov byte [dhcp_status], DHCP_REQUEST
    mov word [dhcp_retry], 0
    ret
.request:
%ifdef CF_DHCP_LEASE
    cmp byte [dhcp_status], 0
    je .renewal
%endif
    cmp ax, [dhcp_server]
    jne .done
    cmp dx, [dhcp_server+2]
    jne .done
    cmp byte [dhcp_msg], 6
    je dhcp_timeout
    cmp byte [dhcp_msg], 5
    jne .done
    mov ax, [dhcp_ip]
    cmp ax, [rx_packet+DHCP_PAYLOAD+16]
    jne .done
    mov dx, [dhcp_ip+2]
    cmp dx, [rx_packet+DHCP_PAYLOAD+18]
    jne .done
.configure:
%ifdef CF_NETMASK
    mov si, dhcp_reply_mask
    call ipv4_valid_host
    jc .done
    push ax
    push dx
    mov ax, [si]
    mov dx, [si+2]
    call ipv4_mask_prefix
    mov [local_mask], ax
    mov [local_mask+2], dx
    mov [local_prefix], cl
    pop dx
    pop ax
%endif
    mov [local_ip], ax
    mov [local_ip+2], dx
%ifdef CF_NETMASK
    mov ax, [dhcp_router]
    mov dx, [dhcp_router+2]
    call ipv4_gateway_ok
    jnc .router_ready
%else
    cmp ax, [dhcp_router]
    jne .no_router
    cmp dl, [dhcp_router+2]
    je .router_ready
%endif
.no_router:
    mov word [dhcp_router], 0
    mov word [dhcp_router+2], 0
.router_ready:
    mov si, dhcp_router
    mov di, gateway_ip
    movsw
    movsw
    mov si, dhcp_resolver
    mov di, resolver_ip
    movsw
    movsw
    mov byte [arp_cached], 0
%ifdef CF_DHCP_LEASE
    call dhcp_lease_accept
    cmp byte [dhcp_status], 0
    je .done
%endif
    mov byte [dhcp_status], DHCP_BOUND
.done:
    ret

%ifdef CF_DHCP_LEASE
.renewal:
    cmp byte [dhcp_lease_state], LEASE_REBIND
    je .renewal_reply
    cmp ax, [dhcp_server]
    jne .done
    cmp dx, [dhcp_server+2]
    jne .done
.renewal_reply:
    cmp byte [dhcp_msg], 6
    je dhcp_lease_lost
    cmp byte [dhcp_msg], 5
    jne .done
    mov cx, [dhcp_offer_lease]
    or cx, [dhcp_offer_lease+2]
    jz .done
    mov cx, [local_ip]
    cmp cx, [rx_packet+DHCP_PAYLOAD+16]
    jne .done
    mov cx, [local_ip+2]
    cmp cx, [rx_packet+DHCP_PAYLOAD+18]
    jne .done
    mov [dhcp_server], ax
    mov [dhcp_server+2], dx
    call dhcp_keep_routes
    mov ax, [local_ip]
    mov dx, [local_ip+2]
    jmp .configure

%endif

%ifdef CF_NETMASK
dhcp_default_mask db 255,255,255,0
%endif

%macro dhcp_bss 0
dhcp_status resb 1
dhcp_start resw 1
dhcp_retry resw 1
dhcp_id resd 1
dhcp_ip resd 1
dhcp_server resd 1
dhcp_msg resw 1
dhcp_router resd 1
dhcp_resolver resd 1
dhcp_reply_server resd 1
%ifdef CF_NETMASK
dhcp_reply_mask resd 1
%endif
%ifdef CF_DHCP_LEASE
dhcp_offer_lease resd 1
dhcp_offer_renew resd 1
dhcp_offer_rebind resd 1
%endif
dhcp_reply_end:
%ifdef CF_NETMASK
dhcp_pending_mask resd 1
%endif
%ifdef CF_DHCP_LEASE
    dhcp_lease_bss
%endif
%endmacro
%endif
