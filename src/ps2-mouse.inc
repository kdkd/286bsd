; Poll a standard three-byte PS/2 mouse through the auxiliary port.
; The graphics owner can enable the mouse and read its position and buttons.
proc_vga_mouse_open:
    call ps2_mouse_open
    jc syscall.invalid
    mov al, 3                 ; the browser's white palette entry
    cmp word [current], 0
    je .color
    mov al, [bp+F_DI]
.color:
    mov [vga_mouse_color], al
    jmp vfs_empty

proc_vga_mouse_state:
    cmp byte [ps2_mouse_active], 0
    je syscall.invalid
    call ps2_mouse_state
    mov [bp+F_DX], dx
    mov [bp+F_CX], cx
    jmp sys_return

proc_vga_mouse_read:
    cmp byte [ps2_mouse_active], 0
    je syscall.invalid
    mov cx, 6
    call vfs_user_span
    jc syscall.invalid
    push es
    push di
    call ps2_mouse_state
    pop di
    pop es
    mov [es:di], dx
    mov [es:di+2], cx
    mov [es:di+4], ax
    jmp vfs_empty

ps2_mouse_state:
    mov cx, 12
.drain:
    in al, 0x64
    and al, 0x21
    cmp al, 0x21
    jne .cursor
    in al, 0x60
    call ps2_mouse_byte
    loop .drain
.cursor:
    cmp byte [ps2_mouse_moved], 0
    jne .redraw
    cmp byte [vga_mouse_visible], 0
    jne .state
.redraw:
    call vga_mouse_hide
    call vga_mouse_show
    mov byte [ps2_mouse_moved], 0
    cmp byte [vga_desk_refresh], 0
    je .state
    call vga_desk_palette_tick
.state:
    cmp byte [ps2_mouse_clicked], 0
    je .position
    mov byte [ps2_mouse_clicked], 0
    mov dx, [ps2_click_x]
    mov cx, [ps2_click_y]
    mov ax, 0x0100
    jmp .buttons
.position:
    mov dx, [ps2_mouse_x]
    mov cx, [ps2_mouse_y]
    xor ax, ax
.buttons:
    mov al, [ps2_mouse_buttons]
    ret

proc_vga_mouse_hide:
    call vga_mouse_hide
    jmp vfs_empty

ps2_mouse_open:
    cmp byte [ps2_mouse_active], 0
    jne .ready
    call kbc_input_ready
    jc .failed
    mov al, 0xa8               ; enable the auxiliary port clock
    out 0x64, al
    mov al, 0xf6               ; establish standard three-byte packets
    call ps2_mouse_command
    jc .disable
    mov al, 0xf4               ; enable movement reporting
    call ps2_mouse_command
    jc .disable
    mov word [ps2_mouse_x], VGA_WIDTH/2
    mov word [ps2_mouse_y], VGA_HEIGHT/2
    mov byte [ps2_mouse_buttons], 0
    mov byte [ps2_mouse_clicked], 0
    mov byte [ps2_mouse_count], 0
    mov byte [ps2_mouse_moved], 1
    mov byte [ps2_mouse_active], 1
.ready:
    clc
    ret
.disable:
    call ps2_mouse_port_off
.failed:
    stc
    ret

ps2_mouse_close:
    cmp byte [ps2_mouse_active], 0
    je .done
    mov byte [ps2_mouse_active], 0
    mov al, 0xf5
    call ps2_mouse_command
    jmp ps2_mouse_port_off
.done:
    ret

ps2_mouse_port_off:
    call kbc_input_ready
    jc .done
    mov al, 0xa7
    out 0x64, al
.done:
    ret

; Send AL and wait for its auxiliary ACK. Leave a waiting key alone.
ps2_mouse_command:
    mov ah, al
    call kbc_input_ready
    jc .done
    mov al, 0xd4
    out 0x64, al
    call kbc_input_ready
    jc .done
    mov al, ah
    out 0x60, al
    mov cx, 0x2000
.ack:
    in al, 0x64
    test al, 1
    jz .wait
    test al, 0x20
    jz .failed
    in al, 0x60
    cmp al, 0xfa
    je .ok
    cmp al, 0xfe
    je .failed
.wait:
    loop .ack
.failed:
    stc
.done:
    ret
.ok:
    clc
    ret

; AL is an auxiliary byte. Preserve the registers used by keyboard polling.
ps2_mouse_byte:
    cmp byte [ps2_mouse_active], 0
    je .done
    cmp byte [ps2_mouse_count], 0
    je .first
    cmp byte [ps2_mouse_count], 1
    jne .motion
    mov [ps2_mouse_dx], al
    inc byte [ps2_mouse_count]
    ret
