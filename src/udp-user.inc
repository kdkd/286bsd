; A socket borrows a free RAM object and its backing.
; The object holds a port and pending length, the backing an address and data.
%define RAM_UDP_MARKER -2
%define RAM_UDP_NET -3
%define RAM_UDP_LOOP -4
%define RAM_UDP_ANY -5
%define UDP_PORT RAM_SIZE
%define UDP_PENDING 6
%define UDP_INET_BYTES 16
%assign UDP_INET_HEADER (2 << 8) | UDP_INET_BYTES
%define UDP_DONTWAIT 0x80

proc_udp_socket:
    mov cx, 6
    call udp_user_arguments
    jc syscall.invalid
    cmp word [udp_arguments+4], 2
    jne syscall.invalid
    cmp word [udp_arguments+2], 1
    je tcp_user_socket
    cmp word [udp_arguments+2], 2
    jne syscall.invalid
    mov ax, [udp_arguments]
    test ax, ax
    jz .allocate
    cmp ax, 17
    jne syscall.invalid
.allocate:
    call vfs_free_descriptor
    jc syscall.invalid
    push di
    mov dx, RAM_UDP_MARKER
    call ram_open
    pop di
    jc syscall.invalid
    mov si, dx
    mov word [ss:si+UDP_PORT], 0
    mov word [ss:si+UDP_PENDING], -1
    mov word [ss:di], VFS_UDP
    mov [ss:di+2], dx
    jmp vfs_open_result

proc_udp_bind:
    mov cx, 6
    call udp_user_arguments
    jc syscall.invalid
    mov si, [udp_arguments+4]
    call vfs_descriptor_number
    jc syscall.invalid
    cmp byte [ss:di], VFS_TCP
    je tcp_user_bind
    cmp byte [ss:di], VFS_UDP
    jne syscall.invalid
    mov di, [ss:di+2]
    cmp word [ss:di+UDP_PORT], 0
    jne syscall.invalid
    mov [udp_socket], di
    cmp word [udp_arguments], UDP_INET_BYTES
    jne syscall.invalid
    mov ax, [udp_arguments+2]
    call udp_user_sockaddr
    jc syscall.invalid
    mov word [udp_bind_kind], RAM_UDP_ANY
    mov ax, [es:si+4]
    or ax, [es:si+6]
    jz .port
    cmp word [es:si+4], 0x007f
    jne .interface
    cmp word [es:si+6], 0x0100
    jne syscall.invalid
    mov word [udp_bind_kind], RAM_UDP_LOOP
    jmp .port
.interface:
    mov ax, [local_ip]
    cmp ax, [es:si+4]
    jne syscall.invalid
    mov ax, [local_ip+2]
    cmp ax, [es:si+6]
    jne syscall.invalid
    mov word [udp_bind_kind], RAM_UDP_NET
.port:
    mov ax, [es:si+2]
    test ax, ax
    jnz .specified
    call udp_ephemeral
    jmp .bind
.specified:
    call udp_port_available
    jnc syscall.invalid
    xchg al, ah
    cmp ax, 1024
    jae .reserved
    tty_slot bx
    cmp word [session_user+bx], 1
    jne syscall.invalid
.reserved:
    cmp ax, 68
    je syscall.invalid
    cmp ax, 69
    je syscall.invalid
    cmp ax, TFTP_TID
    je syscall.invalid
    cmp ax, DNS_PORT
    je syscall.invalid
    cmp ax, 55000
    jb .wire
    cmp ax, 56024
    jb syscall.invalid
.wire:
    xchg al, ah
.bind:
    mov di, [udp_socket]
    mov [ss:di+UDP_PORT], ax
    mov ax, [udp_bind_kind]
    mov [ss:di+RAM_FILE], ax
    jmp vfs_empty

