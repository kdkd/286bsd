; VGA text and polled COM1. All entry points preserve the caller's registers
; except AX on input.
%ifdef NO_NIC
    %define VGA_STATE(x) ds:bp+x
%else
    %define VGA_STATE(x) x
%endif

%macro uart_dx 1
    %ifdef SERIAL_BIOS_PORT
        mov dx, [serial_port]
        add dx, %1
    %else
        mov dx, 0x3f8+%1
    %endif
%endmacro

%ifdef SERIAL_BIOS_PORT
; The first BIOS data area slot identifies DOS COM1, including an ISA card
; addressed at a different port.
console_bios_port:
    push es
    push byte 0x40
    pop es
    mov ax, [es:0]
    pop es
    cmp ax, 0x100
    jb .default
    cmp ax, 0x3f8
    ja .default
    test al, 7
    jnz .default
.store:
    mov [serial_port], ax
    ret
.default:
    mov ax, 0x3f8
    jmp .store
%endif

console_init:
    mov byte [vga_attr], 7
    uart_dx 5
    in al, dx
    cmp al, 0xff
    je .done
    mov al, 1
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [boot_serial_rate], 0
    jz .speed
    mov al, [boot_serial_rate]
.speed:
%endif
    call console_speed
    inc dx
    out dx, al                  ; DTR and RTS
.done:
    ret

%ifdef SERIAL_BIOS_PORT
console_serial_message:
    push es
    push ds
    pop es
    mov di, serial_msg_port+3
    mov ax, [serial_port]
    mov cx, 3
.hex:
    mov bl, al
    and bl, 15
    add bl, '0'
    cmp bl, '9'
    jbe .digit
    add bl, 'a'-'9'-1
.digit:
    dec di
    mov [di], bl
    shr ax, 4
    loop .hex
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [boot_serial_rate], 0
    jz .done
    mov si, boot_serial_rate+1
    mov di, serial_msg_default
.baud_digit:
    lodsb
    test al, al
    jz .suffix
    stosb
    jmp .baud_digit
.suffix:
    mov si, serial_msg_suffix
    mov cx, serial_msg_end-serial_msg_suffix
    rep movsb
.done:
%endif
    mov si, serial_msg
    pop es
    ret
%endif

; AL is the divisor of the standard PC 115200 Hz UART clock.
console_speed:
    mov [serial_divisor], al
    mov bl, al
    uart_dx 3
    mov al, 0x80
    out dx, al
    sub dx, 3
    mov al, bl
    out dx, al
    inc dx
    xor al, al
    out dx, al
    add dx, 2
    mov al, 3
    out dx, al
    ret

proc_serial:
    test bx, bx
    jnz syscall.invalid
    cmp byte [serial_divisor], 0
    je syscall.invalid
    mov ax, [bp+F_BX]
    test ax, ax
    jz .report
    cmp ax, 96
    ja syscall.invalid
    push ax
    uart_dx 5
    mov cx, 0xffff
.drain:
    in al, dx
    test al, 0x40
    jnz .change
    loop .drain
    pop ax
    jmp syscall.invalid
.change:
    pop ax
    call console_speed
.report:
    xor ax, ax
    mov al, [serial_divisor]
    jmp sys_return

console_putchar:
%ifdef NO_NIC
    push dx
    xor dl, dl
    call console_tty_putchar
    pop dx
    ret

; The AT build mirrors ttyv0 to COM1 and writes each VGA page independently.
console_tty_putchar:
%endif
    pusha
    push es
    mov bl, al
%ifdef NO_NIC
    call vga_select
%endif
%ifdef CF_CONSOLE_BELL
    cmp bl, 7
    jne .serial
    cmp dl, [vga_active]
    jne .serial
    mov al, 0xb6               ; PIT channel 2, square wave.
    out 0x43, al
    mov al, 0x4c               ; 1193182 / 1356 = 880 Hz.
    out 0x42, al
    mov al, 0x05
    out 0x42, al
    in al, 0x61
    or al, 3
    out 0x61, al
    mov byte [console_bell_ticks], 10
.serial:
%endif
%ifdef NO_NIC
    test dl, dl
    jnz .video