.first:
    test al, 8                  ; packet sync bit
    jz .done
    mov [ps2_mouse_flags], al
    inc byte [ps2_mouse_count]
    ret
.motion:
    mov byte [ps2_mouse_count], 0
    push bx
    push dx
    mov bl, [ps2_mouse_flags]
    mov bh, [ps2_mouse_buttons]
    mov ah, bl
    and ah, 7
    mov [ps2_mouse_buttons], ah
    test bl, 0xc0
    jnz .restore
    xor ah, ah
    test bl, 0x20
    jz .y
    dec ah
.y:
    neg ax                     ; PS/2 Y increases upward
    add ax, [ps2_mouse_y]
    mov dx, VGA_HEIGHT-1
    call .clamp
    cmp ax, [ps2_mouse_y]
    je .horizontal
    mov [ps2_mouse_y], ax
    mov byte [ps2_mouse_moved], 1
.horizontal:
    mov al, [ps2_mouse_dx]
    xor ah, ah
    test bl, 0x10
    jz .x
    dec ah
.x:
    add ax, [ps2_mouse_x]
    mov dx, VGA_WIDTH-1
    call .clamp
    cmp ax, [ps2_mouse_x]
    je .restore
    mov [ps2_mouse_x], ax
    mov byte [ps2_mouse_moved], 1
.restore:
    test bh, 1
    jnz .pop
    test byte [ps2_mouse_buttons], 1
    jz .pop
    mov byte [ps2_mouse_clicked], 1
    mov ax, [ps2_mouse_x]
    mov [ps2_click_x], ax
    mov ax, [ps2_mouse_y]
    mov [ps2_click_y], ax
.pop:
    pop dx
    pop bx
.done:
    ret
.clamp:
    test ax, ax
    jns .max
    xor ax, ax
.max:
    cmp ax, dx
    jbe .done
    mov ax, dx
    ret

; Back up the clipped pointer rectangle before painting its white pixels.
vga_mouse_show:
    mov ax, VIDEO_PIXELS
    mov es, ax
    mov ax, [ps2_mouse_y]
    imul ax, ax, VGA_WIDTH
    add ax, [ps2_mouse_x]
    mov di, ax
    mov [vga_mouse_offset], ax
    mov ax, VGA_WIDTH
    sub ax, [ps2_mouse_x]
    cmp ax, 8
    jbe .width
    mov ax, 8
.width:
    mov [vga_mouse_width], ax
    mov dx, VGA_HEIGHT
    sub dx, [ps2_mouse_y]
    cmp dx, 8
    jbe .height
    mov dx, 8
.height:
    mov [vga_mouse_height], dx
    mov si, VGA_MOUSE_PIXELS_OFFSET
    mov bx, vga_mouse_shape
.row:
    mov cx, [vga_mouse_width]
    mov ah, [bx]
    inc bx
.pixel:
    mov al, [es:di]
    mov [ss:si], al
    inc si
    shl ah, 1
    jnc .transparent
    mov al, [vga_mouse_color]
    mov [es:di], al
.transparent:
    inc di
    loop .pixel
    add di, VGA_WIDTH
    sub di, [vga_mouse_width]
    dec dx
    jnz .row
    mov byte [vga_mouse_visible], 1
    ret

vga_mouse_hide:
    cmp byte [vga_mouse_visible], 0
    je .done
    mov ax, VIDEO_PIXELS
    mov es, ax
    mov di, [vga_mouse_offset]
    mov dx, [vga_mouse_height]
    mov si, VGA_MOUSE_PIXELS_OFFSET
.row:
    mov cx, [vga_mouse_width]
    ss rep movsb
    add di, VGA_WIDTH
    sub di, [vga_mouse_width]
    dec dx
    jnz .row
    mov byte [vga_mouse_visible], 0
.done:
    ret

vga_mouse_shape db 0x80,0xc0,0xe0,0xf0,0xf8,0xe0,0x90,0x10

%macro ps2_mouse_bss 0
ps2_mouse_x resw 1
ps2_mouse_y resw 1
vga_mouse_color resb 1
ps2_mouse_buttons resb 1
ps2_mouse_active resb 1
ps2_mouse_moved resb 1
ps2_mouse_count resb 1
ps2_mouse_flags resb 1
ps2_mouse_dx resb 1
ps2_mouse_clicked resb 1
ps2_click_x resw 1
ps2_click_y resw 1
%endmacro
