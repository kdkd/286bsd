; Read-only FAT16 on a single DOS primary partition of the CF master.
; Geometry and cluster numbers are always relative to that partition.
proc_fat_mount:
    test bx, bx
    jnz syscall.invalid
    call fat_mount_primary
    jc syscall.invalid
    jmp vfs_empty

fat_mount_primary:
    cmp byte [fat_mounted], 0
    jne .ready
    xor bx, bx
    xor cx, cx
    mov di, swap_sector
    call ata_primary_read
    jc .bad
%ifdef CF_DOS_FILE_ONLY
    mov byte [ata_readable], 1
%endif
    cmp word [swap_sector+510], 0xaa55
    jne .bad
    mov si, swap_sector+446
    mov cx, 4
    xor di, di
.partition:
    mov al, [si+4]
    cmp al, 4
    je .match
    cmp al, 6
    je .match
    cmp al, 0x0e
    jne .next
.match:
    test di, di
    jnz .bad
    mov di, si
.next:
    add si, 16
    loop .partition
    test di, di
    jz .bad
    mov ax, [di+8]
    mov dx, [di+10]
    mov bx, ax
    or bx, dx
    jz .bad
    mov [fat_base], ax
    mov [fat_base+2], dx
    mov bx, [di+12]
    mov cx, [di+14]
    mov [fat_limit], bx
    mov [fat_limit+2], cx
    add ax, bx
    adc dx, cx
    jc .bad
    cmp dx, 0x1000
    ja .bad
    jb .boot
    test ax, ax
    jnz .bad
.boot:
%ifdef CF_COMMAND_OVERLAYS
    sub ax, 1
    sbb dx, 0
    call cf_partition_disjoint
    jc .bad
%endif
    mov byte [fat_cache_valid], 0
    xor ax, ax
    xor dx, dx
    call fat_read_sector
    jc .bad
    call fat_geometry
    jc .bad
    mov byte [fat_mounted], 1
.ready:
    clc
    ret
.bad:
    stc
    ret

fat_geometry:
    mov si, fat_buffer
    cmp word [si+510], 0xaa55
    jne .bad
    cmp word [si+11], 512
    jne .bad
    xor ax, ax
    mov al, [si+13]
    test ax, ax
    jz .bad
    mov dx, ax
    dec dx
    test dx, ax
    jnz .bad
    mov [fat_cluster_mask], dx
    mov [fat_cluster_sectors], ax
    xor cx, cx
.shift:
    shr ax, 1
    jc .shifted
    inc cx
    jmp .shift
.shifted:
    mov [fat_cluster_shift], cl
    mov bx, [si+14]
    test bx, bx
    jz .bad
    mov [fat_reserved], bx
    mov ax, [si+22]
    test ax, ax
    jz .bad
    mov [fat_sectors], ax
    xor cx, cx
    mov cl, [si+16]
    dec cx
    cmp cx, 1
    ja .bad
    inc cx
    mul cx
    add ax, bx
    adc dx, 0
    mov [fat_root], ax
    mov [fat_root+2], dx
    mov bx, [si+17]
    test bx, bx
    jz .bad
    test bl, 15
    jnz .bad
    shr bx, 4
    mov [fat_root_sectors], bx
    add ax, bx
    adc dx, 0
    mov [fat_data], ax
    mov [fat_data+2], dx
    mov ax, [si+19]
    xor dx, dx
    test ax, ax
    jnz .total
    mov ax, [si+32]
    mov dx, [si+34]
.total:
    cmp dx, [fat_limit+2]
    ja .bad
    jb .fit
    cmp ax, [fat_limit]
    ja .bad
.fit:
    mov [fat_limit], ax
    mov [fat_limit+2], dx
    sub ax, [fat_data]
    sbb dx, [fat_data+2]
    jc .bad
    mov cl, [fat_cluster_shift]
    xor ch, ch
    jcxz .count
.clusters:
    shr dx, 1
    rcr ax, 1
    loop .clusters
.count:
    test dx, dx
    jnz .bad
    cmp ax, 4085
    jb .bad
    cmp ax, 65524
    ja .bad
    inc ax
    mov [fat_last_cluster], ax
    shr ax, 8
    cmp ax, [fat_sectors]
    jae .bad
    clc
    ret
.bad:
    stc
    ret

