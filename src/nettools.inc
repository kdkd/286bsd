%include "net-command-tools.inc"

%ifndef CF_COMMAND_OVERLAYS
net_config_commands
%endif

net_prefix:
    mov ah, [di]
    test ah, ah
    jz .matched
    lodsb
    cmp al, ah
    jne .invalid
    inc di
    jmp net_prefix
.matched:
    call skip_spaces
    clc
    ret
.invalid:
    stc
    ret

cmd_arp:
    sys SYS_ARP
    ret

%ifndef CF_COMMAND_OVERLAYS
net_ping_command
%endif

read_ipv4:
%ifdef CF_NETMASK
    call read_ipv4_word
    jc read_ipv4_word.invalid
    cmp byte [si], 0
    jne read_ipv4_word.invalid
    clc
    ret

read_ipv4_word:
%endif
    mov di, U(ping_address)
    mov cx, 4
.octet:
    xor dx, dx
    mov al, [si]
    sub al, '0'
    cmp al, 9
    ja .invalid
.digit:
    mov al, [si]
    sub al, '0'
    cmp al, 9
    ja .separator
    imul dx, dx, 10
    xor ah, ah
    add dx, ax
    cmp dx, 255
    ja .invalid
    inc si
    jmp .digit
.separator:
    mov al, dl
    stosb
    dec cx
    jz .end_address
    cmp byte [si], '.'
    jne .invalid
    inc si
    jmp .octet
.end_address:
    cmp byte [si], 0
%ifdef CF_NETMASK
    je .parsed
    cmp byte [si], ' '
    jne .invalid
    call skip_spaces
.parsed:
%else
    jne .invalid
%endif
    mov bx, [U(ping_address)]
    mov dx, [U(ping_address)+2]
    clc
    ret
.invalid:
    stc
    ret

%ifndef CF_COMMAND_OVERLAYS
%include "tftp-user.inc"
%endif

ping_localhost db "localhost",0
ping_gateway db "gateway",0
ping_our_host db "at286",0
ping_received db "16 bytes from ",0
ping_time db ": icmp_seq=",0
ping_elapsed_text db " time=",0
ping_suffix db " ms",13,10,0
ping_usage db "usage: ping [-c COUNT] HOST (IPv4, localhost, at286, gateway)",13,10,0
ping_lost db "ping: request timed out",13,10,0
ping_busy db "ping: another echo is in progress",13,10,0
ping_unreachable db "ping: host unreachable",13,10,0
ping_argument dw 0
ping_destination dd 0
ping_mode dw 0
ping_count dw 0
ping_index dw 0
ping_mark dw 0
ping_succeeded db 0
ping_address dd 0
interface_name db "ne0",0
interface_lo db "lo0",0
interface_all db "-a",0
interface_prefix db "ne0 inet ",0
route_prefix db "add default ",0
%ifdef CF_NETMASK
interface_netmask db "netmask ",0
interface_usage db "usage: ifconfig [ne0 [inet ADDRESS [netmask MASK]]] or route add default GATEWAY",13,10,0
%else
interface_usage db "usage: ifconfig [ne0 [inet ADDRESS]] or route add default GATEWAY",13,10,0
%endif
interface_error db "ne0: check console access, address and active network sessions",13,10,0

%ifndef CF_COMMAND_OVERLAYS
net_lookup_commands
%endif