proc_udp_send:
    call udp_transfer_arguments
    jc syscall.invalid
    cmp word [udp_arguments], UDP_INET_BYTES
    jne syscall.invalid
    cmp word [udp_arguments+6], UDP_DATA_MAX
    ja syscall.invalid
    mov ax, [udp_arguments+2]
    call udp_user_sockaddr
    jc syscall.invalid
    mov ax, [es:si+2]
    test ax, ax
    jz syscall.invalid
    mov [udp_destination_port], ax
    mov ax, [es:si+4]
    mov dx, [es:si+6]
    mov [udp_destination], ax
    mov [udp_destination+2], dx
    mov bx, [udp_socket]
    cmp ax, 0x007f
    jne .interface
    cmp dx, 0x0100
    jne syscall.invalid
    cmp word [ss:bx+RAM_FILE], RAM_UDP_NET
    je syscall.invalid
    jmp udp_local_send
.interface:
    cmp word [ss:bx+RAM_FILE], RAM_UDP_LOOP
    je syscall.invalid
    cmp ax, [local_ip]
    jne .route
    cmp dx, [local_ip+2]
    je udp_local_send
.route:
    cmp byte [nic_present], 0
    je syscall.invalid
    call ipv4_next_hop
    jc syscall.invalid
    cmp byte [arp_cached], 0
    je .resolve
    cmp ax, [arp_cached_ip]
    jne .resolve
    cmp dx, [arp_cached_ip+2]
    jne .resolve
.transmit:
    call udp_ensure_port
    push ds
    pop es
    mov si, arp_cached_mac
    call ethernet_reply
    mov si, udp_destination
    mov cx, [udp_arguments+6]
    add cx, 8
    call make_icmp_header
    mov byte [tx_packet+IP+9], 17
    mov ax, [ss:bx+UDP_PORT]
    stosw
    mov ax, [udp_destination_port]
    stosw
    mov ax, cx
    xchg al, ah
    stosw
    xor ax, ax
    stosw
    call udp_copy_from_worker
    push di
    mov di, tx_packet
    mov cx, [udp_arguments+6]
    add cx, 8
    call udp_packet_checksum
    not ax
    jnz .checksum
    dec ax
.checksum:
    mov [tx_packet+UDP+6], ax
    pop di
    call send_udp
    jc udp_would_block
    mov ax, [udp_arguments+6]
    jmp sys_return
.resolve:
    mov cx, [ticks]
    cmp ax, [udp_arp_ip]
    jne .request
    cmp dx, [udp_arp_ip+2]
    jne .request
    sub cx, [udp_arp_tick]
    cmp cx, 50
    jb udp_would_block
.request:
    mov cx, [ticks]
    mov [udp_arp_tick], cx
    mov [udp_arp_ip], ax
    mov [udp_arp_ip+2], dx
    push ds
    pop es
    mov si, udp_arp_ip
    call arp_request
    jmp udp_would_block

udp_local_send:
    cmp word [udp_destination], 0
    je syscall.invalid
    add word [loop_output_packets], 1
    adc word [loop_output_packets+2], 0
    add word [loop_input_packets], 1
    adc word [loop_input_packets+2], 0
    call udp_ensure_port
    mov ax, [udp_destination_port]
    call udp_port_available
    jc .done
    cmp word [udp_destination], 0x007f
    jne .interface
    cmp word [ss:di+RAM_FILE], RAM_UDP_NET
    je .done
    jmp .queue
.interface:
    cmp word [ss:di+RAM_FILE], RAM_UDP_LOOP
    je .done
.queue:
    mov cx, [udp_arguments+6]
    call udp_begin_packet
    jc .done
    mov ax, [ss:bx+UDP_PORT]
    stosw
    mov si, udp_destination
    movsw
    movsw
    call udp_copy_from_worker
.done:
    mov ax, [udp_arguments+6]
    jmp sys_return

udp_copy_from_worker:
    mov cx, [udp_arguments+6]
    mov si, [udp_arguments+8]
    mov bx, [current]
    push ds
    mov ds, [user_alias+bx]
    rep movsb
    pop ds
    ret

udp_ensure_port:
    mov bx, [udp_socket]
    cmp word [ss:bx+UDP_PORT], 0
    jne .done
    call udp_ephemeral
    mov [ss:bx+UDP_PORT], ax
.done:
    ret

