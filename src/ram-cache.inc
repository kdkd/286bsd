%define RAM_CACHE_SLOTS (RAM_CACHE_KIB*2)
%if RAM_CACHE_KIB = 1024
    %define RAM_CACHE_TAG_SHIFT 11
%elif RAM_CACHE_KIB = 512
    %define RAM_CACHE_TAG_SHIFT 10
%elif RAM_CACHE_KIB = 256
    %define RAM_CACHE_TAG_SHIFT 9
%endif
%ifdef CF_EMS_CACHE
    %define EMS_PAGES (RAM_CACHE_KIB/16)
    %define EMS_SWAP_PAGES (PROC_COUNT-TTY_COUNT)
    %if EMS_PAGES+EMS_SWAP_PAGES > 128
        %error The Lo-tech cache and swap pages must fit on a 2 MiB board
    %endif
    %if WORKER_BYTES > 16384
        %error A worker must fit in one EMS page
    %endif
%endif

ram_cache_init:
%ifdef CF_EMS_CACHE
    ; The experimental loader owns the first window of the page frame.
    ; Save each word before testing that all the selected pages differ.
    pusha
    push es
    mov ax, RAM_CACHE_SEG
    mov es, ax
    cmp word [es:0], 0xaa55
    je .done
    mov dx, EMS_PAGE_PORT
    mov cx, EMS_PAGES
    call .probe
    jc .done
    mov byte [ram_cache_available], 1
    mov cx, EMS_PAGES+EMS_SWAP_PAGES
    call .probe
    jc .done
    mov byte [ems_swap_ready], 1
.done:
    pop es
    popa
    ret

.probe:
    xor bx, bx
.save:
    mov al, bl
    out dx, al
    push word [es:0]
    inc bx
    cmp bx, cx
    jb .save
    xor bx, bx
.write:
    mov al, bl
    out dx, al
    mov ah, 0x28
    mov [es:0], ax
    inc bx
    cmp bx, cx
    jb .write
    xor di, di
    xor bx, bx
.check:
    mov al, bl
    out dx, al
    mov ah, 0x28
    cmp [es:0], ax
    jne .absent
    inc bx
    cmp bx, cx
    jb .check
    jmp short .restore_start
.absent:
    inc di
.restore_start:
    mov bx, cx
.restore:
    dec bx
    mov al, bl
    out dx, al
    pop word [es:0]
    test bx, bx
    jnz .restore
    shr di, 1
%else
    cmp word [boot_high], 0
    je .done
    cmp word [boot_extended], RAM_CACHE_REQUIRED
    jb .done
    mov byte [ram_cache_available], 1
.done:
%endif
    ret

; DX is a nonzero read-only LBA. DI is twice its cache slot.
; Caches of at least 256 KiB return a byte tag in AL and its slot in BX.
ram_cache_slot:
    cmp byte [ram_cache_available], 0
    je .missing
    cmp byte [ram_cache_disabled], 0
    jne .missing
%if RAM_CACHE_KIB = 1920
    ; The quotient tag and slot identify the sector without a full word tag.
    push dx
    mov ax, dx
    xor dx, dx
    mov di, RAM_CACHE_SLOTS
    div di
    inc ax
    mov bx, dx
    mov di, dx
    pop dx
%else
    mov di, dx
    shr di, 9
    xor di, dx
    and di, RAM_CACHE_SLOTS-1
%if RAM_CACHE_KIB >= 256
    ; The index and the high LBA bits identify the sector together.
    ; At least nine index bits leave room to reserve zero as empty.
    mov bx, di
    mov ax, dx
    shr ax, RAM_CACHE_TAG_SHIFT
    inc ax
%endif
%endif
    shl di, 1
    clc
    ret
.missing:
    stc
    ret

; The tag offset selects a bank and a sector within it.
ram_cache_select:
    mov ax, di
%ifdef CF_EMS_CACHE
    shr ax, 6                  ; 32 tag words in each 16 KiB page
    call ems_select_page
    and di, 63
%else
    shr ax, 8
    add al, RAM_CACHE_BANK
    mov [GDT_DS:gdt+RAM_CACHE_SEG+4], al
%endif
    mov ax, RAM_CACHE_SEG
    ret

%ifdef CF_EMS_CACHE
ems_select_page:
    cmp al, [ems_cache_page]
    je .done
    push dx
    mov dx, EMS_PAGE_PORT
    out dx, al
    pop dx
    mov [ems_cache_page], al
    inc word [ems_cache_switches]
.done:
    ret

; Copy a stopped worker to or from its private EMS page.
; BX is the worker and AL is zero for a restore.
ems_swap_copy:
    push ds
    push es
    push ax
    mov ax, bx
    shr ax, 1
    add ax, EMS_PAGES-TTY_COUNT
    call ems_select_page
    pop ax
    mov cx, RAM_CACHE_SEG
    mov dx, [user_alias+bx]
    test al, al
    jz .copy
    xchg cx, dx
.copy:
    mov ds, cx
    mov es, dx
    xor si, si
    xor di, di
    mov cx, WORKER_BYTES/2
    rep movsw
    pop es
    pop ds
    ret
%endif

cf_ro_get:
    pusha
    mov bp, di
    call ram_cache_slot
    jc .missing
%if RAM_CACHE_KIB >= 256
    cmp [ram_cache_tags+bx], al
%else
    cmp [ram_cache_tags+di], dx
%endif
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
%if RAM_CACHE_KIB >= 256
    mov [ram_cache_tags+bx], al
%else
    mov [ram_cache_tags+di], dx
%endif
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
%if RAM_CACHE_KIB >= 256
    rep stosb
%else
    rep stosw
%endif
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
%ifdef CF_EMS_CACHE
    mov si, ems_cache_changes
    call tty_puts
    mov ax, [ems_cache_switches]
    call kdecimal
    mov si, kernel_newline
%else
    mov si, ram_cache_kib
%endif
.report:
    jmp tty_puts
.done:
    ret

ram_cache_capacity db ", capacity ",0
%ifdef CF_EMS_CACHE
%defstr ems_port_text EMS_PAGE_PORT
%defstr ems_frame_text EMS_PAGE_FRAME
ram_cache_boot db "ems0: Lo-tech at ",ems_port_text,", page frame ",ems_frame_text,13,10,0
ram_cache_on db "EMS CF cache hits ",0
ram_cache_off db "EMS CF cache disabled",13,10,0
ems_cache_changes db " KiB, bank switches ",0
%else
ram_cache_boot db "disk0: extended RAM read cache enabled",13,10,0
ram_cache_on db "RAM CF cache hits ",0
ram_cache_kib db " KiB",13,10,0
ram_cache_off db "RAM CF cache disabled",13,10,0
ram_cache_memory db "CF read cache:       ",0
%endif

%macro ram_cache_bss 0
ram_cache_available resb 1
ram_cache_disabled resb 1
ram_cache_hits resw 1
%ifdef CF_EMS_CACHE
ems_cache_page resb 1
ems_cache_switches resw 1
ems_swap_ready resb 1
%endif
%if RAM_CACHE_KIB >= 256
ram_cache_tags resb RAM_CACHE_SLOTS
%else
ram_cache_tags resw RAM_CACHE_SLOTS
%endif
%endmacro
