; BH selects a work extent, and BL selects a sector within that extent.
; These anonymous slots belong to the calling shell.
spool_work_open:
    call spool_work_select
    jc syscall.invalid
    cmp word [spool_work_record+bx], 0
    jne .reset
    push bx
    mov ax, STORE_SEG
    mov es, ax
    call spool_free_slot
    pop si
    jc syscall.invalid
    mov [spool_work_record+si], bx
    shr bx, 6
    inc byte [ss:SPOOL_REFS+bx-1]
    mov bx, si
.reset:
    mov word [spool_work_pages+bx], 0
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
    call spool_work_select
    jc syscall.invalid
    cmp si, [spool_work_pages+bx]
    jae syscall.invalid
    call spool_work_address
    jc syscall.invalid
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
    call spool_work_select
    cmp si, [spool_work_pages+bx]
    jb .done
    inc word [spool_work_pages+bx]
.done:
    jmp vfs_empty

spool_work_address:
    push ax
    push bx
    mov bx, [current]
    mov cx, 512
    call vfs_user_span
    pop bx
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

%macro spool_work_bss 0
spool_work_record resw TTY_COUNT*SPOOL_WORK_EXTENTS
spool_work_pages resw TTY_COUNT*SPOOL_WORK_EXTENTS
%endmacro