proc_udp_recv:
    call udp_transfer_arguments
    jc syscall.invalid
    cmp word [ss:di+UDP_PORT], 0
    je syscall.invalid
    mov ax, [udp_arguments+2]
    test ax, ax
    jz .pending
    mov cx, UDP_INET_BYTES
    call udp_user_span
    jc syscall.invalid
    mov ax, [udp_arguments]
    mov cx, 2
    call udp_user_span
    jc syscall.invalid
    mov si, ax
    cmp word [es:si], UDP_INET_BYTES
    jb syscall.invalid
.pending:
    mov di, [udp_socket]
    mov cx, [ss:di+UDP_PENDING]
    cmp cx, -1
    jne .available
    test byte [udp_arguments+4], UDP_DONTWAIT
    jnz udp_would_block
    jmp syscall.retry
.available:
    cmp cx, [udp_arguments+6]
    jbe .length
    mov cx, [udp_arguments+6]
.length:
    mov [udp_receive_bytes], cx
    mov word [ss:di+UDP_PENDING], -1
    call udp_backing_address
    mov si, ax
    mov di, [udp_arguments+8]
    push ds
    mov ax, STORE_SEG
    mov ds, ax
    add si, UDP_PEER_BYTES
    rep movsb
    pop ds
    mov di, [udp_arguments+2]
    test di, di
    jz .copied
    mov di, [udp_arguments]
    mov word [es:di], UDP_INET_BYTES
    mov di, [udp_arguments+2]
    sub si, [udp_receive_bytes]
    sub si, UDP_PEER_BYTES
    mov ax, UDP_INET_HEADER
    stosw
    push ds
    mov ax, STORE_SEG
    mov ds, ax
    movsw
    movsw
    movsw
    pop ds
    xor ax, ax
    mov cx, 4
    rep stosw
.copied:
    mov ax, [udp_receive_bytes]
    jmp sys_return

udp_would_block:
    mov ax, -2
    jmp sys_return

; The syscall takes a pointer to the native argument words in stack order.
udp_user_arguments:
    cmp bx, 2*TTY_COUNT
    jb .invalid
    call vfs_user_span
    jc .invalid
    mov si, di
    mov di, udp_arguments
    push ds
    push es
    pop ds
    pop es
    shr cx, 1
    rep movsw
    push es
    pop ds
    clc
    ret
.invalid:
    stc
    ret

udp_transfer_arguments:
    mov cx, 12
    call udp_user_arguments
    jc .invalid
    test word [udp_arguments+4], ~UDP_DONTWAIT
    jnz .invalid
    mov ax, [udp_arguments+10]
    call udp_user_descriptor
    jc .invalid
    mov [udp_socket], di
    mov ax, [udp_arguments+8]
    mov cx, [udp_arguments+6]
    jmp udp_user_span
.invalid:
    stc
    ret

udp_user_descriptor:
    mov si, ax
    call vfs_descriptor_number
    jc .invalid
    cmp byte [ss:di], VFS_UDP
    jne .invalid
    mov di, [ss:di+2]
    clc
    ret
.invalid:
    stc
    ret

udp_user_sockaddr:
    mov cx, UDP_INET_BYTES
    call udp_user_span
    jc .invalid
    mov si, ax
    cmp word [es:si], UDP_INET_HEADER
    jne .invalid
    clc
    ret
.invalid:
    stc
    ret

; AX is the address and CX is the byte length in the current worker.
udp_user_span:
    mov bx, [current]
    mov dx, ax
    add dx, cx
    jc .invalid
    cmp dx, [user_sizes+bx]
    ja .invalid
    mov es, [user_alias+bx]
    clc
    ret
.invalid:
    stc
    ret

udp_ephemeral:
    mov ax, [udp_next_port]
    inc word [udp_next_port]
    and ax, 1023
    add ax, 49152
    xchg al, ah
    call udp_port_available
    jnc udp_ephemeral
    ret

; AX is a network-order port. Return its live object in DI, or carry.
udp_port_available:
    mov di, RAM_OBJECTS
.next:
    call udp_object_active
    jc .advance
    cmp ax, [ss:di+UDP_PORT]
    je .found
.advance:
    add di, RAM_OBJECT_BYTES
    cmp di, RAM_OBJECTS+VFS_OBJECTS*RAM_OBJECT_BYTES
    jb .next
    stc
.found:
    ret

