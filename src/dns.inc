; One IPv4 A lookup at a time over UDP. The matching question and source
; identify a reply. Only records for the queried owner supply an address.
%assign DNS_PACKET UDP+8
%assign DNS_SERVER_WIRE 53 << 8
%define DNS_PENDING 1
%define DNS_ANSWER 2
%define DNS_EMPTY 3
%define DNS_TIMEOUT 4

%ifdef NO_NIC
proc_dns:
    jmp syscall.invalid
dns_poll:
    ret

%macro dns_bss 0
dns_owner resw 1
dns_status resb 1
%endmacro
%else
proc_dns:
    cmp bx, 2*TTY_COUNT
    jae syscall.invalid
    cmp byte [nic_present], 0
    je syscall.invalid
    mov cx, [bp+F_CX]
    test cx, cx
    jz .poll
    cmp byte [dns_status], 0
    jne .busy
    cmp cx, 7
    jb syscall.invalid
    cmp cx, DNS_NAME_BYTES+4
    ja syscall.invalid
    mov si, [bp+F_DX]
    mov ax, si
    add ax, cx
    jc syscall.invalid
    cmp ax, [user_sizes+bx]
    ja syscall.invalid
    push bx
    mov ax, [user_alias+bx]
    push ds
    push es
    mov ds, ax
    mov di, dns_server
    movsw
    movsw
    sub cx, 4
    push ss
    pop es
    mov di, DNS_NAME_OFFSET
    rep movsb
    pop es
    pop ds
    pop bx
    cmp byte [ss:di-1], 0
    jne syscall.invalid
    sub di, DNS_NAME_OFFSET
    mov [dns_length], di
    mov ax, [dns_server]
    mov dx, [dns_server+2]
    test ax, ax
    jnz .resolver
    test dx, dx
    jnz .resolver
.default_resolver:
    mov ax, [resolver_ip]
    mov dx, [resolver_ip+2]
    mov [dns_server], ax
    mov [dns_server+2], dx
.resolver:
    cmp al, 0
    je syscall.invalid
    cmp al, 127
    je syscall.invalid
    cmp al, 224
    jae syscall.invalid
%ifdef CF_NETMASK
    call ipv4_next_hop
    jc syscall.invalid
%else
    cmp ax, [local_ip]
    jne .gateway
    cmp dl, [local_ip+2]
    je .next_hop
.gateway:
    mov ax, [gateway_ip]
    mov dx, [gateway_ip+2]
    test ax, ax
    jz syscall.invalid
.next_hop:
    cmp dh, 0
    je syscall.invalid
    cmp dh, 255
    je syscall.invalid
%endif
    mov [dns_hop], ax
    mov [dns_hop+2], dx
    mov [dns_owner], bx
%ifdef CF_NATIVE_SOCKETS
    mov byte [dns_hops], 0
%endif
    mov ax, [ticks]
    mov [dns_started], ax
    add [dns_id], ax
    inc word [dns_id]
    mov word [dns_retry_at], 0
    mov byte [dns_status], DNS_PENDING
    jmp .waiting
.poll:
    cmp bx, [dns_owner]
    jne syscall.invalid
    mov al, [dns_status]
    cmp al, DNS_PENDING
    je .waiting
    cmp al, DNS_ANSWER
    je .answer
    cmp al, DNS_EMPTY
    je .empty
    cmp al, DNS_TIMEOUT
    jne syscall.invalid
    mov ax, -3
    jmp .finish
.empty:
    mov ax, -5
    jmp .finish
.answer:
    mov di, [bp+F_DX]
    mov ax, [user_sizes+bx]
    sub ax, 4
    cmp di, ax
    ja .bad_output
    mov es, [user_alias+bx]
    mov si, dns_result
    movsw
    movsw
    xor ax, ax
    jmp .finish
.bad_output:
    mov ax, -1
.finish:
    mov byte [dns_status], 0
    jmp sys_return
.waiting:
%ifdef CF_NATIVE_SOCKETS
    cmp word [bp+F_AX], SYS_RESOLVE
    je syscall.retry
%endif
    mov ax, -2
    jmp sys_return
.busy:
    mov ax, -4
    jmp sys_return

%ifdef CF_NATIVE_SOCKETS
; Native resolve takes a text name in SI and a four-byte address buffer
; in DX. While it sleeps, the existing DNS poller owns the wire query.
proc_resolve:
    cmp bx, 2*TTY_COUNT
    jb syscall.invalid
    cmp word [bp+F_DX], 0
    je syscall.invalid
    mov cx, 4
    call vfs_user_span
    jc syscall.invalid
    cmp byte [dns_status], 0
    je .parse
    cmp bx, [dns_owner]
    je proc_dns.poll
