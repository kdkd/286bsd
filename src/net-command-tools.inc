%macro net_config_commands 0
cmd_ifconfig:
    xor cx, cx
    cmp byte [si], 0
    je apply_interface
    mov di, U(interface_all)
    call same
    je apply_interface
%ifdef CF_COMMAND_OVERLAYS
    mov di, U(interface_list)
    call same
    je .list
%endif
    mov di, U(interface_name)
    call same
    je .ne
    mov di, U(interface_lo)
    call same
    je .lo
    mov di, U(interface_prefix)
    call net_prefix
    jc net_usage
%ifdef CF_NETMASK
    call read_ipv4_word
    jc net_usage
    cmp byte [si], 0
    jne .netmask
%else
    call read_ipv4
    jc net_usage
%endif
    mov cx, 1
    jmp apply_interface
%ifdef CF_NETMASK
.netmask:
    push bx
    push dx
    mov di, U(interface_netmask)
    call net_prefix
    jc .mask_error
    call read_ipv4
    jc .mask_error
    mov si, bx
    mov di, dx
    pop dx
    pop bx
    mov cx, IFCONFIG_MASK
    jmp apply_interface
.mask_error:
    pop dx
    pop bx
    jmp net_usage
%endif
.ne:
    mov cx, 3
    jmp apply_interface
.lo:
    mov cx, 4
%ifdef CF_COMMAND_OVERLAYS
    jmp apply_interface
.list:
    mov cx, IFCONFIG_LIST
%endif
apply_interface:
    sys SYS_IFCONFIG
    test ax, ax
    jns .done
    say interface_error
    mov ax, 1
.done:
    ret

cmd_route:
%ifdef CF_NETMASK
    cmp word [si], '-n'
    jne .command
    cmp byte [si+2], ' '
    ja .command
    add si, 2
    call skip_spaces
.command:
    push si
    mov di, U(route_get_prefix)
    call net_prefix
    jnc .get
    pop si
%endif
    mov di, U(route_prefix)
    call net_prefix
    jc .usage
    call read_ipv4
    jc .usage
    mov cx, 2
    jmp apply_interface
%ifdef CF_NETMASK
.get:
    pop ax
    xor bx, bx
    xor dx, dx
    mov di, U(route_default_word)
    call same
    je .query
    call read_ipv4
    jc .usage
.query:
    mov cx, IFCONFIG_ROUTE
    sys SYS_IFCONFIG
    test ax, ax
    jns .done
    say route_missing
    mov ax, 1
.done:
    ret
.usage:
    say route_usage
    mov ax, 1
    ret
%else
.usage:
%endif
net_usage:
    say interface_usage
    mov ax, 1
    ret

%endmacro

%macro net_ping_command 0
cmd_ping:
    mov word [U(ping_count)], 1
    cmp word [si], '-c'
    jne .host
    cmp byte [si+2], ' '
    jne .usage
    add si, 2
    call asm_number
    jc .usage
    cmp ax, 1
    jb .usage
    cmp ax, 99
    ja .usage
    cmp byte [si], ' '
    jne .usage
    mov [U(ping_count)], ax
    call skip_spaces
.host:
    cmp byte [si], 0
    je .usage
    mov [U(ping_argument)], si
    mov di, U(ping_localhost)
    call same
    jne .gateway
    mov bx, 0x007f
    mov dx, 0x0100
    xor cx, cx
    jmp .start
.gateway:
    mov di, U(ping_gateway)
    call same
    jne .named_host
    mov cx, 2
    jmp .start
.named_host:
    mov di, U(ping_our_host)
    call same
    jne .numeric
    mov cx, 3
    jmp .start
.numeric:
    call net_resolve_address
    jc net_unknown_host
    xor cx, cx
.start:
    mov [U(ping_destination)], bx
    mov [U(ping_destination)+2], dx
    mov [U(ping_mode)], cx
    mov word [U(ping_index)], 1
    mov byte [U(ping_succeeded)], 0
.request:
    sys SYS_TICKS
    mov [U(ping_mark)], ax
    mov bx, [U(ping_destination)]
    mov dx, [U(ping_destination)+2]
    mov cx, [U(ping_mode)]
    mov si, [U(ping_index)]
    sys SYS_PING
    cmp ax, -1
    je .unreachable
    cmp ax, -4
    je .busy
    cmp ax, -2
    jne .report
