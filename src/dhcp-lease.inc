; Timers are unsigned seconds relative to the latest acknowledged lease.
; The tick sample itself is 16-bit and may wrap between samples.
dhcp_lease_poll:
    mov bl, [dhcp_lease_state]
    test bl, bl
    jz .done
    mov ax, [uptime_seconds]
    cmp bl, LEASE_LOST
    je .recover
    mov cx, ax
    xchg ax, [dhcp_lease_second]
    sub cx, ax
    jz .done
    add [dhcp_elapsed], cx
    adc word [dhcp_elapsed+2], 0
    mov ax, [dhcp_elapsed]
    mov dx, [dhcp_elapsed+2]
    mov si, dhcp_expiration
    call dhcp_compare_time
    jae dhcp_lease_lost
    mov si, dhcp_rebind_at
    call dhcp_compare_time
    jae .rebind
    mov si, dhcp_renew_at
    call dhcp_compare_time
    jb .done
    cmp bl, LEASE_RENEW
    je .retry
    mov byte [dhcp_lease_state], LEASE_RENEW
    call dhcp_new_id
    jmp .unicast
.rebind:
    cmp bl, LEASE_REBIND
    je .retry
    mov byte [dhcp_lease_state], LEASE_REBIND
    cmp bl, LEASE_RENEW
    je .broadcast
    call dhcp_new_id
    jmp .broadcast
.retry:
    mov si, dhcp_next_send
    call dhcp_compare_time
    jb .done
    cmp bl, LEASE_REBIND
    je .broadcast
.unicast:
    mov ax, [dhcp_server]
    mov dx, [dhcp_server+2]
    call ipv4_next_hop
    jc .done
    cmp byte [arp_cached], 0
    je .resolve
    cmp ax, [arp_cached_ip]
    jne .resolve
    cmp dx, [arp_cached_ip+2]
    jne .resolve
    mov si, arp_cached_mac
    call ethernet_reply
    mov si, dhcp_server
    call dhcp_transmit
    jc .done
    mov si, dhcp_rebind_at
    jmp .schedule
.resolve:
    mov [swap_sector], ax
    mov [swap_sector+2], dx
    mov si, swap_sector
    jmp arp_request
.broadcast:
    mov si, arp_broadcast
    call ethernet_reply
    mov si, arp_broadcast
    call dhcp_transmit
    jc .done
    mov si, dhcp_expiration
.schedule:
    ; Half the remaining time, with a minimum of one minute.
    mov ax, [si]
    mov dx, [si+2]
    sub ax, [dhcp_elapsed]
    sbb dx, [dhcp_elapsed+2]
    shr dx, 1
    rcr ax, 1
    test dx, dx
    jnz .save
    cmp ax, 60
    jae .save
    mov ax, 60
.save:
    add ax, [dhcp_elapsed]
    adc dx, [dhcp_elapsed+2]
    jnc .save_deadline
    mov ax, -1
    mov dx, ax
.save_deadline:
    mov [dhcp_next_send], ax
    mov [dhcp_next_send+2], dx
.done:
    ret
.recover:
    cmp byte [dhcp_status], DHCP_FAILED
    jne .done
    sub ax, [dhcp_lease_second]
    jns dhcp_start_exchange
    ret

; Carry means DX:AX is earlier than the deadline addressed by SI.
dhcp_compare_time:
    cmp dx, [si+2]
    jne .done
    cmp ax, [si]
.done:
    ret

dhcp_lease_accept:
    cmp byte [dhcp_lease_state], LEASE_LOST
    jne .parameters
    mov byte [dhcp_status], 0
