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

kbc_input_ready:
    mov cx, 0xffff
.poll:
    in al, 0x64
    test al, 2
    jz .ready
    loop .poll
    stc
    ret
.ready:
    clc
    ret

; Write a zero-padded, five-digit value into the boot message.
memory_boot:
    mov ax, [boot_extended]
    mov bx, 10
    mov di, memory_digits+4
    mov cx, 5
.digits:
    xor dx, dx
    div bx
    add dl, '0'
    mov [di], dl
    dec di
    loop .digits
    mov si, memory_boot_msg
    call boot_log
    mov si, memory_low_msg
%ifdef CF_COMMAND_OVERLAYS
    cmp word [boot_reclaimed], 0
    je .bios
    mov si, memory_reclaim_msg
    jmp .report
.bios:
%endif
    cmp word [boot_high], 0
    je .report
    mov si, memory_high_msg
.report:
    jmp boot_log

%ifdef CF_COMMAND_OVERLAYS
; Read the AT BIOS ROM identification fields before changing modes.
probe_bios_rom:
    push ds
    push es
    push ds
    pop es
    mov ax, 0xf000
    mov ds, ax
    mov si, 0xfff5
    mov cx, 8
    cld
.date:
    lodsb
    cmp cx, 6
    je .slash
    cmp cx, 3
    je .slash
    sub al, '0'
    cmp al, 9
    ja .model
    jmp short .next
.slash:
    cmp al, '/'
    jne .model
.next:
    loop .date
    mov si, 0xfff5
    mov di, boot_bios_date
    mov cx, 8
    rep movsb
.model:
    mov al, [0xfffe]
    pop es
    pop ds
    mov di, boot_bios_model+2
    mov cx, 2
.hex:
    mov dl, al
    and dl, 15
    add dl, '0'
    cmp dl, '9'
    jbe .digit
    add dl, 'a'-'9'-1
.digit:
    dec di
    mov [di], dl
    shr al, 4
    loop .hex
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
%endif

proc_meminfo:
    cmp word [bp+F_BX], 1
    je .total
%ifdef CF_COMMAND_OVERLAYS
    cmp word [bp+F_BX], 2
    je .clock
    cmp word [bp+F_BX], 3
    je .cpu
%endif
    call get_tty
    mov si, memory_bios_label
    call tty_puts
    mov ax, [boot_kib]
    call kdecimal
    mov si, memory_ext_label
    call tty_puts
    mov ax, [boot_extended]
    call kdecimal
    mov si, memory_used_label
    call tty_puts
    call process_arena_kib
    call kdecimal
    mov si, memory_where_low
%ifdef CF_COMMAND_OVERLAYS
    cmp word [boot_reclaimed], 0
    je .bios
    mov si, memory_where_reclaimed
    jmp .where
.bios:
%endif
    cmp word [boot_high], 0
    je .where
    mov si, memory_where_high
.where:
    call tty_puts
%ifdef CF_AS_STORAGE
    call spool_work_ram_available
    jc .total_only
    mov si, memory_work_label
    call tty_puts
    mov ax, SPOOL_WORK_RAM_KIB
    call kdecimal
    mov si, memory_where_high
    call tty_puts
.total_only:
%endif
    xor ax, ax
    jmp sys_return
.total:
    mov ax, [boot_kib]
    add ax, [boot_extended]
    jmp sys_return
%ifdef CF_COMMAND_OVERLAYS
.clock:
    xor ah, ah
    mov al, [boot_cpu_mhz]
    jmp sys_return
.cpu:
    mov ax, 2
    cmp byte [boot_cpu_name], '8'
    je .cpu_ready
    inc ax
.cpu_ready:
    jmp sys_return
%endif

process_arena_kib:
    mov ax, PROCESS_KIB
%if TTY_COUNT > CONVENTIONAL_TTYS
    cmp word [boot_high], 0
    jne .return
    mov ax, PROCESS_LOW_PARAS/64
.return:
%endif
    ret

memory_bios_label db "Conventional memory: ",0
memory_ext_label db " KiB",13,10,"Extended memory:     ",0
memory_used_label db " KiB",13,10,"Process arenas:      ",0
memory_where_low db " KiB conventional",13,10,0
memory_where_high db " KiB extended",13,10,0
%ifdef CF_COMMAND_OVERLAYS
memory_where_reclaimed db " KiB conventional (reclaimed DOS)",13,10,0
%endif
%ifdef CF_AS_STORAGE
memory_work_label db "Assembler scratch:   ",0
%endif