.wait:
    sys SYS_READ
    cmp al, 3
    je .interrupt
    sys SYS_YIELD
    mov cx, 1
    sys SYS_PING
    cmp ax, -2
    je .wait
    cmp ax, -3
    je .timeout
    cmp ax, -1
    je .unreachable
.report:
    push ax
    say ping_received
    mov si, [U(ping_argument)]
    call print
    say ping_time
    mov ax, [U(ping_index)]
    call print_number
    say ping_elapsed_text
    pop ax
    imul ax, ax, byte 10
    call print_number
    say ping_suffix
%ifdef CF_COMMAND_OVERLAYS
    inc byte [U(ping_succeeded)]
%else
    mov byte [U(ping_succeeded)], 1
%endif
    jmp .advance
.timeout:
    say ping_lost
.advance:
    inc word [U(ping_index)]
    mov ax, [U(ping_index)]
    cmp ax, [U(ping_count)]
    ja .complete
.pace:
    sys SYS_READ
    cmp al, 3
    je .interrupt
    sys SYS_YIELD
    sys SYS_TICKS
    sub ax, [U(ping_mark)]
    cmp ax, 100
    jb .pace
    jmp .request
.complete:
%ifdef CF_COMMAND_OVERLAYS
    mov cx, [U(ping_count)]
    mov ch, [U(ping_succeeded)]
    mov si, [U(ping_argument)]
    jmp ping_summary
%else
    cmp byte [U(ping_succeeded)], 0
    jne ok
    jmp .failure
%endif
.interrupt:
    mov cx, 4
    sys SYS_PING
    say newline
    mov ax, 130
    ret
.busy:
    say ping_busy
    jmp .failure
.unreachable:
    say ping_unreachable
    jmp .failure
.usage:
    say ping_usage
.failure:
    mov ax, 1
    ret

; Return the four address bytes in BX:DX, first two bytes in BX.
%endmacro

%macro net_lookup_commands 0
; Resolve SI as an IPv4 address or a name using the default DNS server.
; Return its four address bytes in BX:DX.
net_resolve_address:
    mov [U(host_name)], si
    call read_ipv4
    jnc .done
    xor ax, ax
    mov [U(host_query)], ax
    mov [U(host_query)+2], ax
    call host_lookup
    test ax, ax
    jnz .missing
    mov bx, [U(host_result)]
    mov dx, [U(host_result)+2]
.done:
    clc
    ret
.missing:
    stc
    ret

net_unknown_host:
    say net_unknown_host_msg
    mov ax, 1
    ret

cmd_host:
    cmp byte [si], 0
    je .usage
    mov [U(host_name)], si
    mov word [U(host_query)], 0
    mov word [U(host_query)+2], 0
    call split_argument
    jc .encode
    mov si, bx
    call skip_spaces
    call read_ipv4
    jc .usage
    mov [U(host_query)], bx
    mov [U(host_query)+2], dx
.encode:
    call host_lookup
    cmp ax, -6
    je .usage
    cmp ax, -4
    je .busy
    cmp ax, -5
    je .no_address
    cmp ax, -3
    je .timeout
    test ax, ax
    jnz .failed
    mov si, [U(host_name)]
    call print
    say host_has
    mov si, U(host_result)
    call net_print_address
    say newline
    jmp ok
.usage:
    say host_usage
    jmp .failure
.busy:
    say host_busy
    jmp .failure
.no_address:
    say host_empty
    jmp .failure
.timeout:
    say host_timeout
    jmp .failure
.failed:
    say host_failed
.failure:
    mov ax, 1
    ret

host_lookup:
    mov si, [U(host_name)]
    mov di, U(host_query)+4
.label:
    mov bx, di
    inc di
.character:
    lodsb
    test al, al
    jz .last
    cmp al, '.'
    je .dot
    cmp al, '-'
    je .append
    cmp al, '0'
    jb .invalid
    cmp al, '9'
    jbe .append
    or al, 0x20
    cmp al, 'a'
    jb .invalid
    cmp al, 'z'
    ja .invalid
