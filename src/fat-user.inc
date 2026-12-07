cmd_mount_msdos:
    cmp byte [si], 0
    jne .failed
    sys SYS_FAT_MOUNT
    test ax, ax
    jnz .failed
    say fat_mount_ok
    jmp ok
.failed:
    say fat_mount_error
    mov ax, 1
    ret
fat_mount_ok db "Mounted primary FAT16 partition on /dos (read-only)",13,10,0
fat_mount_error db "mount_msdos: requires the CF build, console and one primary FAT16 partition",13,10,0

%ifdef CF_ROOT
; Keep SI at the pathname. Cache the file attributes for the shell tools.
fat_stat:
%ifdef CF_COMMAND_OVERLAYS
    xor cx, cx
fat_stat_options:
%endif
    cmp word [si], '/d'
    jne .missing
    cmp word [si+2], 'os'
    jne .missing
    push si
    mov dx, si
    sys SYS_FAT_LOOKUP
    mov [U(fat_cluster)], dx
    mov [U(fat_length)], cx
    mov [U(fat_length)+2], si
    pop si
    cmp ax, -1
    je .missing
    clc
    ret
.missing:
    stc
    ret

fat_open_small:
    call fat_stat
    jc .done
    cmp ax, FS_FAT
    jne .missing
    cmp word [U(fat_length)+2], 0
    jne .missing
    cmp cx, FILE_CAPACITY
    ja .missing
    jcxz .result
    call fat_rewind
    push si
    call fat_block
    pop si
    cmp ax, 512
    jne .missing
.result:
    mov cx, [U(fat_length)]
    mov si, U(root_buffer_a)
    mov bx, cx
    mov byte [si+bx], 0
    clc
.done:
    ret
.missing:
    stc
    ret

fat_stream_open:
    cmp ax, FS_FAT
    jne fat_open_small.missing
    call fat_rewind
    mov word [U(stream_read)], U(fat_chunk)
%ifdef CF_EXTENDED_IO
    mov dx, [U(fat_length)+2]
%endif
    clc
    ret

fat_chunk:
    mov ax, [U(fat_length)]
    or ax, [U(fat_length)+2]
    jz .empty
    call fat_block
    cmp ax, 512
    jne .error
    mov cx, ax
    cmp word [U(fat_length)+2], 0
    jne .bytes
    cmp cx, [U(fat_length)]
    jbe .bytes
    mov cx, [U(fat_length)]
.bytes:
    sub [U(fat_length)], cx
    sbb word [U(fat_length)+2], 0
    mov si, U(root_buffer_a)
    clc
    ret
.empty:
    xor cx, cx
    ret
.error:
    stc
    ret

%ifdef CF_COMMAND_OVERLAYS
; Return the packed modification date in DX, time in AX and file type in CX.
file_mtime:
    cmp byte [si], 0
    je .missing
    call resolve_path
    jc .missing
    mov cx, FAT_MTIME
    call fat_stat_options
    jc .spool
    mov cx, ax
    cmp cx, FS_FAT
    jne .fat_stamp
    mov cx, FS_TEXT
.fat_stamp:
    mov ax, bx
    mov dx, di
    jmp .dated
.spool:
    mov dx, si
    mov cx, SPOOL_MTIME
    sys SYS_SPOOL_DIRECTORY
    cmp ax, -1
    je .missing
.dated:
    test dx, dx
    jz .missing
    clc
    ret
.missing:
    stc
    ret

; Keep this iterator resident for ls, browse, and pathname completion.
fat_list:
    mov [U(ls_time)], bx
    mov [U(ls_date)], di
    cmp ax, FS_DIR
    je .directory
    mov dx, FS_FAT
    mov ax, [U(fat_length)+2]
    call [U(listing_consumer)]
    jmp ok
.directory:
    call ls_directory_mode
    jnz ls_report_directory
    call fat_rewind
.next:
    mov cx, FAT_MTIME
    call fat_dir_step
    test ax, ax
    jz ok
    cmp ax, -1
    je ls_scan_error
    mov bx, [si+FILE_NAME]
    mov [U(ls_time)], bx
    mov bx, [si+FILE_NAME+2]
    mov [U(ls_date)], bx
    xchg ax, dx
    cmp dx, FS_DIR
    jne .entry
    xor cx, cx
    xor ax, ax
