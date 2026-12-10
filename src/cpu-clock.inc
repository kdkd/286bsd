; A taken 286 LOOP costs eight clocks, and the last costs four.
%define CPU_CLOCK_LOOPS 16384

cpu_clock_probe:
    pushf
    cli
    ; In real mode only the 386 and successors let POPF set IOPL.
    pushf
    pop ax
    or ah, 0x30
    push ax
    popf
    pushf
    pop ax
    test ah, 0x30
    jnz .done

    ; Leave an enabled speaker or running channel alone.
    in al, 0x61
    test al, 3
    jnz .done
    mov bl, al
    mov al, 0xb0               ; Channel 2, mode 0, low byte then high byte.
    out 0x43, al
    xor al, al                 ; A count of zero loads 65536.
    out 0x42, al
    out 0x42, al
    mov cx, CPU_CLOCK_LOOPS
    mov al, bl
    or al, 1
    out 0x61, al
    align 2, db 0x90
.spin:
    loop .spin
    mov al, 0x80               ; Latch the remaining count.
    out 0x43, al
    in al, 0x42
    mov cl, al
    in al, 0x42
    mov ch, al
    in al, 0x61
    mov ah, al
    mov al, bl
    out 0x61, al
    test ah, 0x20              ; OUT2 rises at the terminal count.
    jnz .done

    neg cx
    cmp cx, 1600               ; Reject missing or implausibly short samples.
    jb .done
    mov ax, cx
    shr ax, 1
    ; Round (16384*8-4) * 1.193182 / elapsed ticks to whole MHz.
    ; The numerator rounded to an integer is 0x000262e4.
    mov dx, 2
    add ax, 0x62e4
    adc dx, 0
    div cx
    mov [boot_cpu_mhz], al
.done:
    popf
    ret

cpu_clock_log:
    mov si, cpu_clock_unknown
    mov al, [boot_cpu_mhz]
    test al, al
    jz .log
    aam
    add ax, 0x3030
    xchg al, ah
    cmp al, '0'
    jne .digits
    mov al, ' '
.digits:
    mov [cpu_clock_digits], ax
    mov si, cpu_clock_msg
.log:
    jmp boot_log

cpu_clock_unknown db "cpu0: PIT clock estimate unavailable",13,10,0
cpu_clock_msg db "cpu0: "
cpu_clock_digits db "00 MHz (PIT estimate)",13,10,0
