; The catalog is unpacked from the COM image. Read the remaining store
; from a DOS file so the worker and libc data leave room for kernel BSS.
%define NET_STORE_BYTES (SRC_CACHE_STORE-VFS_WORKER_IMAGE)

net_store_load:
    call fat_mount_primary
    jc .bad
    mov si, net_store_path
    mov cx, NET_STORE_BYTES
    call net_file_cluster
    jc .bad
    push es
    push word STORE_SEG
    pop es
    mov di, VFS_WORKER_IMAGE
    call net_file_read
    pop es
    jc .bad
    inc byte [net_store_ready]
    ret
.bad:
    mov si, net_store_error
    jmp boot_log

; Find the starting cluster of the file at DS:SI with exactly CX bytes.
; Preserve ES:DI for the copy destination.
net_file_cluster:
    push es
    push di
    push cx
    call fat_lookup
    pop dx
    pop di
    pop es
    jc .bad
    cmp ax, FS_FAT
    jne .bad
    test si, si
    jnz .bad
    cmp cx, dx
    jne .bad
    test bx, bx
    jz .bad
    ret
.bad:
    stc
    ret

; Copy CX bytes from the FAT chain beginning at BX into ES:DI.
net_file_read:
    xor bp, bp
.sector:
    pusha
    mov ax, bp
    xor dx, dx
    call fat_load_sector
    jc .read_failed
    test ax, ax
    jz .read_failed
    popa
    mov si, fat_buffer
    mov dx, cx
    cmp cx, 512
    jbe .copy
    mov cx, 512
.copy:
    sub dx, cx
    rep movsb
    mov cx, dx
    inc bp
    test dx, dx
    jnz .sector
    ret
.read_failed:
    popa
    stc
    ret

net_store_path db "/dos/286NET.RT",0
net_store_error db "286NET.RT missing or unreadable",13,10,0