.entry:
    call [U(listing_consumer)]
    jmp .next

; Iterate with the same raw 32-bit slot cursor used by the kernel lookup.
fat_dir_step:
    mov bx, [U(fat_cluster)]
    mov si, [U(fat_block_index)]
    mov di, [U(fat_block_index)+2]
    mov dx, U(fat_short_name)
    sys SYS_FAT_NEXT
    mov [U(fat_block_index)], si
    mov [U(fat_block_index)+2], di
    mov si, U(fat_short_name)
    ret
%else
fat_list:
    cmp ax, FS_DIR
    je .directory
    mov ax, [U(fat_length)]
    mov dx, [U(fat_length)+2]
    mov bx, U(mode_readonly)
    call fat_print_entry
    jmp ok
.directory:
    call fat_rewind
.sector:
    call fat_block
    test ax, ax
    jz ok
    cmp ax, 512
    jne file_error
    mov bx, U(root_buffer_a)
.entry:
    mov al, [bx]
    test al, al
    jz ok
    cmp al, 0xe5
    je .next
    cmp al, '.'
    je .next
    test byte [bx+FAT_ENTRY_ATTR], 8
    jnz .next
    push bx
    call fat_list_entry
    pop bx
.next:
    add bx, FAT_ENTRY_BYTES
    cmp bx, U(root_buffer_a)+512
    jb .entry
    jmp .sector

fat_list_entry:
    call fat_entry_name
    jc .empty
    mov ax, [bx+FAT_ENTRY_LENGTH]
    mov dx, [bx+FAT_ENTRY_LENGTH+2]
    test byte [bx+FAT_ENTRY_ATTR], 0x10
    mov bx, U(mode_readonly)
    jz fat_print_entry
    mov bx, U(mode_dir)
    xor ax, ax
    xor dx, dx
    jmp fat_print_entry
.empty:
    ret

; Format the short name at BX. Return the name in SI and its end in DI.
fat_entry_name:
    mov si, bx
    mov di, U(fat_short_name)
    mov cx, 8
    call .name
    cmp di, U(fat_short_name)
    je .empty
    lea si, [bx+8]
    cmp byte [si], ' '
    je .finish
    mov al, '.'
    stosb
    mov cx, 3
    call .name
.finish:
    xor al, al
    stosb
    mov si, U(fat_short_name)
    clc
    ret
.empty:
    stc
    ret
.name:
    lodsb
    cmp al, ' '
    je .done
    cmp al, 33
    jb .replace
    cmp al, 126
    jbe .store
.replace:
    mov al, '?'
.store:
    stosb
    loop .name
.done:
    ret

; Name in SI, mode string in BX, size in DX:AX.
fat_print_entry:
%ifdef SHELL_FULL
    cmp word [U(listing_consumer)], 0
    je .ordinary
    mov cx, ax
    mov ax, dx
    mov dx, FS_TEXT
    cmp bx, U(mode_dir)
    jne .consumer
    mov dx, FS_DIR
.consumer:
    jmp [U(listing_consumer)]
.ordinary:
%endif
    cmp byte [U(long_listing)], 0
    je .name
    push si
    push ax
    push dx
    mov si, bx
    call print
    pop dx
    pop ax
    call print_dword
    call print_space
    pop si
.name:
    call print
    say newline
    ret
%endif

fat_rewind:
    xor ax, ax
    mov [U(fat_block_index)], ax
    mov [U(fat_block_index)+2], ax
    ret

fat_block:
    mov bx, [U(fat_cluster)]
    mov si, [U(fat_block_index)]
    mov di, [U(fat_block_index)+2]
    mov dx, U(root_buffer_a)
    sys SYS_FAT_SECTOR
    add word [U(fat_block_index)], 1
    adc word [U(fat_block_index)+2], 0
    ret

%ifndef CF_COMMAND_OVERLAYS
fat_cluster dw 0
fat_length dd 0
fat_block_index dd 0
%endif
fat_short_name equ sort_table
fat_root_path db "/dos",0
%endif