.parse:
    mov si, [bp+F_SI]
    mov cx, [user_sizes+bx]
    test si, si
    jz syscall.invalid
    sub cx, si
    jbe syscall.invalid
    push di
    call dns_encode_host
    pop di
    jc syscall.invalid
    push cx
    call dns_numeric_host
    pop cx
    jc .lookup
    mov si, dns_native_addr
    movsw
    movsw
    xor ax, ax
    jmp sys_return
.lookup:
    cmp byte [nic_present], 0
    je syscall.invalid
    cmp byte [dns_status], 0
    jne proc_dns.busy
    mov [dns_length], cx
    push ss
    pop es
    mov si, dns_native_name
    mov di, DNS_NAME_OFFSET
    rep movsb
    jmp proc_dns.default_resolver

; Encode a bounded NUL-terminated DNS name from ES:SI into kernel scratch.
; Preserve BX (the process index) and ES (its memory alias).
dns_encode_host:
    mov di, dns_native_name
.label:
    mov dx, di
    inc di
.character:
    jcxz .invalid
    dec cx
    mov al, [es:si]
    inc si
    test al, al
    jz .end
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
    cmp di, dns_native_name+DNS_NAME_BYTES-1
    jae .invalid
    mov [di], al
    inc di
    jmp .character
.dot:
    call .size
    jz .invalid
    jcxz .invalid
    cmp byte [es:si], 0
    je .terminate
    cmp di, dns_native_name+DNS_NAME_BYTES-2
    jae .invalid
    jmp .label
.end:
    call .size
    jz .invalid
.terminate:
    mov byte [di], 0
    mov cx, di
    sub cx, dns_native_name-1
    clc
    ret
.size:
    mov ax, di
    sub ax, dx
    dec ax
    xchg bx, dx
    mov [bx], al
    xchg bx, dx
    ret
.invalid:
    stc
    ret

; If all four labels are decimal octets, return the address without DNS.
dns_numeric_host:
    push di
    mov si, dns_native_name
    mov di, dns_native_addr
    mov ch, 4
.label:
    lodsb
    test al, al
    jz .name
    cmp al, 3
    ja .name
    mov cl, al
    xor dx, dx
.digit:
    lodsb
    sub al, '0'
    cmp al, 9
    ja .name
    xor ah, ah
    imul dx, dx, 10
    add dx, ax
    dec cl
    jnz .digit
    cmp dx, 255
    ja .name
    mov [di], dl
    inc di
    dec ch
    jnz .label
    cmp byte [si], 0
    jne .name
    pop di
    clc
    ret
.name:
    pop di
    stc
    ret

dns_cancel_worker:
    cmp bx, [dns_owner]
    jne .done
    mov byte [dns_status], 0
.done:
    ret
%endif

; The poller shares ARP's single-entry cache with ping. It retransmits
; from the cached next-hop address whenever an earlier packet was lost.
dns_poll:
    cmp byte [dns_status], DNS_PENDING
    jne .done
    mov ax, [ticks]
    sub ax, [dns_started]
    cmp ax, 300
    jae .timeout
    cmp ax, [dns_retry_at]
    jb .done
    add ax, 50
    mov [dns_retry_at], ax
    cmp byte [arp_cached], 0
    je .arp
    mov ax, [arp_cached_ip]
    cmp ax, [dns_hop]
    jne .arp
    mov ax, [arp_cached_ip+2]
    cmp ax, [dns_hop+2]
    jne .arp
    mov si, arp_cached_mac
    call ethernet_reply
    mov cx, [dns_length]
    add cx, 24                 ; UDP header, DNS header, QTYPE and QCLASS
    mov si, dns_server
    call make_icmp_header
    mov byte [tx_packet+IP+9], 17
    mov ax, DNS_WIRE
    stosw
    mov ax, DNS_SERVER_WIRE
    stosw
    mov ax, cx
    xchg al, ah
    stosw
    xor ax, ax
    stosw                      ; the IPv4 UDP checksum is optional
    mov ax, [dns_id]
    stosw
    mov ax, 1                  ; recursion desired
    stosw
    mov ax, 0x0100             ; QDCOUNT = 1
    stosw
    xor ax, ax
    stosw
    stosw
    stosw
    mov si, DNS_NAME_OFFSET
    mov cx, [dns_length]
    push ds
    push ss
    pop ds
    rep movsb
    pop ds
    mov ax, 0x0100             ; A / IN
    stosw
    stosw
    jmp send_udp
