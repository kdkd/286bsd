bits 16
cpu 286
org 0x100

    mov ax, 0x3567
    int 0x21
    mov ax, es
    or ax, bx
    jz no_manager
    mov si, signature
    mov di, 0x0a
    mov cx, 8
    cld
    repe cmpsb
    jne no_manager

    mov ah, 0x40
    int 0x67
    test ah, ah
    jnz query_error
    mov ah, 0x46
    int 0x67
    test ah, ah
    jnz query_error
    mov [version], al
    mov ah, 0x42
    int 0x67
    test ah, ah
    jnz query_error
    mov [free_pages], bx
    mov [total_pages], dx

    mov dx, version_message
    call print
    mov dl, [version]
    shr dl, 4
    call hex_digit
    mov dl, '.'
    call putc
    mov dl, [version]
    and dl, 15
    call hex_digit
    mov dx, pages_message
    call print
    mov ax, [free_pages]
    call decimal
    mov dl, '/'
    call putc
    mov ax, [total_pages]
    call decimal
    mov dx, frame_message
    call print

    mov ah, 0x41
    int 0x67
    test ah, ah
    jnz .no_frame
    test bx, bx
    jz .no_frame
    mov cx, 4
.nibble:
    rol bx, 4
    mov dl, bl
    and dl, 15
    call hex_digit
    loop .nibble
    mov dx, frame_suffix
    jmp short .end
.no_frame:
    mov dx, frame_unavailable
.end:
    call print
    mov ax, 0x4c00
    int 0x21

no_manager:
    mov dx, missing_message
    call print
    mov ax, 0x4c01
    int 0x21

query_error:
    mov dx, query_message
    call print
    mov ax, 0x4c02
    int 0x21

decimal:
    mov bx, 10
    xor cx, cx
.divide:
    xor dx, dx
    div bx
    push dx
    inc cx
    test ax, ax
    jnz .divide
.digit:
    pop dx
    call hex_digit
    loop .digit
    ret

hex_digit:
    add dl, '0'
    cmp dl, '9'
    jbe putc
    add dl, 'A'-'9'-1
putc:
    mov ah, 0x02
    int 0x21
    ret

print:
    mov ah, 0x09
    int 0x21
    ret

signature db "EMMXXXX0"
version db 0
free_pages dw 0
total_pages dw 0
version_message db "EMS version $"
pages_message db 13,10,"Free/total 16 KiB pages: $"
frame_message db 13,10,"Page frame: $"
frame_suffix db ":0000",13,10,"$"
frame_unavailable db "unavailable",13,10,"$"
missing_message db "No DOS EMS manager detected.",13,10,"$"
query_message db "The DOS EMS manager returned an error.",13,10,"$"
