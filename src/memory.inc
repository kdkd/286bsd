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

; Format AX in a CX-byte decimal field ending at DS:DI.
boot_decimal:
    push di
    sub di, cx
    inc di
    mov si, di
    pop di
    mov bx, 10
.digits:
    xor dx, dx
    div bx
    add dl, '0'
    mov [di], dl
    dec di
    test ax, ax
    loopnz .digits
    inc di
    xchg si, di
    cmp si, di
    je .done
.shift:
    lodsb
    mov [di], al
    inc di
    test al, al
    jnz .shift
.done:
    ret

memory_boot:
    mov ax, [boot_extended]
    mov di, memory_digits+4
    mov cx, 5
    call boot_decimal
    mov si, memory_boot_msg
    call boot_log
%ifdef CF_COMMAND_OVERLAYS
    cmp word [boot_reclaimed], 0
    je .bios
    mov si, memory_reclaim_msg
    jmp .copy_message
.bios:
%endif
    cmp word [boot_high], 0
    je .report
    mov si, memory_high_msg
.copy_message:
    mov di, memory_low_msg
.next_byte:
    lodsb
    mov [di], al
    inc di
    test al, al
    jnz .next_byte
.report:
    mov si, memory_arenas_msg
%ifdef CF_COMMAND_OVERLAYS
    call boot_log
    mov bx, [boot_high]
    dec bx
    js .done
    shl bx, 1
    mov si, [a20_reports+bx]
    jmp boot_log
.done:
    ret

a20_reports dw a20_already, a20_bios, a20_kbc, a20_fast
a20_already db "a20: already enabled",13,10,0
a20_bios db "a20: enabled by BIOS",13,10,0
a20_kbc db "a20: enabled by keyboard controller",13,10,0
a20_fast db "a20: enabled at port 0x92",13,10,0
%else
    jmp boot_log
%endif

%ifdef CF_COMMAND_OVERLAYS
; Store CX hexadecimal digits from AX, ending just before DS:DI.
boot_hex:
    mov dl, al
    and dl, 15
    add dl, '0'
    cmp dl, '9'
    jbe .digit
    add dl, 'a'-'9'-1
.digit:
    dec di
    mov [di], dl
    shr ax, 4
    loop boot_hex
    ret

cpu_clock_log:
    mov si, cpu_clock_unknown
    mov al, [boot_cpu_mhz]
    test al, al
    jz .log
    xor ah, ah
    mov di, cpu_clock_digits+1
    mov cx, 2
    call boot_decimal
    mov si, cpu_clock_msg
.log:
    jmp boot_log

cpu_clock_unknown db "cpu0: PIT estimate unavailable",13,10,0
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
%ifdef CF_RAM_CACHE
    cmp byte [ram_cache_available], 0
    je .no_cache
    mov si, ram_cache_memory
    call tty_puts
    mov ax, RAM_CACHE_KIB
    call kdecimal
    mov si, memory_where_high
    call tty_puts
.no_cache:
%endif
    jmp vfs_empty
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