; Read DX:AX relative to the volume. A separate cache keeps sequential
; short reads from repeating PIO and survives unrelated kernel I/O.
fat_read_sector:
    cmp dx, [fat_limit+2]
    ja .bad
    jb .read
    cmp ax, [fat_limit]
    jae .bad
.read:
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [fat_cache_bypass], 0
    jne .load
%endif
    cmp byte [fat_cache_valid], 0
    je .load
    cmp dx, [fat_cached_sector+2]
    jne .load
    cmp ax, [fat_cached_sector]
    je .cached
.load:
    mov byte [fat_cache_valid], 0
    mov [fat_cached_sector], ax
    mov [fat_cached_sector+2], dx
    pusha
    push es
    add ax, [fat_base]
    adc dx, [fat_base+2]
    mov bx, ax
    mov cx, dx
    mov ax, STORE_SEG
    mov di, FAT_CACHE_STORE
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [fat_cache_bypass], 0
    je .drive
    mov ax, KD
    mov di, fat_buffer
.drive:
%endif
    mov es, ax
    call ata_primary_read
    pop es
    popa
    jc .failed_io
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [fat_cache_bypass], 0
    je .cached
    clc
    ret
%endif
.cached:
    pusha
    push ds
    push es
    mov ax, STORE_SEG
    mov ds, ax
    mov si, FAT_CACHE_STORE
    mov ax, KD
    mov es, ax
    mov di, fat_buffer
    mov cx, 256
    rep movsw
    pop es
    pop ds
    popa
    mov byte [fat_cache_valid], 1
    clc
.failed_io:
    ret
.bad:
    stc
    ret

; BX is a cluster in a directory entry or a FAT link.
fat_valid_cluster:
    cmp bx, 2
    jb .bad
    cmp bx, 0xfff0
    jae .bad
    cmp bx, [fat_last_cluster]
    ja .bad
    clc
    ret
.bad:
    stc
    ret

%ifdef CF_COMMAND_OVERLAYS
; Keep FAT links after the spool banks, away from the executable staging area.
fat_link_store equ STORE_BYTES-512
%endif

fat_next_cluster:
    mov al, bh
    xor ah, ah
%ifdef CF_COMMAND_OVERLAYS
    push es
    push word STORE_SEG
    pop es
    inc ax                      ; Zero marks the cache empty at boot.
    cmp ax, [fat_link_sector]
    je .links
    push ax
    dec ax
%endif
    xor dx, dx
    add ax, [fat_reserved]
    adc dx, 0
    call fat_read_sector
%ifdef CF_COMMAND_OVERLAYS
    pop ax
    jc .link_error
    mov [fat_link_sector], ax
    pusha
    mov si, fat_buffer
    mov di, fat_link_store
    mov cx, 256
    rep movsw
    popa
.links:
    and bx, 255
    shl bx, 1
    mov bx, [es:bx+fat_link_store]
    pop es
%else
    jc .bad
    and bx, 255
    shl bx, 1
    mov bx, [fat_buffer+bx]
%endif
    cmp bx, 0xfff8
    jb fat_valid_cluster
    xor bx, bx
    ret
%ifdef CF_COMMAND_OVERLAYS
.link_error:
    pop es
%endif
.bad:
    stc
    ret

; Load sector DX:AX of the chain beginning at BX, or of the fixed root
; when BX is zero. Return 512 bytes in scratch, zero for end of chain,
; or carry on error. Cache the last cluster for sequential reads.
fat_load_sector:
    test bx, bx
    jnz .chain
    test dx, dx
    jnz .end
    cmp ax, [fat_root_sectors]
    jae .end
    add ax, [fat_root]
    adc dx, [fat_root+2]
    jmp .read
.chain:
    call fat_valid_cluster
    jc .bad
    mov di, ax
    and di, [fat_cluster_mask]
    mov cl, [fat_cluster_shift]
    xor ch, ch
    jcxz .index
.divide:
    shr dx, 1
    rcr ax, 1
    loop .divide
.index:
    test dx, dx
    jnz .bad
    mov si, ax
    add ax, 2
    jc .bad
    cmp ax, [fat_last_cluster]
    ja .bad
    xor cx, cx
    cmp bx, [fat_cache_file]
    jne .new
    cmp si, [fat_cache_index]
    jb .new
    mov cx, [fat_cache_index]
    mov bx, [fat_cache_cluster]
    jmp .walk
