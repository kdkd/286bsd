; The shell passes a directory cluster, raw 32-bit slot index, and name
; buffer. Return kind, child cluster, size, and the next raw slot index.
; With CX=FAT_MTIME, append the timestamp at the end of the name buffer.
proc_fat_next:
    cmp bx, 2*TTY_COUNT
    jae syscall.invalid
    mov cx, FILE_NAME
    cmp word [bp+F_CX], FAT_MTIME
    jne .span
    add cx, 4
.span:
    call vfs_user_span
    jc syscall.invalid
    push di
    mov bx, [bp+F_BX]
    mov ax, [bp+F_SI]
    mov dx, [bp+F_DI]
    call fat_dir_entry
    jc .error
    test ax, ax
    jz .done
    mov bx, [current]
    mov es, [user_alias+bx]
    cmp word [bp+F_CX], FAT_MTIME
    jne .result
    mov bx, [bp+F_DX]
    mov dx, [di+FAT_ENTRY_TIME]
    mov [es:bx+FILE_NAME], dx
    mov dx, [di+FAT_ENTRY_DATE]
    mov [es:bx+FILE_NAME+2], dx
.result:
    mov bx, [di+FAT_ENTRY_CLUSTER]
    mov [bp+F_BX], bx
    mov dx, [di+FAT_ENTRY_LENGTH]
    mov [bp+F_CX], dx
    mov dx, [di+FAT_ENTRY_LENGTH+2]
    mov [bp+F_DX], dx
    mov dx, [fat_dir_index]
    mov [bp+F_SI], dx
    mov dx, [fat_dir_index+2]
    mov [bp+F_DI], dx
    pop di
    rep movsb
    jmp sys_return
.done:
    pop di
    jmp sys_return
.error:
    pop di
    jmp syscall.invalid

; Read the next visible entry of BX at or after raw index DX:AX. On
; success DI locates the short entry, and DS:SI names it (CX bytes
; including NUL). AX is the file kind, or zero at end of directory.
fat_dir_entry:
    cmp byte [fat_mounted], 0
    je .error
    mov [fat_dir_cluster], bx
    mov [fat_dir_index], ax
    mov [fat_dir_index+2], dx
    call fat_lfn_reset
.next:
    mov ax, [fat_dir_index]
    mov dx, [fat_dir_index+2]
    mov di, ax
    %rep 4
        shr dx, 1
        rcr ax, 1
    %endrep
    mov bx, [fat_dir_cluster]
    push di
    call fat_load_sector
    pop di
    jc .error
    test ax, ax
    jz .end
    and di, 15
    shl di, 5
    add di, fat_buffer
    add word [fat_dir_index], 1
    adc word [fat_dir_index+2], 0
    jc .error
    cmp byte [di], 0
    je .end
    cmp byte [di], 0xe5
    je .discard
    cmp byte [di+FAT_ENTRY_ATTR], FAT_LFN_ATTR
    je .long
    cmp byte [di], '.'
    je .discard
    test byte [di+FAT_ENTRY_ATTR], 8
    jnz .discard
    push ds
    pop es
    call fat_lfn_name_for
    jnc .name
    call fat_lfn_reset
    call fat_format_short
.name:
    push di
    mov di, si
    mov cx, FILE_NAME
    xor al, al
    repne scasb
    mov cx, di
    sub cx, si
    pop di
    mov ax, FS_FAT
    test byte [di+FAT_ENTRY_ATTR], 0x10
    jz .ok
    mov ax, FS_DIR
.ok:
    clc
    ret
.long:
    call fat_lfn_piece
    jmp .next
.discard:
    call fat_lfn_reset
    jmp .next
.end:
    xor ax, ax
    ret
.error:
    stc
    ret

fat_format_short:
    push di
    mov si, di
    mov di, fat_dir_name
    mov cx, 8
    call .field
    add si, cx
    cmp byte [si], ' '
    je .finish
    mov al, '.'
    stosb
    mov cx, 3
    call .field
.finish:
    xor al, al
    stosb
    mov si, fat_dir_name
    pop di
    ret
.field:
    cmp byte [si], ' '
    je .done
    lodsb
    cmp al, 33
    jb .replace
    cmp al, 126
    jbe .copy
.replace:
    mov al, '?'
.copy:
    stosb
    loop .field
.done:
    ret

fat_ascii_lower:
    cmp al, 'A'
    jb .done
    cmp al, 'Z'
    ja .done
    or al, 0x20
.done:
    ret

%macro fat_directory_bss 0
fat_dir_cluster resw 1
fat_dir_index resd 1
fat_dir_name resb 13
%endmacro