.parameters:
    mov byte [dhcp_lease_state], 0
    mov ax, [dhcp_offer_lease]
    mov dx, [dhcp_offer_lease+2]
    mov cx, ax
    or cx, dx
    jz .done
    mov cx, ax
    and cx, dx
    cmp cx, -1
    je .done
    mov [dhcp_expiration], ax
    mov [dhcp_expiration+2], dx

    ; Lease options may replace the default 1/2 and 7/8 times.
    shr dx, 1
    rcr ax, 1
    mov [dhcp_renew_at], ax
    mov [dhcp_renew_at+2], dx
    mov ax, [dhcp_expiration]
    mov dx, [dhcp_expiration+2]
    sub ax, 1
    sbb dx, 0
    %rep 3
        shr dx, 1
        rcr ax, 1
    %endrep
    add ax, 1
    adc dx, 0
    neg dx
    neg ax
    sbb dx, 0
    add ax, [dhcp_expiration]
    adc dx, [dhcp_expiration+2]
    mov [dhcp_rebind_at], ax
    mov [dhcp_rebind_at+2], dx

    mov ax, [dhcp_offer_rebind]
    mov dx, [dhcp_offer_rebind+2]
    mov cx, ax
    or cx, dx
    jz .renew_option
    mov si, dhcp_expiration
    call dhcp_compare_time
    jae .renew_option
    mov [dhcp_rebind_at], ax
    mov [dhcp_rebind_at+2], dx
.renew_option:
    mov ax, [dhcp_offer_renew]
    mov dx, [dhcp_offer_renew+2]
    mov cx, ax
    or cx, dx
    jz .check_default
    mov si, dhcp_rebind_at
    call dhcp_compare_time
    jae .check_default
    jmp .save_renew
.check_default:
    mov ax, [dhcp_renew_at]
    mov dx, [dhcp_renew_at+2]
    mov si, dhcp_rebind_at
    call dhcp_compare_time
    jb .start
    mov ax, [si]
    mov dx, [si+2]
    shr dx, 1
    rcr ax, 1
.save_renew:
    mov [dhcp_renew_at], ax
    mov [dhcp_renew_at+2], dx
.start:
    mov ax, [uptime_seconds]
    mov [dhcp_lease_second], ax
    xor ax, ax
    mov [dhcp_elapsed], ax
    mov [dhcp_elapsed+2], ax
    mov [dhcp_next_send], ax
    mov [dhcp_next_send+2], ax
    mov byte [dhcp_lease_state], LEASE_BOUND
.done:
    ret

dhcp_keep_routes:
    mov ax, [dhcp_router]
    or ax, [dhcp_router+2]
    jnz .resolver
    mov ax, [gateway_ip]
    mov [dhcp_router], ax
    mov ax, [gateway_ip+2]
    mov [dhcp_router+2], ax
.resolver:
    mov ax, [dhcp_resolver]
    or ax, [dhcp_resolver+2]
    jnz .done
    mov ax, [resolver_ip]
    mov [dhcp_resolver], ax
    mov ax, [resolver_ip+2]
    mov [dhcp_resolver+2], ax
.done:
    ret

dhcp_lease_lost:
    ; Remove the address, release network files and sessions, and discover again.
    call tcp_listener_lease_lost
    call udp_user_lease_lost
    xor ax, ax
    mov [local_ip], ax
    mov [local_ip+2], ax
    mov [gateway_ip], ax
    mov [gateway_ip+2], ax
    mov [resolver_ip], ax
    mov [resolver_ip+2], ax
    mov [arp_cached], al
    mov [tftp_active], al
    cmp [ping_state], al
    je .dns
    mov byte [ping_state], PING_EXPIRED
.dns:
    cmp [dns_status], al
    je .tftp_client
    mov byte [dns_status], DNS_TIMEOUT
.tftp_client:
    cmp [tftpc_state], al
    je .sessions
    cmp byte [tftpc_state], TFTPC_LINGER
    jne .tftp_failed
    mov [tftpc_state], al
    jmp .sessions
.tftp_failed:
    mov byte [tftpc_state], TFTPC_FAILED
.sessions:
    mov bp, tcp_sessions
.session:
    cmp byte [bp+tcp_state], TCP_LISTEN
    je .next
    cmp word [bp+peer_ip], 0x007f
    je .next
    call tcp_reset
.next:
    add bp, TCP_SESSION_SIZE
    cmp bp, tcp_sessions+TCP_SLOTS*TCP_SESSION_SIZE
    jb .session
    mov byte [dhcp_lease_state], LEASE_LOST
    jmp dhcp_start_exchange

%macro dhcp_lease_bss 0
dhcp_lease_state resb 1
dhcp_lease_second resw 1
dhcp_elapsed resd 1
dhcp_expiration resd 1
dhcp_renew_at resd 1
dhcp_rebind_at resd 1
dhcp_next_send resd 1
%endmacro
