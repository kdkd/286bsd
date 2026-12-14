; CL counts requests, CH counts replies, and SI points to the host.
overlay_ping_summary:
    xor ax, ax
    test ch, ch
    jnz .status
    inc ax
.status:
    push ax
    push cx
    push si
    say ping_summary_start
    pop si
    call print
    say ping_summary_heading
    pop ax
    push ax
    xor ah, ah
    call print_number
    say ping_summary_sent
    pop ax
    push ax
    mov al, ah
    xor ah, ah
    call print_number
    say ping_summary_received
    pop ax
    xor bx, bx
    mov bl, al
    sub al, ah
    xor ah, ah
    imul ax, ax, byte 100
    xor dx, dx
    div bx
    call print_number
    say ping_summary_loss
    pop ax
    ret

ping_summary_start db 13,10,"--- ",0
ping_summary_heading db " ping statistics ---",13,10,0
ping_summary_sent db " packets transmitted, ",0
ping_summary_received db " packets received, ",0
ping_summary_loss db "% packet loss",13,10,0
