%define RAM_CACHE_SLOTS (RAM_CACHE_BANKS*128)

ram_cache_init:
    cmp word [boot_high], 0
    je .done
    cmp word [boot_extended], RAM_CACHE_REQUIRED
    jb .done
    mov byte [ram_cache_available], 1
.done:
    ret

; DX is a nonzero read-only LBA. DI is the byte offset of its tag.
ram_cache_slot:
    cmp byte [ram_cache_available], 0
    je .missing
    cmp byte [ram_cache_disabled], 0
    jne .missing
    mov di, dx
    shr di, 9
    xor di, dx
    and di, RAM_CACHE_SLOTS-1
    shl di, 1
    clc
    ret
.missing:
    stc
    ret

; The high bits of the tag offset select a 64 KiB physical bank.
; A new load of the segment register reads the descriptor's new base.
ram_cache_select:
    mov ax, di
    shr ax, 8
    add al, RAM_CACHE_BANK
    mov [GDT_DS:gdt+RAM_CACHE_SEG+4], al
    mov ax, RAM_CACHE_SEG
    ret

cf_ro_get:
    pusha
    mov bp, di
    call ram_cache_slot
    jc .missing
    cmp [ram_cache_tags+di], dx
    jne .missing
    inc word [ram_cache_hits]
    call ram_cache_select
    mov si, di
    shl si, 8
    mov di, bp
    push ds
    mov ds, ax
    mov cx, 256
    rep movsw
    pop ds
    clc
    popa
    ret
.missing:
    stc
    popa
    ret

cf_ro_put:
    pusha
    push es
    mov si, di
    call ram_cache_slot
    jc .done
    mov [ram_cache_tags+di], dx
    call ram_cache_select
    push ds
    push es
    pop ds
    mov es, ax
    shl di, 8
    mov cx, 256
    rep movsw
    pop ds
.done:
    pop es
    popa
    ret

cf_ro_invalidate:
    pusha
    push es
    push ds
    pop es
    mov di, ram_cache_tags
    mov cx, RAM_CACHE_SLOTS
    xor ax, ax
    rep stosw
    pop es
    popa
    ret

proc_ram_cache_toggle:
    test bx, bx
    jnz syscall.invalid
    cmp byte [ram_cache_available], 0
    je syscall.invalid
    mov [ram_cache_disabled], cl
    call cf_ro_invalidate
    jmp proc_cf_cache

ram_cache_report:
    cmp byte [ram_cache_available], 0
    je .done
    mov si, ram_cache_off
    cmp byte [ram_cache_disabled], 0
    jne .report
    mov si, ram_cache_on
    call tty_puts
    mov ax, [ram_cache_hits]
    call kdecimal
    mov si, ram_cache_capacity
    call tty_puts
    mov ax, RAM_CACHE_KIB
    call kdecimal
    mov si, ram_cache_kib
.report:
    jmp tty_puts
.done:
    ret

ram_cache_boot db "disk0: extended RAM read cache enabled",13,10,0
ram_cache_on db "RAM CF cache hits ",0
ram_cache_capacity db ", capacity ",0
ram_cache_kib db " KiB",13,10,0
ram_cache_off db "RAM CF cache disabled",13,10,0
ram_cache_memory db "CF read cache:       ",0

%macro ram_cache_bss 0
ram_cache_available resb 1
ram_cache_disabled resb 1
ram_cache_hits resw 1
ram_cache_tags resw RAM_CACHE_SLOTS
%endmacro
