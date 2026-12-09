; The catalog is unpacked from the COM image. Read the remaining store
; from a DOS file so the worker and libc data leave room for kernel BSS.
%define NET_STORE_BYTES (SRC_CACHE_STORE-VFS_WORKER_IMAGE)

net_store_load:
    call fat_mount_primary
    jc .bad
    mov si, net_store_path
    call fat_lookup
    jc .bad
    cmp ax, FS_FAT
    jne .bad
    test si, si
    jnz .bad
    cmp cx, NET_STORE_BYTES
    jne .bad
    test bx, bx
    jz .bad
    push es
    push word STORE_SEG
    pop es
    mov di, VFS_WORKER_IMAGE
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
    pop es
    inc byte [net_store_ready]
    ret
.read_failed:
    popa
    pop es
.bad:
    mov si, net_store_error
    jmp boot_log

net_store_path db "/dos/286NET.RT",0
net_store_error db "286NET.RT missing or unreadable",13,10,0
