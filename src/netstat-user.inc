%ifdef CF_NATIVE_SOCKETS
overlay_netstat:
%else
cmd_netstat:
%endif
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
    sys SYS_NETSTAT
    ret
.usage:
    say netstat_usage
    mov ax, 1
    ret

netstat_include db "-i",0
netstat_all db "-an",0
netstat_routes db "-rn",0
netstat_usage db "usage: netstat [-i | -rn]",13,10,0