.append:
    cmp di, U(host_query)+4+DNS_NAME_BYTES-1
    jae .invalid
    stosb
    jmp .character
.dot:
    call .size
    jz .invalid
    cmp byte [si], 0
    je .terminate
    cmp di, U(host_query)+4+DNS_NAME_BYTES-2
    jae .invalid
    jmp .label
.last:
    call .size
    jz .invalid
.terminate:
    xor al, al
    stosb
    mov cx, di
    sub cx, U(host_query)
    mov dx, U(host_query)
    sys SYS_DNS
    cmp ax, -2
    jne .done
.wait:
    sys SYS_YIELD
    xor cx, cx
    mov dx, U(host_result)
    sys SYS_DNS
    cmp ax, -2
    je .wait
.done:
    ret
.invalid:
    mov ax, -6
    ret
.size:
    mov ax, di
    sub ax, bx
    dec ax
    mov [bx], al
    ret

net_print_address:
    mov cx, 4
.octet:
    lodsb
    xor ah, ah
    push cx
    call print_number
    pop cx
    dec cx
    jz .done
    mov al, '.'
    call print_char
    jmp .octet
.done:
    ret

host_name dw 0
host_result dd 0
; The DNS syscall copies the foreground query before it starts waiting.
host_query equ root_buffer_a
host_has db " has address ",0
host_usage db "usage: host NAME [SERVER]",13,10,0
host_busy db "host: another DNS lookup is in progress",13,10,0
net_unknown_host_msg db "net: cannot resolve host",13,10,0
host_empty db "host: no matching IPv4 address in reply",13,10,0
host_timeout db "host: DNS request timed out",13,10,0
host_failed db "host: cannot reach the DNS resolver",13,10,0

cmd_dhclient:
    cmp byte [si], 0
    jne .failure
    xor cx, cx
    sys SYS_DHCP
%ifdef CF_DHCP_LEASE
    test ax, ax
    jz ok
%endif
    cmp ax, -2
    jne .failure
.wait:
    sys SYS_YIELD
    mov cx, 1
    sys SYS_DHCP
    cmp ax, -2
    je .wait
    test ax, ax
    jz ok
.failure:
    say dhcp_error
    mov ax, 1
    ret

dhcp_error db "dhclient: no lease or network in use",13,10,0
%endmacro

%macro net_client_data 0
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
    imul dx, dx, byte 10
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

ping_localhost db "localhost",0
ping_gateway db "gateway",0
ping_our_host db "at286",0
ping_received db "16 bytes from ",0
ping_time db ": icmp_seq=",0
ping_elapsed_text db " time=",0
ping_suffix db " ms",13,10,0
ping_usage db "usage: ping [-c N] HOST",13,10,0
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
%ifdef CF_COMMAND_OVERLAYS
interface_list db "-l",0
%endif
interface_prefix db "ne0 inet ",0
route_prefix db "add default ",0
%ifdef CF_NETMASK
interface_netmask db "netmask ",0
interface_usage db "usage: ifconfig [-a | -l | lo0 | ne0 [inet ADDRESS [netmask MASK]]]",13,10,0
route_get_prefix db "get ",0
route_default_word db "default",0
route_missing db "route: route not found",13,10,0
route_usage db "usage: route [-n] get ADDRESS|default or route add default GATEWAY",13,10,0
%elifdef CF_COMMAND_OVERLAYS
interface_usage db "usage: ifconfig [-a | -l | lo0 | ne0]",13,10,0
%else
interface_usage db "usage: ifconfig [ne0 [inet ADDRESS]] or route add default GATEWAY",13,10,0
%endif
interface_error db "ne0: check console access, address and active network sessions",13,10,0
%endmacro

%macro net_client_overlay 0
%define cmd_ifconfig overlay_ifconfig
%define cmd_route overlay_route
%define cmd_ping overlay_ping
%define cmd_host overlay_host
%define cmd_dhclient overlay_dhclient
%define cmd_tftp overlay_tftp
net_config_commands
net_ping_command
net_lookup_commands
%include "tftp-user.inc"
net_client_data
%undef cmd_ifconfig
%undef cmd_route
%undef cmd_ping
%undef cmd_host
%undef cmd_dhclient
%undef cmd_tftp
%endmacro