.arp:
    mov si, dns_hop
    jmp arp_request
.timeout:
    mov byte [dns_status], DNS_TIMEOUT
.done:
    ret

; Match the resolver, query ID, and echoed wire question before reading RRs.
; Bounds in BX denote the first byte beyond this UDP datagram.
dns_input:
    cmp byte [dns_status], DNS_PENDING
    jne .done
    cmp word [rx_packet+UDP], DNS_SERVER_WIRE
    jne .done
    cmp cx, 20
    jb .done
    cmp cx, 520
    ja .done
    mov ax, [rx_packet+IP+12]
    cmp ax, [dns_server]
    jne .done
    mov ax, [rx_packet+IP+14]
    cmp ax, [dns_server+2]
    jne .done
    mov ax, [dns_id]
    cmp ax, [rx_packet+DNS_PACKET]
    jne .done
    mov ax, [rx_packet+DNS_PACKET+2]
    and al, 0xfa               ; response, standard opcode, complete message
    cmp al, 0x80
    jne .done
    cmp word [rx_packet+DNS_PACKET+4], 0x0100
    jne .done
    mov bx, rx_packet+UDP
    add bx, cx
    mov si, rx_packet+DNS_PACKET+12
    mov dx, si
    add dx, [dns_length]
    add dx, 4
    cmp dx, bx
    ja .done
    call dns_question_matches
    jne .done
    cmp word [si], 0x0100
    jne .done
    cmp word [si+2], 0x0100
    jne .done
    add si, 4
    test byte [rx_packet+DNS_PACKET+3], 15
    jnz .empty
%ifdef CF_NATIVE_SOCKETS
    jmp dns_answer_scan
.done:
    ret
.empty:
    mov byte [dns_status], DNS_EMPTY
    ret
%include "dns-answer.inc"
%else
    mov dx, [rx_packet+DNS_PACKET+6]
    xchg dl, dh
.record:
    test dx, dx
    jz .empty
    dec dx
    call dns_owner_name
    jc .done
    mov di, si
    add di, 10
    cmp di, bx
    ja .done
    mov cx, [si+8]
    xchg cl, ch
    add di, cx
    jc .done
    cmp di, bx
    ja .done
    test al, al
    jz .next
    cmp cx, 4
    jne .next
    cmp word [si], 0x0100
    jne .next
    cmp word [si+2], 0x0100
    jne .next
    mov ax, [si+10]
    mov [dns_result], ax
    mov ax, [si+12]
    mov [dns_result+2], ax
    mov byte [dns_status], DNS_ANSWER
.done:
    ret
.next:
    mov si, di
    jmp .record
.empty:
    mov byte [dns_status], DNS_EMPTY
    ret

; Skip the owner wire name safely. AL is nonzero when its name is the
; queried name verbatim, or compressed as a pointer to the question.
dns_owner_name:
    mov di, si
    add di, [dns_length]
    cmp di, bx
    ja .skip
    push si
    call dns_question_matches
    pop si
    jne .skip
    add si, [dns_length]
    mov al, 1
    clc
    ret
.skip:
    mov di, si
    add di, 2
    cmp di, bx
    ja .label
    cmp word [si], 0x0cc0
    jne .label
    add si, 2
    mov al, 1
    clc
    ret
.label:
    cmp si, bx
    jae .bad
    lodsb
    test al, al
    jz .other
    cmp al, 63
    jbe .advance
    cmp al, 0xc0
    jb .bad
    cmp si, bx
    jae .bad
    inc si
.other:
    xor al, al
    ret
.advance:
    xor ah, ah
    add si, ax
    jmp .label
.bad:
    stc
    ret
%endif

; Compare the received name to the question saved on the kernel stack segment.
dns_question_matches:
    push es
    push ss
    pop es
    mov di, DNS_NAME_OFFSET
    mov cx, [dns_length]
    repe cmpsb
    pop es
    ret

%macro dns_bss 0
dns_server resd 1
dns_hop resd 1
dns_result resd 1
dns_length resw 1
dns_owner resw 1
dns_id resw 1
dns_started resw 1
dns_retry_at resw 1
dns_status resb 1
%ifdef CF_NATIVE_SOCKETS
; The resolver copies this syscall's name to SS before it can poll the NIC.
dns_native_name equ rx_packet
dns_native_addr resd 1
dns_answer_bss
%endif
%endmacro
%endif
