; The caller pushes the argument words in source order. Sendto leaves an
; extra tick word on the stack for the caller to discard with the arguments.
%macro worker_socket_call 1
%if %1 = SYS_SENDTO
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
    sys %1
%if %1 = SYS_SENDTO || %1 = SYS_RECVFROM
    cmp ax, -2
    jne %%return
    mov bx, sp
%if %1 = SYS_SENDTO
    test byte [ss:bx+6], 0x80   ; MSG_DONTWAIT, past the saved tick word.
%else
    test byte [ss:bx+4], 0x80
%endif
    jnz %%return
%if %1 = SYS_SENDTO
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
%endmacro

%macro worker_poll_call 0
    sys SYS_TICKS
    push ax
    mov dx, sp
    sys SYS_POLL
%endmacro
