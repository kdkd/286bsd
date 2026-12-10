; Decode a contiguous mask in wire order in AX:DX. Return its length in CX.
ipv4_mask_prefix:
    push ax
    push dx
    xchg al, ah
    xchg dl, dh
    xor cx, cx
.bit:
    shl dx, 1
    rcl ax, 1
    jnc .remaining
    inc cx
    cmp cx, 30
    jbe .bit
    jmp .invalid
.remaining:
    or ax, dx
    jnz .invalid
    test cx, cx
    jz .invalid
    clc
    jmp .done
.invalid:
    stc
.done:
    pop dx
    pop ax
    ret

; Leave ZF set when the network bits of AX:DX match the local network.
ipv4_on_link:
    push ax
    push dx
    xor ax, [local_ip]
    xor dx, [local_ip+2]
    and ax, [local_mask]
    and dx, [local_mask+2]
    or ax, dx
    pop dx
    pop ax
    ret

; AX:DX is the proposed address, and SI points to its four-byte mask.
ipv4_valid_host:
    cmp al, 0
    je .invalid
    cmp al, 127
    je .invalid
    cmp al, 224
    jae .invalid
    push ax
    push dx
    or ax, [si]
    or dx, [si+2]
    cmp ax, [si]
    jne .broadcast
    cmp dx, [si+2]
    je .bad_host
.broadcast:
    and ax, dx
    cmp ax, -1
    je .bad_host
    pop dx
    pop ax
    clc
    ret
.bad_host:
    pop dx
    pop ax
.invalid:
    stc
    ret

ipv4_gateway_ok:
    call ipv4_on_link
    jnz .invalid
    cmp ax, [local_ip]
    jne .validate
    cmp dx, [local_ip+2]
    je .invalid
.validate:
    mov si, local_mask
    jmp ipv4_valid_host
.invalid:
    stc
    ret

; Convert a destination in AX:DX to the address to resolve using ARP.
ipv4_next_hop:
    cmp word [local_ip], 0
    je .invalid
    call ipv4_on_link
    je .validate
    mov ax, [gateway_ip]
    mov dx, [gateway_ip+2]
.validate:
    mov si, local_mask
    jmp ipv4_valid_host
.invalid:
    stc
    ret

; Report the selected route using the same next hop as the IPv4 send path.
proc_route_get:
    mov ax, [bp+F_BX]
    mov dx, [bp+F_DX]
    mov [rx_packet], ax
    mov [rx_packet+2], dx
    cmp al, 127
    jne .self
    cmp ax, 0x007f
    jne syscall.invalid
    cmp dx, 0x0100
    je .loopback
    jmp syscall.invalid
.self:
    test ax, ax
    jz .ethernet
    cmp ax, [local_ip]
    jne .ethernet
    cmp dx, [local_ip+2]
    je .loopback
.ethernet:
    cmp byte [nic_present], 0
    je syscall.invalid
    call ipv4_next_hop
    jc syscall.invalid
    mov ax, [rx_packet]
    mov dx, [rx_packet+2]
    call ipv4_on_link
    je .direct
    call .print_target
    mov si, route_via_gateway
    call tty_puts
    mov si, gateway_ip
    call kaddress
    jmp .ne
.direct:
    call .print_target
    mov si, route_destination
    call tty_puts
    call ipv4_print_network
.ne:
    mov si, route_ne_interface
    jmp .done
.loopback:
    call .print_target
    mov si, route_destination
    call tty_puts
    mov si, rx_packet
    call kaddress
    mov si, route_lo_interface
.done:
    call tty_puts
    xor ax, ax
    jmp sys_return
.print_target:
    call get_current_tty
    mov si, route_target
    call tty_puts
    mov ax, [rx_packet]
    or ax, [rx_packet+2]
    jnz .address
    mov si, route_default_name
    jmp tty_puts
.address:
    mov si, rx_packet
    jmp kaddress

ipv4_print_network:
    mov ax, [local_ip]
    and ax, [local_mask]
    mov [swap_sector], ax
    mov ax, [local_ip+2]
    and ax, [local_mask+2]
    mov [swap_sector+2], ax
    mov si, swap_sector
    call kaddress
    mov al, '/'
    call tty_putchar
    xor ax, ax
    mov al, [local_prefix]
    jmp kdecimal

route_target db "   route to: ",0
route_destination db 13,10,"destination: ",0
route_default_name db "default",0
route_via_gateway db 13,10,"destination: default",13,10,"    gateway: ",0
route_ne_interface db 13,10,"   interface: ne0",13,10,0
route_lo_interface db 13,10,"   interface: lo0",13,10,0

; Update address and mask together after all checks pass.
ipv4_apply_config:
    cmp cx, 2
    je .gateway
    cmp cx, 1
    je .address
    cmp cx, IFCONFIG_MASK
    jne syscall.invalid
.address:
    call network_idle
    jne syscall.invalid
    push ax
    push dx
    cmp word [bp+F_CX], IFCONFIG_MASK
    je .user_mask
    mov ax, -1
    mov dx, 0x00ff
    jmp .mask
.user_mask:
    mov ax, [bp+F_SI]
    mov dx, [bp+F_DI]
.mask:
    call ipv4_mask_prefix
    mov [swap_sector], ax
    mov [swap_sector+2], dx
    pop dx
    pop ax
    jc syscall.invalid
    mov si, swap_sector
    call ipv4_valid_host
    jc syscall.invalid
    mov [local_ip], ax
    mov [local_ip+2], dx
    mov ax, [si]
    mov [local_mask], ax
    mov ax, [si+2]
    mov [local_mask+2], ax
    mov [local_prefix], cl
    mov byte [dhcp_lease_state], 0
    mov byte [dhcp_status], 0
    mov byte [arp_cached], 0
    mov ax, [gateway_ip]
    mov dx, [gateway_ip+2]
    call ipv4_gateway_ok
    jnc proc_ifconfig.show
    mov word [gateway_ip], 0
    mov word [gateway_ip+2], 0
    jmp proc_ifconfig.show
.gateway:
    cmp word [local_ip], 0
    je syscall.invalid
    call ipv4_gateway_ok
    jc syscall.invalid
    mov [gateway_ip], ax
    mov [gateway_ip+2], dx
    jmp vfs_empty
