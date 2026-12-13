%define DIR_FIXED_FILE_START 512
%define DIR_RAM_START 1024
%define DIR_SOURCE_START 1536

; Fixed, RAM and source directories share the canonical pathname index.
; Cache the open directory's current path for just this syscall.
vfs_directory_path:
    mov byte [vfs_path], 0
    mov di, [vfs_dir_descriptor]
    mov si, [ss:di+2]
    mov ax, ROOT_CATALOG_SEG
    mov es, ax
    mov ax, [ss:di+VFS_SIZE]
    cmp ax, VFS_DIR_FIXED
    je .copy
    cmp ax, VFS_DIR_RAM
    je .ram
    cmp ax, VFS_DIR_SOURCE
    je .source
    clc
    ret
.ram:
    mov si, [ss:si+RAM_FILE]
    cmp si, -1
    je .done
    push word STORE_SEG
    pop es
    jmp .copy
.source:
    mov ax, [ss:di+VFS_SIZE_HIGH]
    cmp ax, [src_generation]
    jne .bad
    cmp si, [src_count]
    jae .bad
    call src_record_address
    jc .bad
    cmp byte [es:si], FS_DIR
    jne .bad
    inc si
.copy:
    mov di, vfs_path
    mov cx, FILE_NAME
.byte:
    mov al, [es:si]
    mov [di], al
    test al, al
    jz .done
    inc si
    inc di
    loop .byte
.bad:
    stc
    ret
.done:
    clc
    ret

vfs_directory_plain:
    cmp byte [vfs_path], 0
    je vfs_directory_end
.next:
    mov ax, STORE_SEG
    mov es, ax
    mov bx, [vfs_dir_cursor]
    cmp bx, DIR_FIXED_FILE_START
    jb .fixed_directory
    cmp bx, DIR_RAM_START
    jb .fixed_file
    cmp bx, DIR_SOURCE_START
    jb .ram
    jmp .source
.fixed_directory:
    push word ROOT_CATALOG_SEG
    pop es
    sub bx, 2
    mov di, VFS_CATALOG_OFFSET+root_dirs_offset
.skip_fixed:
    cmp di, VFS_CATALOG_OFFSET+root_dirs_offset+root_dirs_bytes
    jae .start_files
    test bx, bx
    jz .fixed_candidate
    dec bx
    mov cx, FILE_NAME
    xor al, al
    repne scasb
    jmp .skip_fixed
.fixed_candidate:
    mov si, di
    mov bl, DIR_TYPE_DIR
    jmp .match
.start_files:
    mov word [vfs_dir_cursor], DIR_FIXED_FILE_START
    jmp .next
.fixed_file:
    sub bx, DIR_FIXED_FILE_START
    imul bx, bx, ROOT_META_BYTES
    cmp bx, root_files_bytes
    ja .mounts
    je .null
    push word ROOT_CATALOG_SEG
    pop es
    mov si, [es:VFS_CATALOG_OFFSET+bx]
    and si, ROOT_NAME_MASK
    add si, VFS_CATALOG_OFFSET
    mov bl, DIR_TYPE_REG
    jmp .match
.null:
    mov si, vfs_null
.device_name:
    push ds
    pop es
    mov bl, DIR_TYPE_CHR
    jmp .match
.mounts:
    cmp bx, root_files_bytes+ROOT_META_BYTES
    jne .spool
    cmp byte [fat_mounted], 0
    je .advance
    mov si, dir_dos_path
    jmp .mount_name
.spool:
    cmp bx, root_files_bytes+2*ROOT_META_BYTES
    jne .tty
    cmp byte [spool_ready], 0
    je .advance
    mov si, dir_spool_path
.mount_name:
    push ds
    pop es
    mov bl, DIR_TYPE_DIR
    jmp .match
.tty:
    cmp bx, root_files_bytes+3*ROOT_META_BYTES
    jne .zero
    mov si, vfs_tty
    jmp .device_name
.zero:
    cmp bx, root_files_bytes+4*ROOT_META_BYTES
    jne .start_ram
    mov si, vfs_zero
    jmp .device_name
.start_ram:
    mov word [vfs_dir_cursor], DIR_RAM_START
    jmp .next
.ram:
    sub bx, DIR_RAM_START
    cmp bx, SHARED_COUNT
    jb .shared
    sub bx, SHARED_COUNT
    cmp bx, FILE_COUNT
    jae .start_source
    mov di, [current]
    tty_slot di
    mov di, [session_user+di]
    dec di
    cmp di, HOME_ACCOUNTS
    jae .start_source
    imul di, di, HOME_SIZE
    add di, SHARED_SIZE
    jmp .ram_record
.shared:
    xor di, di
.ram_record:
    imul si, bx, FILE_SIZE
    add si, di
    mov bl, DIR_TYPE_REG
    cmp byte [es:si+FILE_KIND], FS_DIR
    jne .match
    mov bl, DIR_TYPE_DIR
    jmp .match
