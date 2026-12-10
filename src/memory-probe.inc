; Real-mode AT BIOS detection and a non-destructive A20 alias check.
; AX is contiguous KiB above 1 MiB, clipped to the 286 addressable space.
; DX is one when the process arenas fit above 1 MiB and A20 is open.
probe_extended:
    push ds
    push es
    mov ax, 0x8800
    int 0x15
    jnc .reported
    xor ax, ax
.reported:
    cmp ax, 15*1024
    jbe .bounded
    mov ax, 15*1024
.bounded:
    push ax
    xor dx, dx
    cmp ax, (PROCESS_PARAS+(NETBUF_BYTES+15)/16+63)/64
    jb .done
%ifndef CONVENTIONAL_ONLY
    call a20_test
    test al, al
    jnz .enabled
    mov ax, 0x2401
    int 0x15
    call a20_test
    test al, al
    jnz .enabled
    call a20_keyboard
    call a20_test
    test al, al
    jnz .enabled
    in al, 0x92
    cmp al, 0xff
    je .fallback
    or al, 2
    and al, 0xfe
    out 0x92, al
    call a20_test
    test al, al
    jnz .enabled
%endif
.fallback:
    xor dx, dx
    jmp .done
.enabled:
    mov dx, 1
.done:
    pop ax
    pop es
    pop ds
    ret

a20_test:
    pushf
    cli
    push ds
    push es
    push bx
    push cx
    xor ax, ax
    mov ds, ax
    dec ax
    mov es, ax
    mov bx, [0x500]
    mov cx, [es:0x510]
    mov word [0x500], 0
    mov word [es:0x510], 0xffff
    xor al, al
    cmp word [0x500], 0
    jne .restore
    inc al
.restore:
    mov [es:0x510], cx
    mov [0x500], bx
    pop cx
    pop bx
    pop es
    pop ds
    popf
    ret

a20_keyboard:
    pushf
    cli
    call kbc_input_ready
    jc .done
    mov al, 0xad
    out 0x64, al
    mov cx, 32
.drain:
    in al, 0x64
    test al, 1
    jz .read_port
    in al, 0x60
    loop .drain
    jmp .enable
.read_port:
    call kbc_input_ready
    jc .enable
    mov al, 0xd0
    out 0x64, al
    mov cx, 0xffff
.wait_output:
    in al, 0x64
    test al, 1
    jnz .output
    loop .wait_output
    jmp .enable
.output:
    in al, 0x60
    or al, 3                   ; open A20 and leave CPU reset deasserted
    mov ah, al
    call kbc_input_ready
    jc .enable
    mov al, 0xd1
    out 0x64, al
    call kbc_input_ready
    jc .enable
    mov al, ah
    out 0x60, al
.enable:
    call kbc_input_ready
    jc .done
    mov al, 0xae
    out 0x64, al
.done:
    popf
    ret