%endif
    cmp byte [serial_divisor], 0
    je .video
    mov cx, 400
    xor ah, ah
    mov al, [serial_divisor]
    mul cx
    mov cx, ax
    uart_dx 5
.serial_wait:
    in al, dx
    test al, 0x20
    jnz .serial_send
    loop .serial_wait
    jmp .video
.serial_send:
    sub dx, 5
    mov al, bl
    out dx, al
.video:
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [vga_graphics], 0
    jne .return
%endif
%ifndef NO_NIC
    mov ax, VIDEO
    mov es, ax
%endif
    mov di, [VGA_STATE(vga_pos)]
    cmp byte [VGA_STATE(vga_escape)], 0
    jne .escape
    cmp bl, 27
    jne .plain
    mov byte [VGA_STATE(vga_escape)], 1
    jmp .finish
.escape:
    call vga_ansi
    jmp .finish
.plain:
    cmp bl, 13
    je .carriage
    cmp bl, 10
    je .linefeed
    cmp bl, 8
    je .backspace
    cmp bl, 9
    je .tab
    cmp bl, 32
    jb .finish
    call vga_cell_attr
    mov al, bl
    stosw
    jmp .maybe_scroll
.tab:
    mov cx, di
    and cx, 15
    shr cx, 1
    mov ax, 8
    sub ax, cx
    mov cx, ax
    call vga_cell_attr
    mov al, 32
    rep stosw
    jmp .maybe_scroll
.carriage:
    mov ax, di
    xor dx, dx
    mov cx, 160
    div cx
    sub di, dx
    jmp .finish
.linefeed:
    add di, 160
    jmp .maybe_scroll
.backspace:
    test di, di
    jz .finish
    sub di, 2
    jmp .finish
.maybe_scroll:
    cmp di, 4000
    jb .finish
    mov bx, di
    push ds
    push es
    pop ds
    xor di, di
    mov si, 160
    mov cx, 24*80
    rep movsw
    pop ds
    mov ax, 0x0720
    mov cx, 80
    rep stosw
    lea di, [bx-160]
.finish:
    mov [VGA_STATE(vga_pos)], di
%ifdef NO_NIC
    xor ax, ax
    mov al, [vga_active]
    imul ax, ax, VGA_STATE_BYTES
    cmp bp, ax
    jne .return
%endif
    call vga_cursor
.return:
    pop es
    popa
    ret

%ifdef CF_CONSOLE_BELL
console_bell_stop:
    mov byte [console_bell_ticks], 0
console_bell_quiet:
    in al, 0x61
    and al, 0xfc
    out 0x61, al
    ret
%endif

vga_cursor:
    shr di, 1
%ifdef NO_NIC
    xor ax, ax
    mov al, [vga_active]
    shl ax, 11
    add di, ax
%endif
    mov dx, 0x3d4
    mov al, 14
    out dx, al
    inc dx
    mov ax, di
    mov al, ah
    out dx, al
    dec dx
    mov al, 15
    out dx, al
    inc dx
    mov ax, di
    out dx, al
    ret

console_getchar:
    push dx
    push bx
%ifdef NO_NIC
    mov bl, dl
    test dl, dl
    jnz .keyboard
%endif
    cmp byte [serial_divisor], 0
    je .keyboard
    uart_dx 5
    in al, dx
    test al, 1
    jz .keyboard
    sub dx, 5
    in al, dx
    jmp .done
.keyboard:
%ifdef NO_NIC
    cmp bl, [vga_active]
    jne .empty
%endif
    in al, 0x64
    test al, 1
    jz .empty
%ifdef CF_COMMAND_OVERLAYS
    test al, 0x20
    jnz .auxiliary
%endif
    in al, 0x60
    cmp al, 0x1d
    je .ctrl_on
    cmp al, 0x9d
    je .ctrl_off
    cmp al, 0x2a
    je .shift_on
    cmp al, 0x36
    je .shift_on
    cmp al, 0xaa
    je .shift_off
    cmp al, 0xb6
    je .shift_off