.start_source:
    mov word [vfs_dir_cursor], DIR_SOURCE_START
    jmp .next
.source:
    ; The disk catalog extends /usr and /var.
    mov si, vfs_path
    mov ax, [si]
    cmp ax, '/u'
    je .usr
    cmp ax, '/v'
    jne vfs_directory_end
    jmp .source_volume
.usr:
    cmp word [si+2], 'sr'
    jne .source_volume
    cmp byte [si+4], 0
    jne .source_volume
    cmp bx, DIR_SPOOL_START+1
    ja .usr_entry
    ; Reserve a cursor for the catalog's /usr/local before spool files.
    mov word [vfs_dir_cursor], DIR_SPOOL_START+1
    mov si, dir_local_path
    call src_lookup_record
    jc .usr_spool
    cmp byte [es:di], FS_DIR
    jne .usr_spool
    lea si, [di+6]             ; Skip the record type and /usr/.
    mov ax, DIR_SPOOL_START+2
    mov cx, 6
    mov bl, DIR_TYPE_DIR
    clc
    ret
.usr_spool:
    inc word [vfs_dir_cursor]
.usr_entry:
    cmp byte [spool_ready], 0
    je vfs_directory_end
    xor dx, dx
    xor si, si
    jmp vfs_directory_spool.root_entry
.source_volume:
    cmp bx, DIR_SOURCE_START
    jne .source_entry
    cmp word [src_count], 0
    je vfs_directory_end
    call src_lookup_record
    jnc .source_begin
    test di, di
    jz .failed
    mov bx, cx
.source_begin:
    add bx, DIR_SOURCE_START
    mov [vfs_dir_cursor], bx
.source_entry:
    sub bx, DIR_SOURCE_START
    cmp bx, [src_count]
    jae vfs_directory_end
    mov si, bx
    call src_record_address
    jc .failed
    mov bl, DIR_TYPE_REG
    cmp byte [es:si], FS_DIR
    jne .source_name
    mov bl, DIR_TYPE_DIR
.source_name:
    inc si
    push si
    call vfs_directory_child
    pop di
    jnc .source_child
    jz vfs_directory_end
    jmp .advance
.source_child:
    call vfs_directory_fixed_exists
    jnc .advance
    jmp .found
.match:
    call vfs_directory_child
    jnc .found
.advance:
    inc word [vfs_dir_cursor]
    jmp .next
.found:
    mov ax, [vfs_dir_cursor]
    inc ax
    clc
    ret
.failed:
    stc
    ret

; Compare the path in ES:SI with a NUL-terminated prefix in DS:DI.
vfs_directory_prefix:
    push si
.next:
    mov al, [di]
    test al, al
    jz .boundary
    cmp al, [es:si]
    jne .no
    inc si
    inc di
    jmp .next
.boundary:
    mov al, [es:si]
    test al, al
    jz .yes
    cmp al, '/'
    jne .no
.yes:
    clc
    pop si
    ret
.no:
    stc
    pop si
    ret

; Strip the parent path and accept a single nonempty name component.
; After a miss, ZF identifies names beyond the directory's sorted prefix.
vfs_directory_child:
    mov di, vfs_path
    cmp word [di], '/'
    je .root
.parent:
    mov al, [di]
    test al, al
    jz .separator
    cmp al, [es:si]
    jb .after
    jne .no
    inc si
    inc di
    jmp .parent
.separator:
.root:
    cmp byte [es:si], '/'
    ja .after
    jne .no
    inc si
    mov di, si
    xor cx, cx
.name:
    mov al, [es:di]
    test al, al
    jz .end
    cmp al, '/'
    je .no
    inc cx
    cmp cx, FILE_NAME
    jae .no
    inc di
    jmp .name
.end:
    jcxz .no
    inc cx
    clc
    ret
.after:
    xor al, al
    stc
    ret
.no:
    or al, 1
    stc
    ret

; Source directory entries often repeat a fixed parent or manual page.
; DI holds the complete candidate path in STORE, and ES selects STORE.
vfs_directory_fixed_exists:
    pusha
    push ds
    push es
    push es
    pop ds
    push word ROOT_CATALOG_SEG
    pop es
    mov dx, di
    mov di, VFS_CATALOG_OFFSET+root_dirs_offset
.directory:
    cmp di, VFS_CATALOG_OFFSET+root_dirs_offset+root_dirs_bytes
    jae .files
    mov si, dx
    call vfs_name_equal
    je .yes
    mov cx, FILE_NAME
    xor al, al
    repne scasb
    jmp .directory
.files:
    mov si, dx
    call vfs_locate_meta
    jmp .done
.yes:
    clc
.done:
    pop es
    pop ds
    popa
    ret

dir_local_path db "/usr/local",0
dir_dos_path db FAT_MOUNT_PATH,0
dir_spool_path db "/spool",0