udp_object_active:
    cmp word [ss:di+RAM_REFS], 0
    je .inactive
    cmp word [ss:di+RAM_FILE], RAM_UDP_ANY
    jb .inactive
    cmp word [ss:di+RAM_FILE], RAM_UDP_MARKER
    ja .inactive
    clc
    ret
.inactive:
    stc
    ret

udp_backing_address:
    mov ax, di
    vfs_ram_address ax
    ret

; Take only one datagram per socket and retain it until the owner reads it.
udp_user_input:
    test ax, ax
    jz .done
    sub cx, 8
    cmp cx, UDP_DATA_MAX
    ja .done
    call udp_port_available
    jc .done
    cmp word [ss:di+RAM_FILE], RAM_UDP_LOOP
    je .done
    push es
    call udp_begin_packet
    jc .restore
    mov ax, [rx_packet+UDP]
    stosw
    mov si, rx_packet+IP+12
    movsw
    movsw
    mov si, rx_packet+UDP+8
    rep movsb
.restore:
    pop es
.done:
    ret

udp_begin_packet:
    cmp word [ss:di+UDP_PENDING], -1
    jne .full
    mov [ss:di+UDP_PENDING], cx
    call udp_backing_address
    mov di, ax
    mov ax, STORE_SEG
    mov es, ax
    clc
    ret
.full:
    stc
    ret

udp_user_idle:
    mov di, RAM_OBJECTS
.next:
    call udp_object_active
    jc .advance
    cmp word [ss:di+RAM_FILE], RAM_UDP_LOOP
    je .advance
    ; A wildcard listener with an empty queue can follow the interface address.
    test cx, cx
    jnz .busy
    cmp word [ss:di+RAM_FILE], RAM_UDP_ANY
    jne .busy
    cmp word [ss:di+UDP_PENDING], -1
    jne .busy
.advance:
    add di, RAM_OBJECT_BYTES
    cmp di, RAM_OBJECTS+VFS_OBJECTS*RAM_OBJECT_BYTES
    jb .next
    ret
.busy:
    cmp di, 0
    ret

udp_user_lease_lost:
    mov di, RAM_OBJECTS
.next:
    call udp_object_active
    jc .advance
    cmp word [ss:di+RAM_FILE], RAM_UDP_LOOP
    je .advance
    mov word [ss:di+UDP_PENDING], -1
    cmp word [ss:di+RAM_FILE], RAM_UDP_NET
    jne .advance
    mov word [ss:di+UDP_PORT], 0
.advance:
    add di, RAM_OBJECT_BYTES
    cmp di, RAM_OBJECTS+VFS_OBJECTS*RAM_OBJECT_BYTES
    jb .next
    ret

udp_user_netstat:
    mov di, RAM_OBJECTS
.next:
    call udp_object_active
    jc .advance
    cmp word [ss:di+UDP_PORT], 0
    je .advance
    mov si, udp_socket_row
    call tty_puts
    cmp word [ss:di+RAM_FILE], RAM_UDP_NET
    jne .loopback
    mov si, local_ip
    call kaddress
    jmp .port
.loopback:
    mov si, udp_socket_any
    cmp word [ss:di+RAM_FILE], RAM_UDP_LOOP
    jne .address
    mov si, udp_socket_loop
.address:
    call tty_puts
.port:
    mov al, '.'
    call tty_putchar
    mov ax, [ss:di+UDP_PORT]
    xchg al, ah
    call kdecimal
    mov si, udp_socket_foreign
    call tty_puts
.advance:
    add di, RAM_OBJECT_BYTES
    cmp di, RAM_OBJECTS+VFS_OBJECTS*RAM_OBJECT_BYTES
    jb .next
    ret

udp_socket_row db "udp   ",0
udp_socket_any db "*",0
udp_socket_loop db "127.0.0.1",0
udp_socket_foreign db "                *.*",13,10,0

%macro udp_user_bss 0
udp_arguments resw 6
udp_socket resw 1
udp_destination resd 1
udp_destination_port resw 1
udp_arp_ip resd 1
udp_arp_tick resw 1
udp_receive_bytes resw 1
udp_next_port resw 1
udp_bind_kind resw 1
%endmacro
