%ifdef CF_COMMAND_OVERLAYS
overlay_netstat:
    xor bx, bx
.argument:
    call skip_spaces
    cmp byte [si], 0
    je .show
    cmp byte [si], '-'
    jne .usage
    inc si
    cmp byte [si], ' '
    jbe .usage
.option:
    lodsb
    cmp al, ' '
    jbe .end_argument
    cmp al, 'n'
    je .option
    cmp al, 'a'
    je .option
    mov dx, 1
    cmp al, 'i'
    je .mode
    inc dx
    cmp al, 'r'
    je .mode
%ifdef CF_NATIVE_SOCKETS
    inc dx
    cmp al, 's'
    je .mode
%endif
    jmp .usage
.mode:
    test bx, bx
    jz .set
    cmp bx, dx
    jne .usage
.set:
    mov bx, dx
    jmp .option
.end_argument:
    dec si
    jmp .argument
.show:
%ifdef CF_NATIVE_SOCKETS
    cmp bx, 3
    je .statistics
%endif
%else
cmd_netstat:
    xor bx, bx
    cmp byte [si], 0
    je .show
    mov di, U(netstat_all)
    call same
    je .show
    mov di, U(netstat_include)
    call same
    jne .routes
    mov bx, 1
    jmp .show
.routes:
    mov di, U(netstat_routes)
    call same
    jne .usage
    mov bx, 2
.show:
%endif
    sys SYS_NETSTAT
    ret
%ifdef CF_NATIVE_SOCKETS
.statistics:
    mov dx, U(netstat_values)
    sys SYS_NETSTAT
    test ax, ax
    jnz .failed
    say netstat_protocol_header
    push bp
    xor bp, bp
.counter:
    say netstat_indent
    mov ax, [ds:U(netstat_values)+bp]
    mov dx, [ds:U(netstat_values)+bp+2]
    call print_dword
    mov bx, bp
    shr bx, 1
    mov si, [U(netstat_descriptions)+bx]
    call print
    add bp, 4
    cmp bp, NETSTAT_COUNTERS*4
    jb .counter
    pop bp
    jmp ok
.failed:
    mov ax, 1
    ret
%endif
.usage:
    say netstat_usage
    mov ax, 1
    ret

%ifdef CF_NATIVE_SOCKETS
netstat_usage db "usage: netstat [-an] [-i | -r | -s]",13,10,0
netstat_values times NETSTAT_COUNTERS dd 0
netstat_protocol_header db "ne0:",13,10,0
netstat_indent db "       ",0
netstat_descriptions:
    dw U(netstat_frames_in), U(netstat_frames_out), U(netstat_arp_in)
    dw U(netstat_ip_in), U(netstat_tcp_in), U(netstat_udp_in), U(netstat_icmp_in)
netstat_frames_in db " Ethernet frames received",13,10,0
netstat_frames_out db " Ethernet frames queued",13,10,0
netstat_arp_in db " ARP packets addressed here",13,10,0
netstat_ip_in db " IPv4 packets accepted",13,10,0
netstat_tcp_in db " IPv4 packets for TCP",13,10,0
netstat_udp_in db " IPv4 packets for UDP",13,10,0
netstat_icmp_in db " IPv4 packets for ICMP",13,10,0
%else
%ifdef CF_COMMAND_OVERLAYS
netstat_usage db "usage: netstat [-an] [-i | -r]",13,10,0
%else
netstat_include db "-i",0
netstat_all db "-an",0
netstat_routes db "-rn",0
netstat_usage db "usage: netstat [-i | -rn]",13,10,0
%endif
%endif
