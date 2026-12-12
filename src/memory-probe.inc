; Real-mode AT BIOS detection and a non-destructive A20 alias check.
; AX is contiguous KiB above 1 MiB, clipped to the 286 addressable space.
; DX is zero for conventional arenas, or the A20 method used for high arenas.
; Methods: 1 already enabled, 2 BIOS, 3 keyboard controller, 4 port 0x92.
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
    cmp ax, HIGH_ARENA_KIB
    jb .done
%ifndef CONVENTIONAL_ONLY
    mov dx, 1
    call a20_test
    test al, al
    jnz .done
    mov ax, 0x2401
    int 0x15
    mov dx, 2
    call a20_test
    test al, al
    jnz .done
    inc dx
    call a20_keyboard
    call a20_test
    test al, al
    jnz .done
    inc dx
    in al, 0x92
    cmp al, 0xff
    je .fallback
    or al, 2
    and al, 0xfe
    out 0x92, al
    call a20_test
    test al, al
    jnz .done
%endif
.fallback:
    xor dx, dx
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
