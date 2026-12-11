; Load the server catalog and worker store before starting the shell.
%define NET_STORE_BYTES (SRC_CACHE_STORE-VFS_WORKER_IMAGE)

%ifdef CF_NET_DISK_CATALOG
net_catalog_sectors equ (net_catalog_bytes+511)/512
%if net_catalog_bytes != VFS_CATALOG_BYTES || VFS_ROOT_BYTES != 0
    %error The server catalog does not match the store layout
%endif
%if CF_NET_CATALOG_LBA+net_catalog_sectors > CF_NET_RUNTIME_LBA || net_catalog_sectors*512 > NETBUF_BYTES
    %error The server catalog exceeds its CF extent or staging buffer
%endif

net_catalog_load:
    push es
    cmp byte [cf_root_ready], 0
    je .bad
    ; Use the idle network buffers until the catalog checksum is verified.
    push word NETBUF_SEG
    pop es
    xor di, di
    mov dx, CF_NET_CATALOG_LBA
    mov cx, net_catalog_sectors
    mov al, 0x20
    call ata_transfer
    jc .bad
    xor si, si
    mov cx, net_catalog_sectors*512
    call disk_checksum_at
    cmp ax, net_catalog_checksum
    jne .bad
    push ds
    push es
    pop ds
    push word ROOT_CATALOG_SEG
    pop es
    xor di, di
    mov cx, net_catalog_bytes
    rep movsb
    pop ds
    pop es
    clc
    ret
.bad:
    pop es
    mov si, net_catalog_error
    call boot_log
    stc
    ret

net_catalog_error db "CF server catalog unreadable or damaged",13,10,0
%endif

%ifdef REBUILT_SHELL
    %define CF_NET_DISK_STORE 1
%endif
%ifdef CF_NET_DISK_STORE
net_runtime_sectors equ (net_runtime_bytes+511)/512
%if net_runtime_bytes != NET_STORE_BYTES
    %error The rebuilt server runtime does not match the store layout
%endif
%if CF_NET_RUNTIME_LBA+net_runtime_sectors > CF_SHELL_EXTRA_LBA
    %error The rebuilt server runtime overlaps other CF extents
%endif

net_store_load:
    cmp byte [cf_root_ready], 0
    je .bad
    push es
    push word STORE_SEG
    pop es
    mov di, VFS_WORKER_IMAGE
    mov dx, CF_NET_RUNTIME_LBA
    mov cx, net_runtime_sectors
    mov al, 0x20
    call ata_transfer
    jc .restore
    mov si, VFS_WORKER_IMAGE
    mov cx, net_runtime_sectors*512
    call disk_checksum_at
    cmp ax, net_runtime_checksum
    jne .restore
    pop es
    inc byte [net_store_ready]
    ret
.restore:
    pop es
.bad:
    mov si, net_store_error
    jmp boot_log

net_store_error db "CF server runtime unreadable or damaged",13,10,0
%else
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
%endif
