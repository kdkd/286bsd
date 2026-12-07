cc_socket_expression:
    push word U(cc_socket_code)
    call cc_fd_begin_number
    jc cc_fd_error
    call cc_fd_next_number
    jc cc_fd_error
    jmp cc_socket_number

cc_resolve_expression:
    push word U(cc_resolve_code)
    call cc_fd_begin_pointer
    jc cc_fd_error
    call cc_fd_next_pointer
    jc cc_fd_error
    jmp cc_inline_call

cc_resolve_code:
    db .end-.first
.first:
    pop dx
    pop si
    sys SYS_RESOLVE
.end:

cc_bind_expression:
    push word U(cc_bind_code)
    jmp cc_socket_address
cc_connect_expression:
    push word U(cc_connect_code)
cc_socket_address:
    call cc_fd_begin_number
    jc cc_fd_error
    call cc_fd_next_pointer
    jc cc_fd_error
cc_socket_number:
    call cc_fd_next_number
    jc cc_fd_error
    jmp cc_inline_call

cc_poll_expression:
    push word U(cc_poll_code)
    mov bx, U(token_lparen)
    call cc_token
    jc cc_fd_error
    call cc_fd_pointer_arg
    jc cc_fd_error
    call cc_fd_next_number
    jc cc_fd_error
    jmp cc_socket_number

cc_shutdown_expression:
    push word U(cc_shutdown_code)
    jmp cc_socket_value
cc_listen_expression:
    push word U(cc_listen_code)
cc_socket_value:
    call cc_fd_begin_number
    jc cc_fd_error
    jmp cc_socket_number

cc_accept_expression:
    push word U(cc_accept_code)
    call cc_fd_begin_number
    jc cc_fd_error
    call cc_fd_next_pointer
    jc cc_fd_error
    jmp cc_socket_peer_length

cc_sendto_expression:
    mov ax, U(cc_sendto_code)
    jmp cc_udp_expression
cc_recvfrom_expression:
    mov ax, U(cc_recvfrom_code)
cc_udp_expression:
    push ax
    call cc_fd_begin_number
    jc cc_fd_error
    call cc_fd_next_pointer
    jc cc_fd_error
    call cc_fd_next_number
    jc cc_fd_error
    call cc_fd_next_number
    jc cc_fd_error
    call cc_fd_next_pointer
    jc cc_fd_error
    mov bx, sp
    cmp word [ss:bx], U(cc_recvfrom_code)
    jne cc_socket_number
cc_socket_peer_length:
    call cc_fd_next_pointer
    jc cc_fd_error
    jmp cc_inline_call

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