%ifdef NO_NIC
    cmp al, 0x38
    je .alt_on
    cmp al, 0xb8
    je .alt_off
    cmp al, 0x3b
    jb .caps
    cmp al, 0x3e
    ja .caps
    test byte [shift_state], 8
    jz .empty
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [vga_graphics], 0
    jne .empty
%endif
    sub al, 0x3b
    call vga_switch
    jmp .empty
.alt_on:
    or byte [shift_state], 8
    jmp .empty
.alt_off:
    and byte [shift_state], 0xf7
    jmp .empty
.caps:
%endif
    cmp al, 0x3a
    jne .extended
    xor byte [shift_state], 2
    jmp .empty
.extended:
    cmp al, 0x47
    jb .translate
    cmp al, 0x53
    ja .empty
    xor bx, bx
    mov bl, al
    mov al, [nav_keys+bx-0x47]
    jmp .done
.translate:
    cmp al, 58
    jae .empty
    xor bx, bx
    mov bl, al
    mov al, [keys+bx]
    cmp al, 'a'
    jb .punctuation
    cmp al, 'z'
    ja .punctuation
    test byte [shift_state], 4
    jnz .control
    mov ah, [shift_state]
    cmp ah, 1
    je .uppercase
    cmp ah, 2
    jne .done
.uppercase:
    sub al, 32
    jmp .done
.control:
    and al, 0x1f
    jmp .done
.punctuation:
    test byte [shift_state], 1
    jz .done
    mov al, [shifted_keys+bx]
    jmp .done
.ctrl_on:
    or byte [shift_state], 4
    jmp .empty
.ctrl_off:
    and byte [shift_state], 0xfb
    jmp .empty
.shift_on:
    or byte [shift_state], 1
    jmp .empty
.shift_off:
    and byte [shift_state], 0xfe
%ifdef CF_COMMAND_OVERLAYS
    jmp .empty
.auxiliary:
    in al, 0x60
    call ps2_mouse_byte
%endif
.empty:
    xor al, al
.done:
    xor ah, ah
    pop bx
    pop dx
    ret

keys:
    db 0,27,"1234567890-=",8,9,"qwertyuiop[]",13,0
    db "asdfghjkl;",39,96,0,92,"zxcvbnm,./",0,"*",0," "
shifted_keys:
    db 0,27,'!@#$%^&*()_+',8,9,"QWERTYUIOP{}",13,0
    db 'ASDFGHJKL:"~',0,'|ZXCVBNM<>?',0,"*",0," "

nav_keys db KEY_HOME, KEY_UP, KEY_PAGE_UP, 0, KEY_LEFT, 0, KEY_RIGHT, 0
         db KEY_END, KEY_DOWN, KEY_PAGE_DOWN, 0, KEY_DELETE

%ifdef NO_NIC
; Select the rendering state and physical page for terminal DL.
vga_select:
    xor ax, ax
    mov al, dl
    imul bp, ax, VGA_STATE_BYTES
    test ax, ax
    jz .primary
    shl ax, 3
    add ax, VIDEO_OTHER-8
    mov es, ax
    ret
.primary:
    mov ax, VIDEO
    mov es, ax
    ret

; Start a new login when first selected, then display its existing page.
vga_switch:
    pusha
    push es
%ifdef CF_VT_SWAP
    test al, al
    jz .selected
    call vt_reserve
    jnc .selected
    cmp byte [vt_resident], 0
    jne .done
    xor al, al
.selected:
%endif
    xor ah, ah
    mov [vga_active], al
    mov dl, al
    mov bx, ax
    shl bx, 1
    call vga_select
    cmp word [active+bx], 0
    jne .display
    mov byte [VGA_STATE(vga_attr)], 7
    xor di, di
    mov ax, 0x0720
    mov cx, 80*25
    rep stosw
    push bp
    xor dx, dx
    call init_process
    pop bp
.display:
    mov dx, 0x3d4
    mov al, 12
    out dx, al
    inc dx
    mov al, [vga_active]
    shl al, 3
    out dx, al
    dec dx
    mov al, 13
    out dx, al
    inc dx
    xor al, al
    out dx, al
    mov di, [VGA_STATE(vga_pos)]
    call vga_cursor
.done:
    pop es
    popa
    ret
%endif
