%define BMP_HEADER_BYTES 54
%define BMP_PALETTE_BYTES (256*3)
bmp_header equ cc_source
bmp_palette equ bmp_header+BMP_HEADER_BYTES
bmp_row equ bmp_palette+BMP_PALETTE_BYTES

cmd_viewbmp:
    call editor_interactive
    jne .usage
    cmp byte [si], 0
    je .usage
    call resolve_path
    jc file_error
    mov word [U(bmp_available)], 0
    mov byte [U(bmp_buffered)], 0
    push si
    call stream_open
    pop si
    jnc .size
    call open_resolved
    jc file_error
    mov [U(bmp_current)], si
    mov [U(bmp_available)], cx
    mov byte [U(bmp_buffered)], 1
    xor dx, dx
.size:
    mov [U(bmp_size)], cx
    mov [U(bmp_size)+2], dx
    mov di, U(bmp_header)
    mov cx, BMP_HEADER_BYTES
    call bmp_take
    jc .invalid
    cmp word [U(bmp_header)], 'BM'
    jne .invalid
    cmp word [U(bmp_header)+12], 0
    jne .invalid
    cmp word [U(bmp_header)+14], 40
    jne .invalid
    cmp word [U(bmp_header)+16], 0
    jne .invalid
    cmp word [U(bmp_header)+20], 0
    jne .invalid
    mov ax, [U(bmp_header)+18]
    test ax, ax
    jz .invalid
    cmp ax, VGA_WIDTH
    ja .invalid
    mov [U(bmp_width)], ax
    add ax, 3
    and ax, 0xfffc
    mov [U(bmp_stride)], ax
    mov ax, [U(bmp_header)+22]
    mov dx, [U(bmp_header)+24]
    mov word [U(bmp_step)], -VGA_WIDTH
    test dx, dx
    jz .height
    cmp dx, -1
    jne .invalid
    neg ax
    mov word [U(bmp_step)], VGA_WIDTH
.height:
    test ax, ax
    jz .invalid
    cmp ax, VGA_HEIGHT
    ja .invalid
    mov [U(bmp_height)], ax
    cmp word [U(bmp_header)+26], 1
    jne .invalid
    cmp word [U(bmp_header)+28], 8
    jne .invalid
    mov ax, [U(bmp_header)+30]
    or ax, [U(bmp_header)+32]
    jnz .invalid
    cmp word [U(bmp_header)+48], 0
    jne .invalid
    mov ax, [U(bmp_header)+46]
    test ax, ax
    jnz .colors
    mov ax, 256
.colors:
    cmp ax, 256
    ja .invalid
    mov [U(bmp_colors)], ax
    shl ax, 2
    add ax, BMP_HEADER_BYTES
    mov cx, [U(bmp_header)+10]
    sub cx, ax
    jb .invalid
    mov [U(bmp_skip)], cx
    mov ax, [U(bmp_height)]
    mul word [U(bmp_stride)]
    add ax, [U(bmp_header)+10]
    adc dx, 0
    cmp dx, [U(bmp_size)+2]
    ja .invalid
    jb .palette
    cmp ax, [U(bmp_size)]
    ja .invalid
.palette:
    mov di, U(bmp_palette)
    xor ax, ax
    mov cx, BMP_PALETTE_BYTES/2
    rep stosw
    mov di, U(bmp_palette)
.color:
    push di
    mov di, U(bmp_row)
    mov cx, 4
    call bmp_take
    pop di
    jc .invalid
    mov al, [U(bmp_row)+2]
    mov ah, [U(bmp_row)+1]
    stosw
    mov al, [U(bmp_row)]
    stosb
    dec word [U(bmp_colors)]
    jnz .color
    mov cx, [U(bmp_skip)]
    xor di, di                 ; skip padding before the pixel array
    call bmp_take
    jc .invalid
    mov ax, VGA_HEIGHT
    sub ax, [U(bmp_height)]
    shr ax, 1
    cmp word [U(bmp_step)], 0
    jg .top
    add ax, [U(bmp_height)]
    dec ax
.top:
    imul ax, ax, VGA_WIDTH
    mov cx, VGA_WIDTH
    sub cx, [U(bmp_width)]
    shr cx, 1
    add ax, cx
    mov [U(bmp_offset)], ax
    mov bx, VGA_ENTER
    sys SYS_VGA
    test ax, ax
    jnz .unavailable
    mov bx, VGA_PALETTE
    mov dx, U(bmp_palette)
    sys SYS_VGA
    test ax, ax
    jnz .restore_error
.row:
    mov di, U(bmp_row)
    mov cx, [U(bmp_stride)]
    call bmp_take
    jc .restore_error
    mov bx, VGA_WRITE
    mov dx, U(bmp_row)
    mov cx, [U(bmp_width)]
    mov si, [U(bmp_offset)]
    sys SYS_VGA
    test ax, ax
    jnz .restore_error
    mov ax, [U(bmp_step)]
    add [U(bmp_offset)], ax
    dec word [U(bmp_height)]
    jnz .row
    mov bx, VGA_PRESENT
    sys SYS_VGA
    test ax, ax
    jnz .restore_error
.wait:
    call readkey
    test al, al
    jnz .key
    sys SYS_TTY_PAUSE
    jmp .wait
.key:
    cmp byte [U(after_cr)], 0
    je .leave
    mov byte [U(after_cr)], 0
    cmp al, 10
    je .wait
.leave:
    mov bx, VGA_LEAVE
    sys SYS_VGA
    jmp ok
.restore_error:
    mov bx, VGA_LEAVE
    sys SYS_VGA
.invalid:
    say bmp_invalid
    mov ax, 1
    ret
.unavailable:
    say bmp_unavailable
    mov ax, 1
    ret
.usage:
    say bmp_usage
    mov ax, 2
    ret

; Copy exactly CX stream bytes to DI, or discard them when DI is zero.
bmp_take:
    test cx, cx
    jz .done
.next:
    cmp word [U(bmp_available)], 0
    jne .ready
    cmp byte [U(bmp_buffered)], 0
    jne .failed
    push di
    push cx
    call [U(stream_read)]
    mov [U(bmp_current)], si
    mov [U(bmp_available)], cx
    pop cx
    pop di
    jc .failed
    cmp word [U(bmp_available)], 0
    je .failed
.ready:
    mov dx, cx
    cmp cx, [U(bmp_available)]
    jbe .count
    mov cx, [U(bmp_available)]
.count:
    sub dx, cx
    sub [U(bmp_available)], cx
    mov si, [U(bmp_current)]
    test di, di
    jz .skip
    rep movsb
    jmp .advance
.skip:
    add si, cx
.advance:
    mov [U(bmp_current)], si
    mov cx, dx
    jcxz .done
    jmp .next
.done:
    clc
    ret
.failed:
    stc
    ret

bmp_size dd 0
bmp_current dw 0
bmp_available dw 0
bmp_width dw 0
bmp_height dw 0
bmp_stride dw 0
bmp_colors dw 0
bmp_skip dw 0
bmp_offset dw 0
bmp_step dw 0
bmp_buffered db 0
bmp_usage db "usage: viewbmp FILE",13,10,0
bmp_invalid db "viewbmp: expected an uncompressed 8-bit BMP up to 320x200",13,10,0
bmp_unavailable db "viewbmp: requires the local color VGA console",13,10,0
