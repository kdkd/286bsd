; BL is a byte after ESC, DI is the current VGA byte position, ES is VIDEO.
vga_ansi:
    cmp byte [VGA_STATE(vga_escape)], 1
    jne .csi
    mov byte [VGA_STATE(vga_escape)], 0
    cmp bl, '['
    jne .done
    mov byte [VGA_STATE(vga_escape)], 2
    xor ax, ax
    mov [VGA_STATE(vga_param)], ax
    mov [VGA_STATE(vga_second)], ax
    mov [VGA_STATE(vga_field)], al
.done:
    ret
.csi:
    cmp bl, ';'
    jne .digit
    mov byte [VGA_STATE(vga_field)], 1
    ret
.digit:
    mov al, bl
    sub al, '0'
    cmp al, 9
    ja .command
    xor ah, ah
%ifdef NO_NIC
    lea si, [bp+vga_param]
%else
    mov si, vga_param
%endif
    cmp byte [VGA_STATE(vga_field)], 0
    je .accumulate
    add si, 2
.accumulate:
    mov cx, [si]
    cmp cx, 25
    ja .done
    imul cx, cx, 10
    add cx, ax
    mov [si], cx
    ret
.command:
    mov byte [VGA_STATE(vga_escape)], 0
    mov cx, [VGA_STATE(vga_param)]
    cmp bl, 'm'
    je .color
    cmp bl, 'J'
    je .display
    cmp bl, 'K'
    je .line
    cmp bl, 's'
    je .save
    cmp bl, 'u'
    je .restore
    test cx, cx
    jnz .coordinate
    inc cx
.coordinate:
    mov ax, di
    xor dx, dx
    mov si, 160
    div si                     ; AX row, DX column in bytes
    cmp bl, 'H'
    je .position
    cmp bl, 'f'
    je .position
    cmp bl, 'A'
    je .up
    cmp bl, 'B'
    je .down
    cmp bl, 'C'
    je .right
    cmp bl, 'D'
    jne .done
    shl cx, 1
    sub dx, cx
    jnc .compose
    xor dx, dx
    jmp .compose
.right:
    shl cx, 1
    add dx, cx
    jmp .compose
.up:
    sub ax, cx
    jnc .compose
    xor ax, ax
    jmp .compose
.down:
    add ax, cx
    jmp .compose
.position:
    mov ax, cx
    dec ax
    mov dx, [VGA_STATE(vga_second)]
    test dx, dx
    jz .compose
    dec dx
    shl dx, 1
.compose:
    cmp ax, 24
    jbe .row_ok
    mov ax, 24
.row_ok:
    cmp dx, 158
    jbe .col_ok
    mov dx, 158
.col_ok:
    imul di, ax, 160
    add di, dx
    ret
.save:
    mov [VGA_STATE(vga_saved)], di
    ret
.restore:
    mov di, [VGA_STATE(vga_saved)]
    ret
.display:
    mov dx, 4000
    cmp cx, 2
    je .whole_screen
    cmp cx, 1
    je .cursor_prefix
    cmp cx, 0
    jne .done
    mov cx, dx
    sub cx, di
    jmp .fill
.whole_screen:
    push di
    xor di, di
    mov cx, dx
    jmp .erase
.cursor_prefix:
    push di
    mov cx, di
    add cx, 2
    xor di, di
    jmp .erase
.line:
    push cx
    mov ax, di
    xor dx, dx
    mov cx, 160
    div cx
    pop cx
    cmp cx, 2
    je .whole_line
    cmp cx, 1
    je .line_prefix
    cmp cx, 0
    jne .done
    mov cx, 160
    sub cx, dx
.fill:
    push di
    jmp .erase
.whole_line:
    push di
    sub di, dx
    mov cx, 160
    jmp .erase
.line_prefix:
    push di
    sub di, dx
    mov cx, dx
    add cx, 2
.erase:
    call vga_cell_attr
    mov al, 32
    shr cx, 1
    rep stosw
    pop di
    ret
.color:
    call .sgr
    cmp byte [VGA_STATE(vga_field)], 0
    je .done
    mov cx, [VGA_STATE(vga_second)]
.sgr:
%ifdef NO_NIC
    lea si, [bp+vga_attr]
%else
    mov si, vga_attr
%endif
    jcxz .reset
    cmp cx, 7
    jne .reverse_off
    or byte [si], 0x80
    ret
.reset:
    mov byte [si], 7
    ret
.reverse_off:
    cmp cx, 27
    jne .bright
    and byte [si], 0x7f
    ret
.bright:
    cmp cx, 1
    jne .normal
    or byte [si], 8
    ret
.normal:
    cmp cx, 22
    jne .foreground
    and byte [si], 0xf7
    ret
.foreground:
    sub cx, 30
    cmp cx, 7
    ja .background
    mov bx, cx
    mov al, [vga_colors+bx]
    and byte [si], 0xf8
    or [si], al
    ret
.background:
    sub cx, 10
    cmp cx, 7
    ja .done
    mov bx, cx
    mov al, [vga_colors+bx]
    shl al, 4
    and byte [si], 0x8f
    or [si], al
    ret

; Bit 7 stores reverse video. Emit the current colors with their places
; exchanged and leave the foreground intensity in its hardware position.
vga_cell_attr:
    mov ah, [VGA_STATE(vga_attr)]
    test ah, ah
    jns .done
    mov al, ah
    and al, 8
    and ah, 0x77
    rol ah, 4
    or ah, al
.done:
    ret

vga_colors db 0,4,2,6,1,5,3,7
