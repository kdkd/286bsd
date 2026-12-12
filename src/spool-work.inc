; BH selects a work extent, and BL selects a sector within that extent.
; These anonymous slots belong to the calling shell.
%define SPOOL_WORK_RAM_RECORD 1
%if SPOOL_EXTENT_SECTORS != 128
    %error Each RAM work extent uses one 64 KiB segment
%endif

spool_work_open:
    call spool_work_select
    jc syscall.invalid
    cmp word [ss:SPOOL_WORK_RECORD+bx], 0
    jne .reset
    call spool_work_ram_available
    jc .disk
    mov word [ss:SPOOL_WORK_RECORD+bx], SPOOL_WORK_RAM_RECORD
    jmp .reset
.disk:
    push bx
    mov ax, STORE_SEG
    mov es, ax
    call spool_free_slot
    pop si
    jc syscall.invalid
    mov [ss:SPOOL_WORK_RECORD+si], bx
    shr bx, 6
    inc byte [ss:SPOOL_REFS+bx-1]
    mov bx, si
.reset:
    mov word [ss:SPOOL_WORK_PAGES+bx], 0
    jmp vfs_empty

spool_work_close:
    call spool_work_select
    jc syscall.invalid
    call spool_work_release_extent
    jmp vfs_empty

spool_work_release:
    push bx
    push cx
    mov cx, SPOOL_WORK_EXTENTS
.next:
    call spool_work_release_extent
    add bx, 2*TTY_COUNT
    loop .next
    pop cx
    pop bx
    ret

spool_work_release_extent:
    push di
    xor di, di
    xchg di, [ss:SPOOL_WORK_RECORD+bx]
    cmp di, SPOOL_WORK_RAM_RECORD
    jbe .done
    shr di, 6
    dec byte [ss:SPOOL_REFS+di-1]
.done:
    pop di
    ret

; Pages append in order and may subsequently be rewritten. Reads can
; only see pages written since the current shell opened its extent.
spool_work_read:
    call spool_work_select
    jc syscall.invalid
    cmp si, [ss:SPOOL_WORK_PAGES+bx]
    jae syscall.invalid
    call spool_work_address
    jc syscall.invalid
    cmp ax, SPOOL_WORK_RAM_RECORD
    jne .disk
    call spool_work_ram_span
    push ds
    mov ds, ax
    rep movsw
    pop ds
    jmp vfs_empty
.disk:
    xor si, si
    mov cx, 512
    call cf_read_cached
    jc syscall.invalid
    jmp vfs_empty

spool_work_write:
    call spool_work_select
    jc syscall.invalid
    cmp si, SPOOL_EXTENT_SECTORS
    jae syscall.invalid
    cmp si, [ss:SPOOL_WORK_PAGES+bx]
    ja syscall.invalid
    call spool_work_address
    jc syscall.invalid
    cmp ax, SPOOL_WORK_RAM_RECORD
    jne .disk
    call spool_work_ram_span
    push ds
    push es
    pop ds
    mov es, ax
    xchg si, di
    rep movsw
    pop ds
    jmp .count
.disk:
    call cf_cache_lookup
    jc .transfer
    mov word [cf_cache_lba+bx], 0
.transfer:
    mov al, 0x30
    mov si, di
    ; Anonymous work pages are read back during the command and discarded.
    inc byte [ata_skip_flush]
    push ds
    push es
    pop ds
    call ata_transfer
    pop ds
    dec byte [ata_skip_flush]
    jc syscall.invalid
.count:
    mov bx, [current]
    call spool_work_select
    cmp si, [ss:SPOOL_WORK_PAGES+bx]
    jb .done
    inc word [ss:SPOOL_WORK_PAGES+bx]
.done:
    jmp vfs_empty

spool_work_address:
    push bx
    mov bx, [current]
    mov cx, 512
    call vfs_user_span
    pop bx
    jc .done
    mov ax, [ss:SPOOL_WORK_RECORD+bx]
    test ax, ax
    jz .missing
    cmp ax, SPOOL_WORK_RAM_RECORD
    je .ready
    mov bx, ax
    call spool_data_lba
    add dx, si
    mov cx, 1
.ready:
    clc
.done:
    ret
.missing:
    stc
    jmp .done

; Use a kernel-only selector for the calling shell's 64 KiB work extent.
; The window base is reloaded on each synchronous 512-byte transfer.
spool_work_ram_span:
    mov ax, bx
    shr ax, 1
    add al, SPOOL_WORK_RAM_BANK
    mov [GDT_DS:gdt+SPOOL_WORK_SEG+4], al
    mov ax, SPOOL_WORK_SEG
    shl si, 9
    mov cx, 256
    ret

spool_work_ram_available:
    cmp word [boot_high], 0
    je .unavailable
    cmp word [boot_extended], SPOOL_WORK_RAM_REQUIRED
    ret
.unavailable:
    stc
    ret

; Select the calling shell's record and return the local sector in SI.
spool_work_select:
    mov ax, [bp+F_BX]
    mov si, ax
    and si, 255
    mov al, ah
    xor ah, ah
    cmp al, SPOOL_WORK_EXTENTS
    jae .invalid
    imul ax, 2*TTY_COUNT
    add bx, ax
    clc
    ret
.invalid:
    stc
    ret
