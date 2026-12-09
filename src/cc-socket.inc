cc_inline_builtin cc_socket_expression, cc_socket_code, CC_ARGS_NNN
cc_inline_builtin cc_resolve_expression, cc_resolve_code, CC_ARGS_PP
cc_inline_builtin cc_bind_expression, cc_bind_code, CC_ARGS_NPN
cc_inline_builtin cc_connect_expression, cc_connect_code, CC_ARGS_NPN
cc_inline_builtin cc_poll_expression, cc_poll_code, CC_ARGS_PNN
cc_inline_builtin cc_shutdown_expression, cc_shutdown_code, CC_ARGS_NN
cc_inline_builtin cc_listen_expression, cc_listen_code, CC_ARGS_NN
cc_inline_builtin cc_accept_expression, cc_accept_code, CC_ARGS_NPP
cc_inline_builtin cc_sendto_expression, cc_sendto_code, CC_ARGS_NPNNPN
cc_inline_builtin cc_recvfrom_expression, cc_recvfrom_code, CC_ARGS_NPNNPP
cc_resolve_code:
    db .end-.first
.first:
    pop dx
    pop si
    sys SYS_RESOLVE
.end:

%macro cc_udp_syscall 3
%1:
    db %%end-%%entry
%%entry:
%if %2 = SYS_SENDTO
    sys SYS_TICKS
    push ax
%%retry:
    mov dx, sp
    inc dx
    inc dx
%else
%%retry:
    mov dx, sp
%endif
    sys %2
%if %3 = 12
    cmp ax, -2
    jne %%return
    mov bx, sp
%if %2 = SYS_SENDTO
    test byte [ss:bx+6], 0x80
%else
    test byte [ss:bx+4], 0x80
%endif
    jnz %%return
%if %2 = SYS_SENDTO
    sys SYS_TICKS
    mov bx, sp
    sub ax, [ss:bx]
    cmp ax, 200
    jb %%yield
    mov ax, -2
    jmp %%return
%endif
%%yield:
    sys SYS_YIELD
    jmp %%retry
%%return:
%endif
%if %2 = SYS_SENDTO
    add sp, %3+2
%else
    add sp, %3
%endif
%%end:
%endmacro

cc_udp_syscall cc_socket_code, SYS_SOCKET, 6
cc_udp_syscall cc_bind_code, SYS_BIND, 6
cc_udp_syscall cc_sendto_code, SYS_SENDTO, 12
cc_udp_syscall cc_recvfrom_code, SYS_RECVFROM, 12
cc_udp_syscall cc_connect_code, SYS_CONNECT, 6
cc_udp_syscall cc_accept_code, SYS_ACCEPT, 6

cc_poll_code:
    db .end-.entry
.entry:
    sys SYS_TICKS
    push ax
    mov dx, sp
    sys SYS_POLL
    add sp, 8
.end:

%macro cc_fd_value_syscall 2
%1:
    db %%end-%%entry
%%entry:
    pop dx
    pop bx
    sys %2
%%end:
%endmacro
cc_fd_value_syscall cc_shutdown_code, SYS_SHUTDOWN
cc_fd_value_syscall cc_listen_code, SYS_LISTEN

