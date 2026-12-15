; Stat reports the type and logical length. Both calls take the result
; buffer in DX. Path-based stat takes the path in DI.
proc_stat:
    cmp bx, 2*TTY_COUNT
    jb .invalid
    mov si, [bp+F_DI]
    call vfs_copy_path_from_si
    jc .invalid
    call spool_path
    jnc .spool
    call fat_owns_path
    jnc .fat
    call vfs_lookup_directory
    jnc vfs_stat_directory
    mov si, vfs_path
    mov bx, [current]
    call vfs_lookup_ram
    jnc .ram
    call vfs_lookup_fixed
    jc .invalid
    cmp ax, VFS_NULL
    je vfs_stat_character
%ifdef CF_COMMAND_OVERLAYS
    cmp ax, VFS_TTY
    je vfs_stat_character
%endif
    jmp vfs_stat_small_file
.ram:
    mov cx, [es:di+FILE_LENGTH]
    jmp vfs_stat_small_file
.spool:
    cmp byte [si], 0
    je vfs_stat_directory
    call spool_select
    jc .invalid
    call spool_find
    jc .invalid
    call spool_is_directory
    jnz vfs_stat_directory
    mov cx, [es:di+SPOOL_LENGTH]
%ifdef CF_COMMAND_OVERLAYS
    jmp vfs_stat_spool_file
%else
    jmp vfs_stat_small_file
%endif
.fat:
    call fat_lookup
    jc .invalid
    cmp ax, FS_DIR
    je vfs_stat_directory
    jmp vfs_stat_fat_file
.invalid:
    jmp syscall.invalid

proc_fstat:
    cmp word [bp+F_BX], 2
    ja .file
    cmp bx, 2*TTY_COUNT
    jb .invalid
%ifdef CF_COMMAND_OVERLAYS
    mov si, [bp+F_BX]
    call vfs_stdio_handle
    cmp word [ss:di], 0
    jne .file
%endif
    call vfs_terminal_fd
    jc vfs_stat_character
.fifo:
    mov ax, ST_TYPE_FIFO
    jmp vfs_stat_empty
.file:
    call vfs_descriptor
    jc .invalid
%ifdef CF_COMMAND_OVERLAYS
    test byte [ss:di+VFS_MODE], VFS_MODE_PIPE
    jnz .fifo
    cmp byte [ss:di], VFS_DIRECTORY
    je vfs_stat_directory
    cmp byte [ss:di], VFS_PIPE
    je vfs_stat_fifo
    cmp byte [ss:di], VFS_TTY
    je vfs_stat_character
%endif
    cmp byte [ss:di], VFS_NULL
    je vfs_stat_character
%ifdef CF_NATIVE_SOCKETS
    cmp byte [ss:di], VFS_UDP
    je vfs_stat_socket
    cmp byte [ss:di], VFS_TCP
    je vfs_stat_socket
    cmp byte [ss:di], VFS_TCP_LISTENER
    je vfs_stat_socket
%endif
    cmp byte [ss:di], VFS_SPOOL
    je .spool
    cmp byte [ss:di], VFS_RAM
    je .ram
    mov cx, [ss:di+VFS_SIZE]
    mov si, [ss:di+VFS_SIZE_HIGH]
    cmp byte [ss:di], VFS_FAT
    je vfs_stat_fat_file
    jmp vfs_stat_file
.spool:
    call spool_fd_length
%ifdef CF_COMMAND_OVERLAYS
    mov cx, ax
    jmp vfs_stat_spool_file
%else
    jmp .live
%endif
.ram:
    mov bx, [ss:di+2]
    call ram_location
.live:
    mov cx, ax
    jmp vfs_stat_small_file
.invalid:
    jmp syscall.invalid

%ifdef CF_COMMAND_OVERLAYS
vfs_stat_spool_file:
    push es
    push word STORE_SEG
    pop es
    call spool_read_exec_mode
    pop es
    cmp al, SPOOL_EXEC_ALLOW
    je .executable
    cmp al, SPOOL_EXEC_DENY
    jne vfs_stat_small_file
    mov ax, ST_TYPE_FILE | 0o644
    jmp .report
.executable:
    mov ax, ST_TYPE_FILE | 0o755
.report:
    xor si, si
    jmp vfs_stat_report
%endif

vfs_stat_directory:
    ; Directory lookup permits traversal and listing.
    mov ax, ST_TYPE_DIR | 0o555
    jmp vfs_stat_empty
%ifdef CF_COMMAND_OVERLAYS
vfs_stat_fifo:
    mov ax, ST_TYPE_FIFO
    jmp vfs_stat_empty
%endif
vfs_stat_character:
    mov ax, ST_TYPE_CHAR
%ifdef CF_NATIVE_SOCKETS
    jmp vfs_stat_empty
vfs_stat_socket:
    mov ax, 0o140000
%endif
vfs_stat_empty:
    xor cx, cx
    xor si, si
    jmp vfs_stat_report
vfs_stat_small_file:
    xor si, si
vfs_stat_file:
    mov ax, ST_TYPE_FILE
    jmp vfs_stat_report
vfs_stat_fat_file:
    ; DOS files can be read or passed to exec on the read-only mount.
    mov ax, ST_TYPE_FILE | 0o555
vfs_stat_report:
    cmp word [bp+F_DX], 0
    je .invalid
    push ax
    push cx
    mov bx, [current]
    mov cx, STAT_BYTES
    call vfs_user_span
    pop cx
    pop ax
    jc .invalid
    mov [es:di], ax
    mov [es:di+2], cx
    mov [es:di+4], si
    jmp vfs_empty
.invalid:
    jmp syscall.invalid
