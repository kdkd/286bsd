overlay_traceroute:
    mov word [U(trace_max)], 30
    mov word [U(trace_count)], 3
.option:
    cmp word [si], '-n'
    jne .max
    cmp byte [si+2], ' '
    jne .usage
    add si, 2
    call skip_spaces
    jmp .option
.max:
    mov di, U(trace_max)
    mov bx, 64
    cmp word [si], '-m'
    je .number
    mov di, U(trace_count)
    mov bx, 3
    cmp word [si], '-q'
    jne .host
.number:
    cmp byte [si+2], ' '
    jne .usage
    add si, 2
    push di
    push bx
    call asm_number
    pop bx
    pop di
    jc .usage
    test ax, ax
    jz .usage
    cmp ax, bx
    ja .usage
    cmp byte [si], ' '
    jne .usage
    mov [di], ax
    call skip_spaces
    jmp .option
.host:
    cmp byte [si], 0
    je .usage
    mov [U(host_name)], si
    call read_ipv4
    jnc .address
    mov word [U(host_query)], 0
    mov word [U(host_query)+2], 0
    call host_lookup
    test ax, ax
    jnz .lookup_failed
    mov bx, [U(host_result)]
    mov dx, [U(host_result)+2]
.address:
    mov [U(trace_destination)], bx
    mov [U(trace_destination)+2], dx
    say trace_intro
    mov si, [U(host_name)]
    call print
    say trace_open
    mov si, U(trace_destination)
    call net_print_address
    say trace_limit
    mov ax, [U(trace_max)]
    call print_number
    say trace_hops
    mov word [U(trace_ttl)], 1
    mov word [U(trace_sequence)], 0
.hop:
    mov ax, [U(trace_ttl)]
    cmp ax, 10
    jae .hop_number
    call print_space
    mov ax, [U(trace_ttl)]
.hop_number:
    call print_number
    mov ax, [U(trace_count)]
    mov [U(trace_probes)], ax
    mov byte [U(trace_finish)], 0
    mov word [U(trace_last)], 0
    mov word [U(trace_last)+2], 0
.probe:
    inc word [U(trace_sequence)]
    mov si, [U(trace_sequence)]
    mov di, [U(trace_ttl)]
    mov bx, [U(trace_destination)]
    mov dx, [U(trace_destination)+2]
    mov cx, PING_OP_TRACE
    sys SYS_PING
    cmp ax, -4
    je .busy
    cmp ax, -1
    je .unreachable
    cmp ax, -2
    jne .reply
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
.reply:
    push ax
    test cx, cx
    jnz .router
    mov byte [U(trace_finish)], 1
    mov bx, [U(trace_destination)]
    mov dx, [U(trace_destination)+2]
.router:
    mov [U(trace_reply)], cl
    cmp bx, [U(trace_last)]
    jne .router_changed
    cmp dx, [U(trace_last)+2]
    je .elapsed
.router_changed:
    mov [U(trace_last)], bx
    mov [U(trace_last)+2], dx
    say trace_gap
    mov si, U(trace_last)
    call net_print_address
.elapsed:
    call print_space
    pop ax
    imul ax, ax, byte 10
    call print_number
    say trace_ms
    cmp byte [U(trace_reply)], 2
    jne .advance
    say trace_rejected
    cmp byte [U(trace_finish)], 0
    jne .advance
    mov byte [U(trace_finish)], 2
    jmp .advance
.timeout:
    say trace_missing
.advance:
    dec word [U(trace_probes)]
    jnz .probe
    say newline
    cmp byte [U(trace_finish)], 1
    je ok
    cmp byte [U(trace_finish)], 2
    je .failure
    inc word [U(trace_ttl)]
    mov ax, [U(trace_ttl)]
    cmp ax, [U(trace_max)]
    jbe .hop
    jmp .failure
.interrupt:
    mov cx, 4
    sys SYS_PING
    say newline
    mov ax, 130
    ret
.usage:
    say trace_usage
    mov ax, 2
    ret
.lookup_failed:
    say trace_unknown
    jmp .failure
.busy:
    say trace_busy
    jmp .failure
.unreachable:
    say trace_unreachable
.failure:
    mov ax, 1
    ret

trace_destination dd 0
trace_last dd 0
trace_max dw 0
trace_ttl dw 0
trace_count dw 0
trace_probes dw 0
trace_sequence dw 0
trace_finish db 0
trace_reply db 0
trace_intro db "traceroute to ",0
trace_open db " (",0
trace_limit db "), ",0
trace_hops db " hops max, ICMP echo probes",13,10,0
trace_gap db "  ",0
trace_ms db " ms",0
trace_missing db "  *",0
trace_rejected db " !",0
trace_usage db "usage: traceroute [-n] [-m HOPS] [-q PROBES] HOST",13,10,0
trace_unknown db "traceroute: cannot resolve host",13,10,0
trace_busy db "  traceroute: another ICMP probe is active",13,10,0
trace_unreachable db "  traceroute: destination unreachable",13,10,0
