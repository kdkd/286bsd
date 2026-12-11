%include "worker-socket.inc"

%ifdef CF_NATIVE_SOCKETS
cc_resolve_code:
    db .end-.first
.first:
    pop dx
    pop si
    sys SYS_RESOLVE
.end:

%macro cc_socket_call 3
%1:
    db %%end-%%entry
%%entry:
    worker_socket_call %2
%if %2 = SYS_SENDTO
    add sp, %3+2
%else
    add sp, %3
%endif
%%end:
%endmacro

cc_socket_call cc_socket_code, SYS_SOCKET, 6
cc_socket_call cc_bind_code, SYS_BIND, 6
cc_socket_call cc_sendto_code, SYS_SENDTO, 12
cc_socket_call cc_recvfrom_code, SYS_RECVFROM, 12
cc_socket_call cc_connect_code, SYS_CONNECT, 6
cc_socket_call cc_accept_code, SYS_ACCEPT, 6
%endif

cc_poll_code:
    db .end-.entry
.entry:
    worker_poll_call
    add sp, 8
.end:

%ifdef CF_NATIVE_SOCKETS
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
%endif