.new:
    mov [fat_cache_file], bx
    mov [fat_cache_cluster], bx
    mov [fat_cache_index], cx
    mov [fat_chain_anchor], bx
    mov word [fat_chain_span], 1
    mov [fat_chain_steps], cx
.walk:
    cmp cx, si
    je .cluster
    call fat_next_cluster
    jc .bad
    test bx, bx
    jz .chain_end
    ; Brent cycle detection uses the links already read by the walker.
    cmp bx, [fat_chain_anchor]
    je .bad
    inc word [fat_chain_steps]
    mov ax, [fat_chain_steps]
    cmp ax, [fat_chain_span]
    jb .advance
    mov [fat_chain_anchor], bx
    mov word [fat_chain_steps], 0
    shl word [fat_chain_span], 1
.advance:
    inc cx
    jmp .walk
.cluster:
    mov [fat_cache_index], cx
    mov [fat_cache_cluster], bx
    lea ax, [bx-2]
    mul word [fat_cluster_sectors]
    add ax, di
    adc dx, 0
    add ax, [fat_data]
    adc dx, [fat_data+2]
.read:
    call fat_read_sector
    mov ax, 512
    ret
.end:
    xor ax, ax
    ret
.chain_end:
    mov word [fat_cache_file], 0
    jmp .end
.bad:
    mov word [fat_cache_file], 0
    stc
    ret

; Carry clear for the mount point or a pathname beneath it.
fat_owns_path:
    cmp word [si], '/m'
    jne .bad
    cmp word [si+2], 'nt'
    jne .bad
    cmp word [si+4], '/d'
    jne .bad
    cmp word [si+6], 'os'
    jne .bad
    cmp byte [si+FAT_MOUNT_BYTES], 0
    je .yes
    cmp byte [si+FAT_MOUNT_BYTES], '/'
    jne .bad
.yes:
    clc
    ret
.bad:
    stc
    ret

; Look up a canonical path at DS:SI. Return AX kind, BX starting cluster,
; and SI:CX file length. DI locates the short entry, or zero for /mnt/dos.
; Directory traversal may reuse the packet buffer.
fat_lookup:
    cmp byte [fat_mounted], 0
    je .bad
    call fat_owns_path
    jc .bad
    push ss
    pop es
    mov di, FAT_PATH
    mov cx, FILE_NAME
.copy:
    lodsb
    stosb
    test al, al
    jz .start
    loop .copy
    jmp .bad
.start:
    push ds
    pop es
    mov si, FAT_PATH+FAT_MOUNT_BYTES
    mov word [fat_parent], 0
    cmp byte [ss:si], 0
    jne .component
    xor bx, bx
    xor cx, cx
    xor si, si
    xor di, di
    mov ax, FS_DIR
    ret
.component:
    inc si
%ifdef CF_COMMAND_OVERLAYS
    mov [fat_lookup_start], si
%endif
    call fat_component
%ifdef CF_COMMAND_OVERLAYS
    mov byte [fat_lookup_short], 0
    jc .name_span
    inc byte [fat_lookup_short]
.name_span:
    mov si, [fat_lookup_start]
.long_component:
    cmp byte [ss:si], 0
    je .find
    cmp byte [ss:si], '/'
    je .find
    inc si
    jmp .long_component
.find:
%else
    jc .bad
%endif
    push si
    call fat_find_name
    pop si
    jc .bad
    mov bx, [di+FAT_ENTRY_CLUSTER]
    test byte [di+FAT_ENTRY_ATTR], 0x10
    jz .file
    call fat_valid_cluster
    jc .bad
    cmp byte [ss:si], 0
    jne .descend
    xor cx, cx
    xor si, si
    mov ax, FS_DIR
    ret
.descend:
    mov [fat_parent], bx
    jmp .component
.file:
    cmp byte [ss:si], 0
    jne .bad
    mov cx, [di+FAT_ENTRY_LENGTH]
    mov si, [di+FAT_ENTRY_LENGTH+2]
    mov ax, FS_FAT
    clc
    ret
.bad:
    stc
    ret

; Convert one ASCII 8.3 component to its space-padded on-disk form.
fat_component:
    mov di, fat_name
    mov al, ' '
    mov cx, 11
    rep stosb
    mov di, fat_name
    mov cx, 8
    call .field
    jc .done
    cmp di, fat_name
    je .bad
    cmp byte [ss:si], '.'
    jne .end
    inc si
    mov di, fat_name+8
    mov cx, 3
    call .field
    jc .done
    cmp di, fat_name+8
    je .bad
