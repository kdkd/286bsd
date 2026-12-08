; One unnamed work extent per shell, independent of staged output and
; pipes. The file directory never exposes the reserved slot.
spool_work_open:
    cmp word [spool_work_record+bx], 0
    jne .reset
    mov ax, STORE_SEG
    mov es, ax
    call spool_free_slot
    jc syscall.invalid
    mov si, [current]
    mov [spool_work_record+si], bx
    shr bx, 6
    inc byte [ss:SPOOL_REFS+bx-1]
    mov bx, si
.reset:
    mov word [spool_work_pages+bx], 0
    jmp vfs_empty

spool_work_close:
    call spool_work_release
    jmp vfs_empty

spool_work_release:
    push di
    xor di, di
    xchg di, [spool_work_record+bx]
    test di, di
    jz .done
    shr di, 6
    dec byte [ss:SPOOL_REFS+di-1]
.done:
    pop di
    ret

; Pages append in order and may subsequently be rewritten. Reads can
; only see pages written since the current shell opened its extent.
spool_work_read:
    mov si, [bp+F_BX]
    cmp si, [spool_work_pages+bx]
    jae syscall.invalid
    mov ax, 0x20
    call spool_work_address
    jc syscall.invalid
    call ata_transfer
    jc syscall.invalid
    jmp vfs_empty

spool_work_write:
    mov si, [bp+F_BX]
    cmp si, SPOOL_MAX/512
    jae syscall.invalid
    cmp si, [spool_work_pages+bx]
    ja syscall.invalid
    mov ax, 0x30
    call spool_work_address
    jc syscall.invalid
    call cf_cache_lookup
    jc .transfer
    mov word [cf_cache_lba+bx], 0
.transfer:
    mov al, 0x30
    mov si, di
    push ds
    push es
    pop ds
    call ata_transfer
    pop ds
    jc syscall.invalid
    mov bx, [current]
    mov ax, [bp+F_BX]
    cmp ax, [spool_work_pages+bx]
    jb .done
    inc word [spool_work_pages+bx]
.done:
    jmp vfs_empty

spool_work_address:
    push ax
    mov cx, 512
    call vfs_user_span
    jc .done
    mov bx, [spool_work_record+bx]
    test bx, bx
    jz .missing
    call spool_data_lba
    add dx, si
    mov cx, 1
    clc
.done:
    pop ax
    ret
.missing:
    stc
    jmp .done

%macro spool_work_bss 0
spool_work_record resw TTY_COUNT
spool_work_pages resw TTY_COUNT
%endmacro
