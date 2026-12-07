overlay_inetd:
    cmp byte [si], 0
    je .all
    call shell_path_word
    jc .usage
    push si
    mov si, dx
    mov bx, U(inetd_names)
.find:
    mov di, [bx]
    test di, di
    jz .unknown
    call same
    je .found
    add bx, 4
    jmp .find
.unknown:
    pop si
    jmp .usage
.found:
    pop si
    mov di, bx
    xor cx, cx
    cmp byte [si], 0
    je .one
    push di
    call shell_path_word
    pop bx
    jc .usage
    cmp byte [si], 0
    jne .usage
    mov si, dx
    mov di, U(inetd_on)
    mov cx, 1
    call same
    je .change
    mov di, U(inetd_off)
    inc cx
    call same
    jne .usage
.change:
    mov di, bx
.one:
    mov bx, [di+2]
    sys SYS_INETD
    test ax, ax
    js .denied
    call .print
    jmp ok
.all:
    xor cx, cx
    sys SYS_INETD
    mov di, U(inetd_names)
.next:
    cmp word [di], 0
    je ok
    call .print
    add di, 4
    jmp .next
.print:
    push ax
    mov si, [di]
    call print
    mov al, ' '
    call print_char
    pop ax
    push ax
    mov si, U(inetd_on)
    test ax, [di+2]
    jz .state
    mov si, U(inetd_off)
.state:
    call print
    say newline
    pop ax
    ret
.denied:
    say inetd_denied
    mov ax, 1
    ret
.usage:
    say inetd_usage
    mov ax, 2
    ret

inetd_names:
    dw U(inetd_telnet_name), INETD_TELNET
    dw U(inetd_ftp_name), INETD_FTP
    dw U(inetd_http_name), INETD_HTTP
    dw U(inetd_tftp_name), INETD_TFTP
    dw 0
inetd_telnet_name db "telnet",0
inetd_ftp_name db "ftp",0
inetd_http_name db "http",0
inetd_tftp_name db "tftp",0
inetd_on db "on",0
inetd_off db "off",0
inetd_denied db "inetd: changes require the root console",13,10,0
inetd_usage db "usage: inetd [ftp|telnet|http|tftp [on|off]]",13,10,0