.end:
    cmp byte [ss:si], '/'
    je .accept
    cmp byte [ss:si], 0
    jne .bad
.accept:
    clc
.done:
    ret
.field:
    mov al, [ss:si]
    cmp al, '.'
    je .accept
    cmp al, '/'
    je .accept
    test al, al
    jz .accept
    cmp al, 33
    jb .bad
    cmp al, 126
    ja .bad
    jcxz .bad
    cmp al, 'a'
    jb .store
    cmp al, 'z'
    ja .store
    sub al, 32
.store:
    stosb
    inc si
    dec cx
    jmp .field
.bad:
    stc
    ret

fat_find_name:
%ifdef CF_COMMAND_OVERLAYS
    xor ax, ax
    xor dx, dx
.entry:
    mov bx, [fat_parent]
    call fat_dir_entry
    jc .missing
    test ax, ax
    jz .missing
    cmp byte [fat_lookup_short], 0
    je .long
    mov si, fat_name
    mov cx, 11
    push di
    repe cmpsb
    pop di
    je .found
.long:
    mov si, fat_lfn_name
    cmp byte [fat_lfn_ready], 0
    je .next
    mov bx, [fat_lookup_start]
.match:
    lodsb
    call fat_ascii_lower
    mov dl, al
    mov al, [ss:bx]
    call fat_ascii_lower
    test dl, dl
    jz .last
    cmp al, dl
    jne .next
    inc bx
    jmp .match
.last:
    test al, al
    jz .found
    cmp al, '/'
    je .found
.next:
    mov ax, [fat_dir_index]
    mov dx, [fat_dir_index+2]
    jmp .entry
.missing:
    stc
    ret
.found:
    clc
    ret
%else
    xor ax, ax
    mov [fat_dir_sector], ax
    mov [fat_dir_sector+2], ax
.sector:
    mov bx, [fat_parent]
    mov ax, [fat_dir_sector]
    mov dx, [fat_dir_sector+2]
    call fat_load_sector
    jc .missing
    test ax, ax
    jz .missing
    mov di, fat_buffer
.entry:
    cmp byte [di], 0
    je .missing
    cmp byte [di], 0xe5
    je .next
    test byte [di+FAT_ENTRY_ATTR], 8
    jnz .next
    mov si, fat_name
    mov cx, 11
    push di
    repe cmpsb
    pop di
    je .found
.next:
    add di, FAT_ENTRY_BYTES
    cmp di, fat_buffer+512
    jb .entry
    add word [fat_dir_sector], 1
    adc word [fat_dir_sector+2], 0
    jmp .sector
.missing:
    stc
    ret
.found:
    clc
    ret
%endif

%ifdef CF_COMMAND_OVERLAYS
%include "fat-lfn.inc"
%include "fat-dir.inc"
%endif

; Shell lookup takes a canonical pathname in DX. Return AX kind,
; DX first cluster and SI:CX size. With CX=FAT_MTIME, return BX time and DI date.
proc_fat_lookup:
    cmp bx, 2*TTY_COUNT
    jae syscall.invalid
    mov si, [bp+F_DX]
    mov dx, [user_sizes+bx]
    mov di, vfs_input
    mov es, [user_alias+bx]
    call copy_user_path
    jc syscall.invalid
    mov si, vfs_input
    call fat_lookup
    jc syscall.invalid
    mov [bp+F_DX], bx
%ifdef CF_COMMAND_OVERLAYS
    cmp word [bp+F_CX], FAT_MTIME
    jne .size
    xor bx, bx
    xor dx, dx
    test di, di
    jz .timestamp
    mov bx, [di+FAT_ENTRY_TIME]
    mov dx, [di+FAT_ENTRY_DATE]
.timestamp:
    mov [bp+F_BX], bx
    mov [bp+F_DI], dx
.size:
%endif
    mov [bp+F_CX], cx
    mov [bp+F_SI], si
    jmp sys_return

