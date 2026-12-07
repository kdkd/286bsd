telnet_offer:
    mov si, telnet_options
    mov cx, 6
    jmp telnet_emit

telnet_ttype_request:
    mov si, telnet_ttype_send
    mov cx, 6
telnet_emit:
    lodsb
    call net_put_byte
    jc .done
    loop telnet_emit
.done:
    ret

telnet_subneg:
    mov al, [bp+iac_data]
    cmp al, 31
    je .naws
    cmp al, 24
    jne .done
    cmp byte [bp+iac_count], 3
    jb .done
    cmp byte [bp+iac_data+1], 0
    jne .done
    mov cl, [bp+iac_count]
    xor ch, ch
    sub cx, 2
    cmp cx, TERM_NAME_MAX
    jbe .type
    mov cx, TERM_NAME_MAX
.type:
    xor si, si
.char:
    mov al, [bp+si+iac_data+2]
    cmp al, 33
    jb .terminate
    cmp al, 126
    ja .terminate
    mov [bp+si+term_type], al
    inc si
    loop .char
.terminate:
    mov byte [bp+si+term_type], 0
.done:
    ret
.naws:
    cmp byte [bp+iac_count], 5
    jne .done
    mov ax, [bp+iac_data+1]
    xchg al, ah
    mov dx, [bp+iac_data+3]
    xchg dl, dh
    test ax, ax
    jz .height
    cmp ax, 512
    ja .height
    mov [bp+term_columns], ax
.height:
    test dx, dx
    jz .done
    cmp dx, 512
    ja .done
    mov [bp+term_rows], dx
    ret

proc_termsize:
    call tty_size
    mov [bp+F_DX], cx
    jmp sys_return

; BX is the process slot. Return columns in AX and rows in CX.
tty_size:
    call get_tty
    mov ax, 80
    mov cx, 25
%ifndef NO_NIC
    test dl, dl
    jz .store
    push bp
    call net_session
    mov cx, 24
    cmp word [bp+term_columns], 0
    je .height
    mov ax, [bp+term_columns]
.height:
    cmp word [bp+term_rows], 0
    je .restore
    mov cx, [bp+term_rows]
.restore:
    pop bp
.store:
%endif
    ret

proc_termname:
    mov di, [bp+F_DX]
    mov ax, [user_sizes+bx]
    sub ax, TERM_NAME_MAX+1
    cmp di, ax
    ja syscall.invalid
    mov es, [user_alias+bx]
    call tty_copy_termname
    xor ax, ax
    jmp sys_return

tty_copy_termname:
    call get_tty
    mov si, terminal_console
%ifndef NO_NIC
    test dl, dl
    jz .copy
    mov si, terminal_default
    push bp
    call net_session
    cmp byte [bp+term_type], 0
    je .restore
    lea si, [bp+term_type]
    pop bp
.copy_session:
    ss lodsb
    stosb
    test al, al
    jnz .copy_session
    jmp .done
.restore:
    pop bp
%endif
.copy:
    lodsb
    stosb
    test al, al
    jnz .copy
.done:
    ret

telnet_options db 255,253,31,255,253,24
telnet_ttype_send db 255,250,24,1,255,240
terminal_default db "vt100",0
terminal_console db "cons25",0
