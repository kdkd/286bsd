%define DIR_HEADER_BYTES 8
%define DIR_FSID_PRIVATE_HOME 6
DIR_SPOOL_START equ 3072

vfs_open_directory:
    mov si, vfs_path
    call vfs_lookup_directory
    jc .done
    cmp cx, VFS_DIR_RAM
    je .ram
    cmp cx, VFS_DIR_SPOOL
    jne .ready
    test dx, dx
    jz .ready
    mov bx, dx
    shr bx, 6
    inc byte [ss:SPOOL_REFS+bx-1]
.ready:
    mov ax, VFS_DIRECTORY
    clc
.done:
    ret
.ram:
    call ram_open
    jc .done
    mov cx, VFS_DIR_RAM
    xor si, si
    jmp .ready

vfs_directory_seek:
    cmp word [bp+F_CX], SEEK_SET
    je .set
    cmp word [bp+F_CX], SEEK_CUR
    jne syscall.invalid
    cmp word [bp+F_DX], 0
    jne syscall.invalid
    mov ax, [ss:di+VFS_POS]
    jmp sys_return
.set:
    mov ax, [bp+F_DX]
    test ax, ax
    js syscall.invalid
    mov [ss:di+VFS_POS], ax
    jmp sys_return

; Return a mount identity for the directory named by DX.
proc_dirfsid:
    call vfs_copy_path
    jc .invalid
    call vfs_lookup_directory
    jc .invalid
    mov ax, cx
    cmp ax, VFS_DIR_FAT
    jbe .result                 ; /usr (also /spool) or /mnt/dos
    push ds
    pop es
    mov si, vfs_path
    cmp word [src_count], 0
    je .usr
    mov di, .source_mount
    call vfs_directory_prefix
    mov al, VFS_DIR_SOURCE
    jnc .result
.usr:
    cmp byte [spool_ready], 0
    je .ram
    mov di, .usr_mount
    call vfs_directory_prefix
    mov al, VFS_DIR_SPOOL
    jnc .result
.ram:
    mov di, .tmp_mount
    call vfs_directory_prefix
    mov al, VFS_DIR_RAM
    jnc .result
    mov di, .root_mount
    call vfs_directory_prefix
    jnc .private
    mov di, .home_mount
    call vfs_directory_prefix
    jnc .private
    mov al, VFS_DIR_FIXED
.result:
    jmp sys_return
.private:
    mov al, DIR_FSID_PRIVATE_HOME
    jmp .result
.invalid:
    jmp syscall.invalid
.source_mount db "/usr/src",0
.usr_mount db "/usr",0
.tmp_mount db "/tmp",0
.root_mount db "/root",0
.home_mount db "/home",0

; BX is the descriptor number, DX the output buffer, CX its capacity and flags,
; and SI points to the four-byte base entry position.
proc_getdirentries:
    call vfs_descriptor
    jc syscall.invalid
    cmp byte [ss:di], VFS_DIRECTORY
    jne syscall.invalid
    mov [vfs_dir_descriptor], di
    mov ax, [ss:di+VFS_POS]
    mov [vfs_dir_cursor], ax
    mov [vfs_dir_base], ax
    mov si, [bp+F_SI]
    test si, si
    jz syscall.invalid
    mov ax, [user_sizes+bx]
    sub ax, 4
    cmp si, ax
    ja syscall.invalid
    cmp word [bp+F_DX], 0
    je syscall.invalid
    push word [bp+F_CX]
    and byte [bp+F_CX+1], ~(DIRENT_ONE >> 8) & 0xff
    call vfs_user_buffer
    pop word [bp+F_CX]
    jc syscall.invalid
    call vfs_directory_path
    jc syscall.invalid
    mov word [vfs_dir_written], 0
.next:
    mov word [vfs_dir_inode_high], 0
    mov ax, [vfs_dir_cursor]
    mov [vfs_dir_restart], ax
    call vfs_directory_next
    jc syscall.invalid
    jcxz .done
    call vfs_directory_emit
    jc .full
    inc word [vfs_dir_cursor]
    jz .overflow
    test byte [bp+F_CX+1], DIRENT_ONE >> 8
    jz .next
    jmp .done
.overflow:
    dec word [vfs_dir_cursor]
    jmp .done
.full:
    cmp word [vfs_dir_written], 0
    je syscall.invalid
    mov di, [vfs_dir_descriptor]
    cmp word [ss:di+VFS_SIZE], VFS_DIR_FAT
    jne .done
    mov ax, [vfs_dir_restart]
    mov [vfs_dir_cursor], ax
.done:
    mov di, [vfs_dir_descriptor]
    mov ax, [vfs_dir_cursor]
    mov [ss:di+VFS_POS], ax
    mov bx, [current]
    mov es, [user_alias+bx]
    mov si, [bp+F_SI]
    mov ax, [vfs_dir_base]
    mov [es:si], ax
    mov word [es:si+2], 0
    mov ax, [vfs_dir_written]
    jmp sys_return

; Return ES:SI as the name, CX its size including NUL, AX its file number,
; and BL its dirent type. CX zero means the directory is exhausted.
vfs_directory_next:
    mov ax, [vfs_dir_cursor]
    cmp ax, 2
    jae .backend
    push ds
    pop es
    mov si, dir_dot
    mov cx, 2
    test ax, ax
    jz .dot
    mov si, dir_dotdot
    inc cx
