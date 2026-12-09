%ifdef CF_COMMAND_OVERLAYS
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
%ifdef CF_NATIVE_SOCKETS
    jne .statistics
%else
    jne .usage
%endif
    mov bx, 2
.show:
    sys SYS_NETSTAT
    ret
%ifdef CF_NATIVE_SOCKETS
.statistics:
    mov di, U(netstat_stats)
    call same
    jne .usage
    mov bx, 3
    jmp .show
%endif
.usage:
    say netstat_usage
    mov ax, 1
    ret

netstat_include db "-i",0
netstat_all db "-an",0
netstat_routes db "-rn",0
%ifdef CF_NATIVE_SOCKETS
netstat_stats db "-s",0
netstat_usage db "usage: netstat [-i | -rn | -s]",13,10,0
%else
netstat_usage db "usage: netstat [-i | -rn]",13,10,0
%endif