; Shell block read, with BX the first cluster, DI:SI the sector index,
; and DX the caller's 512-byte buffer. Return the count or zero at EOF.
proc_fat_sector:
    cmp bx, 2*TTY_COUNT
    jae syscall.invalid
    cmp byte [fat_mounted], 0
    je syscall.invalid
    mov di, [bp+F_DX]
    mov ax, [user_sizes+bx]
    sub ax, 512
    cmp di, ax
    ja syscall.invalid
    mov bx, [bp+F_BX]
    mov ax, [bp+F_SI]
    mov dx, [bp+F_DI]
    call fat_load_sector
    jc syscall.invalid
    test ax, ax
    jz sys_return
    mov bx, [current]
    mov es, [user_alias+bx]
    mov di, [bp+F_DX]
    mov si, fat_buffer
    mov cx, 256
    rep movsw
    jmp sys_return

%ifdef CF_COMMAND_OVERLAYS
; Return the number of data clusters and the sectors per cluster.
proc_fat_geometry:
    cmp byte [fat_mounted], 0
    je syscall.invalid
    mov ax, [fat_last_cluster]
    dec ax
    mov cx, [fat_cluster_sectors]
    mov [bp+F_CX], cx
    jmp sys_return

; Count free data clusters in one sector of the first FAT. The caller
; can reschedule between sectors on a large volume.
proc_fat_free:
    cmp byte [fat_mounted], 0
    je syscall.invalid
    mov ax, [bp+F_CX]
    cmp ax, 255
    ja syscall.invalid
    mov bx, ax
    shl bx, 8
    mov cx, [fat_last_cluster]
    sub cx, bx
    jc syscall.invalid
    inc cx
    cmp cx, 256
    jbe .range
    mov cx, 256
.range:
    mov si, fat_buffer
    test bx, bx
    jnz .read
    add si, 4
    sub cx, 2
.read:
    xor dx, dx
    add ax, [fat_reserved]
    adc dx, 0
    call fat_read_sector
    jc syscall.invalid
    xor bx, bx
.entry:
    lodsw
    test ax, ax
    jnz .next
    inc bx
.next:
    loop .entry
    mov ax, bx
    jmp sys_return
%endif

; Native file read, using the descriptor's 32-bit byte position.
fat_fd_read:
    mov ax, [ss:di+VFS_SIZE]
    mov dx, [ss:di+VFS_SIZE_HIGH]
    sub ax, [ss:di+VFS_POS]
    sbb dx, [ss:di+VFS_POS_HIGH]
    jc vfs_empty
    test dx, dx
    jnz .sector
    cmp cx, ax
    jbe .sector
    mov cx, ax
.sector:
    test cx, cx
    jz vfs_empty
    mov bx, [ss:di+2]
    test bx, bx
    jz syscall.invalid
    mov ax, [ss:di+VFS_POS]
    mov dx, [ss:di+VFS_POS_HIGH]
    mov si, ax
    and si, 511
    push ax
    mov ax, 512
    sub ax, si
    cmp cx, ax
    jbe .count
    mov cx, ax
.count:
    pop ax
    push cx
    push si
    push di
    mov cx, 9
.index:
    shr dx, 1
    rcr ax, 1
    loop .index
    call fat_load_sector
    pop bx
    pop si
    pop cx
    jc syscall.invalid
    test ax, ax
    jz syscall.invalid
    add si, fat_buffer
    mov di, [bp+F_DX]
    mov ax, cx
    rep movsb
    add [ss:bx+VFS_POS], ax
    adc word [ss:bx+VFS_POS_HIGH], 0
    jmp sys_return

%macro fat_bss 0
fat_mounted resb 1
fat_base resd 1
fat_limit resd 1
fat_reserved resw 1
fat_sectors resw 1
fat_root resd 1
fat_root_sectors resw 1
fat_data resd 1
fat_last_cluster resw 1
fat_cluster_sectors resw 1
fat_cluster_mask resw 1
fat_cluster_shift resb 1
fat_cache_file resw 1
fat_cache_index resw 1
fat_cache_cluster resw 1
fat_chain_anchor resw 1
fat_chain_span resw 1
fat_chain_steps resw 1
fat_parent resw 1
fat_dir_sector resd 1
fat_name resb 11
%ifdef CF_COMMAND_OVERLAYS
fat_lookup_start resw 1
fat_lookup_short resb 1
fat_lfn_bss
fat_directory_bss
%endif
fat_cache_valid resb 1
%ifdef CF_COMMAND_OVERLAYS
fat_cache_bypass resb 1
fat_link_sector resw 1
%endif
fat_cached_sector resd 1
fat_buffer equ swap_sector
%endmacro