.dot:
    inc ax
    mov bl, DIR_TYPE_DIR
    clc
    ret
.backend:
    mov di, [vfs_dir_descriptor]
    cmp word [ss:di+VFS_SIZE], VFS_DIR_SPOOL
    je vfs_directory_spool
    cmp word [ss:di+VFS_SIZE], VFS_DIR_FAT
    je vfs_directory_fat
    jmp vfs_directory_plain

vfs_directory_spool:
    mov dx, [ss:di+2]
    shr dx, 6
    mov si, [ss:di+VFS_SIZE_HIGH]
.root_entry:
    mov ax, STORE_SEG
    mov es, ax
.next:
    mov bx, [vfs_dir_cursor]
    mov di, [vfs_dir_descriptor]
    cmp word [ss:di+VFS_SIZE], VFS_DIR_SPOOL
    je .index
    sub bx, DIR_SPOOL_START
.index:
    dec bx
    cmp bx, SPOOL_WIDE_GROUPS*8
    jae vfs_directory_end
    shl bx, 6
    cmp bx, [spool_limit]
    jae vfs_directory_end
    call spool_record_address
    jc .advance
    cmp byte [es:di], 0
    je .advance
    cmp word [vfs_dir_cursor], DIR_SPOOL_START
    jb .format
    push si
    mov si, di
    call spool_usr_reserved_name
    pop si
    jc .advance
.format:
    cmp byte [spool_ready], SPOOL_FORMAT_DIRS
    jb .flat
    mov al, [es:di+SPOOL_PARENT_SLOT]
    and al, SPOOL_SLOT_MASK
    cmp al, dl
    jne .advance
    cmp si, [es:di+SPOOL_PARENT_ID]
    jne .advance
    mov cx, SPOOL_PARENT_SLOT
    jmp .name
.flat:
    mov cx, SPOOL_LENGTH
.name:
    mov ax, di
    push dx
    mov dx, cx
    push ax
    xor al, al
    repne scasb
    pop di
    jne .invalid
    sub dx, cx
    mov cx, dx
    pop dx
    mov si, di
    mov ax, bx
    mov bl, DIR_TYPE_REG
    call spool_is_directory
    jz .found
    mov bl, DIR_TYPE_DIR
.found:
    clc
    ret
.invalid:
    pop dx
    stc
    ret
.advance:
    inc word [vfs_dir_cursor]
    jmp .next

vfs_directory_fat:
    mov ax, [vfs_dir_cursor]
    cmp ax, 0xffff
    je vfs_directory_end
    sub ax, 2
    xor dx, dx
    mov di, [vfs_dir_descriptor]
    mov bx, [ss:di+2]
    call fat_dir_entry
    jc .done
    test ax, ax
    jz vfs_directory_end
    mov bl, DIR_TYPE_REG
    cmp ax, FS_DIR
    jne .number
    mov bl, DIR_TYPE_DIR
.number:
    cmp word [fat_dir_index+2], 0
    jne .end
    mov di, [fat_dir_index]
    cmp di, 0xfffe
    jae .end
    lea ax, [di+1]              ; raw short slot plus the two dot entries
    mov [vfs_dir_cursor], ax
    ; Number the entry by its sector and slot within the FAT volume.
    mov ax, [fat_cached_sector]
    mov dx, [fat_cached_sector+2]
    %rep 4
        shl ax, 1
        rcl dx, 1
    %endrep
    dec di
    and di, 15
    add ax, di
    adc dx, 0
    mov [vfs_dir_inode_high], dx
    clc
.done:
    ret
.end:
    mov word [vfs_dir_cursor], 0xffff
    jmp vfs_directory_end

vfs_directory_end:
    xor cx, cx
    ret

; Append a complete, four-byte-aligned dirent to the checked user buffer.
vfs_directory_emit:
    push ds
    push ax
    mov ax, cx
    add ax, DIR_HEADER_BYTES+3
    and ax, -4
    mov di, [vfs_dir_written]
    add di, ax
    jc .full
    mov dx, [bp+F_CX]
    and dh, ~(DIRENT_ONE >> 8) & 0xff
    cmp di, dx
    ja .full
    xchg di, [vfs_dir_written]
    add di, [bp+F_DX]
    mov dx, ax
    push es
    push bx
    mov bx, [current]
    mov es, [user_alias+bx]
    pop bx
    pop ds
    pop ax
    stosw
    mov ax, [cs:vfs_dir_inode_high]
    stosw
    mov ax, dx
    stosw
    mov al, bl
    mov ah, cl
    dec ah
    stosw
    sub dx, DIR_HEADER_BYTES
    sub dx, cx
    rep movsb
    mov cx, dx
    xor al, al
    rep stosb
    pop ds
    clc
    ret
.full:
    pop ax
    pop ds
    stc
    ret

dir_dot db ".",0
dir_dotdot db "..",0

%include "vfs-dir-plain.inc"

%macro vfs_directory_bss 0
vfs_dir_descriptor resw 1
vfs_dir_cursor resw 1
vfs_dir_restart resw 1
vfs_dir_base resw 1
vfs_dir_written resw 1
vfs_dir_inode_high resw 1
%endmacro
