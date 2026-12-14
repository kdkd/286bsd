; Shell keys are offsets at eight bytes per record in every build.
; Split CF packs records into six bytes and supplies their pathnames.
proc_root_read:
    cmp bx, 2*TTY_COUNT
    jae .invalid
    mov si, [bp+F_BX]
%ifdef CF_COMMAND_OVERLAYS
    cmp si, ROOT_LOOKUP_PATH
    je .lookup
%endif
.catalog:
    test si, VFS_META-1
    jnz .invalid
%ifdef CF_COMMAND_OVERLAYS
    mov ax, si
    shr ax, 2
    sub si, ax
%endif
    cmp si, root_files_bytes
    jae .invalid
    add si, VFS_CATALOG_OFFSET
    mov di, [bp+F_DX]
    mov ax, ROOT_CATALOG_SEG
    mov es, ax
%ifdef CF_COMMAND_OVERLAYS
    cmp di, shell_system_path_buf
    je .name
%endif
    call root_meta_fields
%ifdef CF_COMMAND_OVERLAYS
    ; A null buffer in SYS_ROOT_READ requests the file length.
    cmp word [bp+F_AX], SYS_ROOT_READ
    jne .buffer
    test di, di
    jnz .buffer
    mov ax, cx
    jmp sys_return
.buffer:
%endif
    cmp di, root_buffer_a
    jne .invalid
    mov es, [user_alias+bx]
%ifdef CF_ROOT
%if CF_ROOT_EXTRA
    cmp ax, VFS_DISK_EXTRA
    je .root_required
%endif
%if CF_ROOT_THIRD
    cmp ax, VFS_DISK_THIRD
    je .root_required
%endif
    cmp ax, VFS_DISK
    jne .available
.root_required:
    cmp byte [cf_root_ready], 0
    je .invalid
.available:
%endif
%ifdef CF_COMMAND_OVERLAYS
    cmp word [bp+F_AX], SYS_SRC_READ
    je .range
    cmp cx, root_buffer_bytes
    jae .invalid
%endif
    push cx
    push di
    xor si, si
%ifdef CF_ROOT
    call vfs_read_all
    jc .failed
%else
    call vfs_read_span
%endif
    pop di
    pop ax
    add di, ax
    mov byte [es:di], 0
    jmp sys_return
%ifdef CF_ROOT
.failed:
    add sp, 4
%endif
.invalid:
    jmp syscall.invalid
%ifdef CF_COMMAND_OVERLAYS
.lookup:
    mov si, [bp+F_DX]
    ; Every catalog name ends within FILE_NAME bytes. A full span keeps
    ; comparisons inside the caller's segment even without a terminator.
    mov ax, [user_sizes+bx]
    sub ax, FILE_NAME
    jc .invalid
    cmp si, ax
    ja .invalid
    push ds
    mov ds, [user_alias+bx]
    call vfs_locate_meta
    pop ds
    jc .invalid
    mov ax, bx
    xor dx, dx
    mov cx, ROOT_META_BYTES
    div cx
    jmp sys_return
.name:
    mov si, [es:si]
    and si, ROOT_NAME_MASK
    mov es, [user_alias+bx]
    mov cx, FILE_NAME
    push ds
    push word ROOT_CATALOG_SEG
    pop ds
.name_byte:
    lodsb
    stosb
    test al, al
    jz .name_done
    loop .name_byte
    mov byte [es:di-1], 0
.name_done:
    pop ds
    jmp vfs_empty
.stream:
    cmp bx, 2*TTY_COUNT
    jae .invalid
    and si, ~SRC_ROOT_HANDLE
    jmp .catalog
.range:
    mov si, [bp+F_SI]
    sub cx, si
    jbe .eof
    mov bx, [bp+F_CX]
    cmp bx, KERNEL_COPY_LIMIT
    ja .invalid
    cmp cx, bx
    jbe .read
    mov cx, bx
.read:
    call vfs_read_all
    jc .invalid
    jmp sys_return
.eof:
    jmp vfs_empty
%endif

; ES:SI selects a metadata record. AX is the backend, DX the location,
; and CX the file length. Split CF encodes the backend above the name.
root_meta_fields:
%ifdef CF_COMMAND_OVERLAYS
    mov cx, [es:si+4]
    mov dx, [es:si+2]
    mov ax, [es:si]
    shr ax, ROOT_BACKEND_SHIFT
    push bx
    mov bx, ax
    shl bx, 1
    mov ax, [root_backends+bx]
    pop bx
%else
    mov cx, [es:si+6]
    mov dx, [es:si+4]
    mov ax, [es:si+2]
%endif
    ret

%ifdef CF_COMMAND_OVERLAYS
root_backends dw VFS_DISK, VFS_DISK_EXTRA, VFS_DISK_THIRD, VFS_ASSET
%endif

; BX is twice the process slot. DI locates its cwd and descriptor records.
vfs_worker_state:
    imul di, bx, VFS_STATE_BYTES/2
    add di, VFS_STATE_BASE
    ret

; Exec calls this with the parent's shell selector still loaded in DS.
vfs_init_worker:
    pusha
    push es
    mov ax, ss
    mov es, ax
    call vfs_worker_state
    mov si, cwd_path
    mov cx, FILE_NAME/2
    rep movsw
    mov byte [es:di-1], 0
    xor ax, ax
    mov cx, (VFS_STATE_BYTES-FILE_NAME)/2
    rep stosw
    pop es
    popa
    ret

proc_fd_open:
%ifndef CF_COMMAND_OVERLAYS
    cmp bx, 2*TTY_COUNT
    jb vfs_open_invalid
%endif
    mov ax, [bp+F_CX]
    test ax, ~(O_ACCMODE | O_APPEND | O_CREAT | O_TRUNC | O_EXCL) & 0xffff
    jnz vfs_open_invalid
    and ax, O_ACCMODE
    cmp ax, O_ACCMODE
    je vfs_open_invalid
    test ax, ax
    jnz .path
    test word [bp+F_CX], O_TRUNC
    jnz vfs_open_invalid
.path:
%ifdef CF_COMMAND_OVERLAYS
    cmp word [bp+F_DX], EXEC_INPUT_PIPE
    je vfs_open_capture
%endif
    call vfs_copy_path
    jc vfs_open_invalid
    mov bx, [current]
%ifdef CF_COMMAND_OVERLAYS
    call vfs_free_descriptor
    jc vfs_open_invalid
%else
    call vfs_worker_state
    add di, FILE_NAME
    mov cx, VFS_FDS
.slot:
    cmp word [ss:di], 0
    je .lookup
    add di, VFS_FD_BYTES
    loop .slot
    jmp vfs_open_invalid
%endif
.lookup:
    mov [vfs_open_slot], di
    call vfs_lookup
%ifdef CF_COMMAND_OVERLAYS
    jnc .opened
    cmp word [bp+F_CX], O_RDONLY
    jne vfs_open_invalid
    call vfs_open_directory
.opened:
%endif
    jc vfs_open_invalid
    call vfs_save_descriptor
vfs_open_result:
%ifdef CF_COMMAND_OVERLAYS
    call vfs_attach_description
    mov ax, [vfs_open_number]
%else
    mov ax, di
    mov bx, [current]
    call vfs_worker_state
    sub ax, di
    sub ax, FILE_NAME
%ifdef CF_ROOT
    mov dl, VFS_FD_BYTES
    div dl
%else
    shr ax, 3
%endif
    add ax, 3
%endif
    jmp sys_return
vfs_open_invalid:
    jmp syscall.invalid

%ifdef CF_COMMAND_OVERLAYS
; Pin the caller's spilled pipeline as a shell descriptor before starting
; another capture, which releases the traditional per-terminal input pin.
vfs_open_capture:
    cmp bx, 2*TTY_COUNT
    jae vfs_open_invalid
    cmp word [bp+F_CX], O_RDONLY
    jne vfs_open_invalid
    call vfs_free_descriptor
    jc vfs_open_invalid
    mov [vfs_open_slot], di
    mov ax, [bp+F_DI]
    test ax, ax
    jnz .buffer
    call vfs_pin_capture
    jc vfs_open_invalid
    mov ax, [vfs_open_number]
    jmp sys_return
.buffer:
    ; Shell functions share this copy path with shorter script snapshots.
    mov cx, [bp+F_SI]
    cmp cx, SHELL_FUNCTION_MAX
    ja vfs_open_invalid
    xchg di, ax
    call vfs_user_span.address
    jc vfs_open_invalid
    cmp cx, PIPE_CAPACITY
    ja .on_disk
    mov dx, RAM_PIPE_MARKER
    call ram_snapshot
    jc vfs_open_invalid
    mov di, dx
    mov word [ss:di+RAM_FILE], -1
.save:
    call vfs_save_descriptor
    jmp vfs_open_result
.on_disk:
    mov si, di
    call spool_write_anonymous
    jc vfs_open_invalid
    mov dx, bx
    mov ax, VFS_SPOOL
    jmp .save

; Find a numeric descriptor and an unused open file description.
; Neither is committed until the backend has opened successfully.
vfs_free_descriptor:
    cmp bx, 2*TTY_COUNT
    jae .allocate
    mov si, [bp+F_BX]
    cmp si, VFS_FD_AUTO
    je .allocate
    cmp si, VFS_FD_INTERNAL
    je .internal
    mov [vfs_open_number], si
    call vfs_find_handle
    jmp .checked
.allocate:
    call vfs_free_handle
    jmp .checked
.internal:
    call vfs_worker_state
    add di, FILE_NAME+2*VFS_FDS
    mov cx, VFS_STORAGE_FDS-VFS_FDS
    mov ax, VFS_SHELL_FD_LAST+1
    call vfs_free_handle.scan
.checked:
    jc .done
    mov [vfs_open_handle], di
    call vfs_free_description
.done:
    ret

vfs_free_handle:
    call vfs_worker_state
    add di, FILE_NAME
    mov cx, VFS_FDS
    mov ax, VFS_FDS+3
.scan:
    cmp word [ss:di], 0
    je .found
    add di, 2
    loop .scan
    stc
    ret
.found:
    sub ax, cx
    mov [vfs_open_number], ax
    clc
    ret

vfs_free_description:
    mov di, VFS_DESC_BASE
    mov cx, VFS_DESC_COUNT
.scan:
    cmp word [ss:di+VFS_DESC_REFS], 0
    je .free
    add di, VFS_DESC_BYTES
    loop .scan
    stc
    ret
.free:
    clc
    ret

vfs_attach_description:
    push si
    push di
    mov di, [vfs_open_handle]
    call vfs_unbind_handle
    pop di
    mov si, [vfs_open_handle]
    mov [ss:si], di
    mov word [ss:di+VFS_DESC_REFS], 1
    pop si
    ret

; Explicit shell descriptors survive launch with shared file offsets.
vfs_inherit_shell:
    push bx
    call vfs_worker_state
    push di
    mov bx, [current]
    call vfs_worker_state
    lea si, [di+FILE_NAME]
    pop di
    add di, FILE_NAME
    mov cx, VFS_FDS
.next:
    mov ax, [ss:si]
    mov [ss:di], ax
    test ax, ax
    jz .advance
    mov bx, ax
    inc word [ss:bx+VFS_DESC_REFS]
.advance:
    add si, 2
    add di, 2
    loop .next
    pop bx
    ret
%endif

vfs_save_descriptor:
    mov di, [vfs_open_slot]
    mov [ss:di], ax
    mov [ss:di+2], dx
    mov [ss:di+VFS_SIZE], cx
%ifdef CF_ROOT
    mov word [ss:di+VFS_POS_HIGH], 0
    cmp al, VFS_FAT
    je .wide
%ifdef CF_COMMAND_OVERLAYS
    cmp al, VFS_DIRECTORY
    je .wide
%endif
    xor si, si
.wide:
    mov [ss:di+VFS_SIZE_HIGH], si
%endif
    mov al, [bp+F_CX]
    and al, O_ACCMODE | O_APPEND
    mov [ss:di+VFS_MODE], al
    mov word [ss:di+VFS_POS], 0
    ret

%ifdef CF_COMMAND_OVERLAYS
; Bind the worker stdin to a path, pipe, or inherited descriptor.
vfs_bind_input:
    push bx
    call vfs_stdin_handle
    mov [vfs_open_handle], di
    mov bx, [current]
    mov es, [user_alias+bx]
    mov si, [bp+F_BX]
    mov si, [es:si+EXEC_LAUNCH_INPUT]
    test si, si
    jz .done
    cmp si, VFS_SHELL_FD_LAST
    jbe .descriptor
    call vfs_free_description
    jc .done
    mov [vfs_open_slot], di
    push word [bp+F_CX]
    mov word [bp+F_CX], O_RDONLY
    cmp si, EXEC_INPUT_PIPE
    je .pipe
    mov dx, USER_BYTES
    mov di, vfs_path
    call copy_user_path
    jc .restore
    call vfs_lookup
    jc .restore
    call vfs_save_descriptor
    call vfs_attach_description
.restore:
    pop word [bp+F_CX]
.done:
    pop bx
    ret
.descriptor:
    pop bx
    xor ax, ax
    jmp vfs_bind_output.duplicate_open
.pipe:
    call vfs_pin_capture
    jc .restore
    or byte [ss:di+VFS_MODE], VFS_MODE_PIPE
    jmp .restore

vfs_pin_capture:
    mov bx, [pipe_record+bx]
    test bx, bx
    jz .missing
    mov dx, bx
    shr bx, 6
    inc byte [ss:SPOOL_REFS+bx-1]
    mov ax, VFS_SPOOL
    xor cx, cx
    call vfs_save_descriptor
    call vfs_attach_description
    clc
    ret
.missing:
    stc
    ret

; Bind each worker output to the selected open description.
vfs_bind_output:
    mov di, [current]
    mov es, [user_alias+di]
    mov si, [bp+F_BX]
    mov cl, [es:si+EXEC_LAUNCH_FLAGS]
    mov ch, [es:si+EXEC_LAUNCH_ERROR_FD]
    test cl, EXEC_LAUNCH_QUIET
    jnz .quiet
    test ch, ch
    jz .stdout
    mov al, ch
    xor ah, ah
    mov si, ax
    mov ax, 2
    call .duplicate_open
    jc .done
    jmp .stdout
.quiet:
    mov si, 2
    mov ax, VFS_NULL | (O_WRONLY << 8)
    call .allocate
    jc .done
.stdout:
    shr cl, REDIRECT_FD_SHIFT
    jz .done
    xor ch, ch
    mov si, cx
    cmp si, 2
    je .alias_stderr
    mov ax, 1
    jmp .duplicate_open
.alias_stderr:
    call vfs_stdio_handle
    mov di, [ss:di]
    mov si, 1
    test di, di
    jnz .duplicate
    mov ax, VFS_TTY | ((O_WRONLY | VFS_MODE_STDERR) << 8)
.allocate:
    push cx
    call vfs_stdio_handle
    mov [vfs_open_handle], di
    call vfs_free_description
    jc .allocated
    mov [vfs_open_slot], di
    push ax
    xor ah, ah
    xor dx, dx
    xor cx, cx
    call vfs_save_descriptor
    pop ax
    mov [ss:di+VFS_MODE], ah
    call vfs_attach_description
    clc
.allocated:
    pop cx
.done:
    ret
.duplicate_open:
    push ax
    push bx
    cmp si, VFS_FDS+2
    jbe .lookup
    mov bx, [current]
.lookup:
    call vfs_descriptor_number
    pop bx
    pop si
    jc .done
.duplicate:
    push di
    call vfs_stdio_handle
    pop si
    call vfs_duplicate_handle
    clc
    ret

vfs_stdin_handle:
    xor si, si
vfs_stdio_handle:
    call vfs_worker_state
    add di, FILE_NAME+VFS_FDS*2
    add di, si
    add di, si
    ret
%endif

%ifdef CF_EXTENDED_IO
proc_chdir:
    cmp bx, 2*TTY_COUNT
    jb syscall.invalid
    call vfs_copy_path
    jc syscall.invalid
    call vfs_lookup_directory
    jc syscall.invalid
    mov bx, [current]
    call vfs_worker_state
    push ss
    pop es
    mov si, vfs_path
    mov cx, FILE_NAME/2
    rep movsw
    jmp vfs_empty

proc_getcwd:
    cmp bx, 2*TTY_COUNT
    jb .fail
    cmp word [bp+F_DX], 0
    je .fail
    call vfs_worker_state
    mov si, di
    push ss
    pop es
    mov cx, FILE_NAME
    xor ax, ax
    repne scasb
    jne .fail
    neg cx
    add cx, FILE_NAME
    cmp cx, [bp+F_CX]
    ja .fail
    call vfs_user_span
    jc .fail
    push ds
    push ss
    pop ds
    rep movsb
    pop ds
    mov ax, [bp+F_DX]
    jmp sys_return
.fail:
    jmp vfs_empty

vfs_lookup_directory:
    call spool_path
%ifdef CF_COMMAND_OVERLAYS
    jc .other
    cmp word [si-2], 'sr'
    jne .spool
    sub si, 4
.other:
%else
    jnc .spool
%endif
    call fat_owns_path
    jnc .fat
    mov ax, ROOT_CATALOG_SEG
    mov es, ax
    mov di, VFS_CATALOG_OFFSET+root_dirs_offset
.fixed:
    cmp di, VFS_CATALOG_OFFSET+root_dirs_offset+root_dirs_bytes
    jae .ram
    call vfs_name_equal
%ifdef CF_COMMAND_OVERLAYS
    je .static_directory
%else
    je .found
%endif
    mov cx, FILE_NAME
    xor al, al
    repne scasb
    jmp .fixed
.ram:
    mov bx, [current]
    call vfs_lookup_ram
    jc .source
    cmp word [es:di+FILE_KIND], FS_DIR
%ifdef CF_COMMAND_OVERLAYS
    je .ram_directory
%else
    je .found
%endif
    jmp .missing
.source:
    call src_lookup_record
    jc .missing
    cmp byte [es:di], FS_DIR
%ifdef CF_COMMAND_OVERLAYS
    je .source_directory
%else
    je .found
%endif
    jmp .missing
.spool:
    cmp byte [si], 0
%ifdef CF_COMMAND_OVERLAYS
    je .spool_root
%else
    je .found
%endif
    call spool_select
    jc .missing
    call spool_find
    jc .missing
    call spool_is_directory
%ifdef CF_COMMAND_OVERLAYS
    jz .missing
    mov dx, bx
    mov si, [es:di+SPOOL_ID]
    jmp .spool_kind
.spool_root:
    xor dx, dx
    xor si, si
.spool_kind:
    mov cx, VFS_DIR_SPOOL
    jmp .found
%else
    jnz .found
    jmp .missing
%endif
.fat:
    call fat_lookup
    jc .missing
    cmp ax, FS_DIR
    jne .missing
%ifdef CF_COMMAND_OVERLAYS
    mov dx, bx
    xor si, si
    mov cx, VFS_DIR_FAT
    jmp .found
.static_directory:
    mov dx, di
    mov cx, VFS_DIR_FIXED
    xor si, si
    jmp .found
.ram_directory:
    mov dx, di
    mov cx, VFS_DIR_RAM
    xor si, si
    jmp .found
.source_directory:
    mov dx, bx
    mov cx, VFS_DIR_SOURCE
    mov si, [src_generation]
%endif
.found:
    clc
    ret
.missing:
    stc
    ret
%endif

; Bounded copy from the caller, then reuse the shell's path folding.
vfs_copy_path:
    mov si, [bp+F_DX]
vfs_copy_path_from_si:
    mov es, [user_alias+bx]
    mov di, vfs_input
%ifdef CF_COMMAND_OVERLAYS
    mov dx, [user_sizes+bx]
%else
    mov dx, WORKER_BYTES
%endif
    call copy_user_path
    jc .bad
.fold_input:
    mov ax, KD
    mov es, ax
    mov si, vfs_input
    cmp byte [si], 0
    je .bad
%ifdef CF_COMMAND_OVERLAYS
    cmp bx, 2*TTY_COUNT
    jae .worker_path
    ; The shell already folds its current directory into absolute paths.
    cmp byte [si], '/'
    jne .bad
.worker_path:
%endif
    call vfs_worker_state
    mov dx, di
    mov di, vfs_path
    cmp byte [si], '/'
    je .root
    push si
    mov si, dx
    cmp byte [ss:si], '/'
    jne .cwd_end
.cwd:
    mov al, [ss:si]
    inc si
    test al, al
    jz .cwd_end
    stosb
    jmp .cwd
.cwd_end:
    pop si
    cmp di, vfs_path
    jne .fold
.root:
    mov al, '/'
    stosb
.fold:
    path_components vfs_path
    ret
.bad:
    stc
    ret

; Copy a NUL-terminated pathname from ES:SI below DX into DS:DI.
copy_user_path:
    mov cx, FILE_NAME
copy_user_path_bounded:
.byte:
    cmp si, dx
    jae .bad
    mov al, [es:si]
    mov [di], al
    test al, al
    jz .done
    inc di
    inc si
    loop .byte
.bad:
    stc
.done:
    ret

; Search shared /tmp and the caller's own home before the read-only volumes.
vfs_lookup:
    mov si, vfs_path
%ifdef CF_ROOT
    call spool_path
    jnc spool_open
    call fat_owns_path
    jnc vfs_fat_open
%endif
%ifdef CF_EXTENDED_IO
    call vfs_lookup_ram
    jnc ram_open_existing
    jmp .root
%else
    mov ax, STORE_SEG
    mov es, ax
    xor di, di
    mov cx, SHARED_COUNT
    call vfs_scan_ram
    jnc ram_open_existing
    tty_slot bx
    mov di, [session_user+bx]
    dec di
    cmp di, HOME_ACCOUNTS
    jae .root
    imul di, di, HOME_SIZE
    add di, SHARED_SIZE
    mov cx, FILE_COUNT
    call vfs_scan_ram
    jnc ram_open_existing
%endif
.root:
    call vfs_lookup_fixed
    jc .create
    cmp ax, VFS_NULL
    je .device
%ifdef CF_COMMAND_OVERLAYS
    cmp ax, VFS_TTY
    je .device
%endif
    cmp word [bp+F_CX], 0
    je .readable
.missing:
    stc
    ret
.device:
    ; The device already exists and has no stored data to truncate.
    test word [bp+F_CX], O_EXCL
    jnz .missing
.readable:
    clc
    ret
.create:
    test word [bp+F_CX], O_CREAT
    jnz ram_create
    jmp .missing

%ifdef CF_EXTENDED_IO
vfs_lookup_ram:
    mov ax, STORE_SEG
    mov es, ax
    xor di, di
    mov cx, SHARED_COUNT
    call vfs_scan_ram
    jnc .found
    tty_slot bx
    mov di, [session_user+bx]
    dec di
    cmp di, HOME_ACCOUNTS
    jae .missing
    imul di, di, HOME_SIZE
    add di, SHARED_SIZE
    mov cx, FILE_COUNT
    jmp vfs_scan_ram
.missing:
    stc
.found:
    ret
%endif

%ifdef CF_ROOT
vfs_fat_open:
    cmp word [bp+F_CX], 0
    jne .missing
    call fat_lookup
    jc .done
    cmp ax, FS_FAT
    jne .missing
    mov dx, bx
    mov ax, VFS_FAT
    clc
.done:
    ret
.missing:
    stc
    ret
%endif

vfs_lookup_fixed:
    call vfs_locate_meta
    jnc .root_found
    push ds
    pop es
    mov di, vfs_null
    call vfs_name_equal
%ifdef CF_COMMAND_OVERLAYS
    je .null
    mov di, vfs_zero
    call vfs_name_equal
    je .zero
    mov di, vfs_tty
    call vfs_name_equal
    je .terminal
    push si
    mov si, [current]
    tty_slot si
    call tty_name
    mov di, tty_device_text
    pop si
    call vfs_name_equal
    jne .source
.terminal:
    mov ax, VFS_TTY
    jmp .device
.null:
%else
    jne .source
%endif
    mov ax, VFS_NULL
.device:
    xor dx, dx
.device_size:
    xor cx, cx
    ret
%ifdef CF_COMMAND_OVERLAYS
.zero:
    mov ax, VFS_NULL
    mov dx, VFS_ZERO_RECORD
    jmp short .device_size
%endif
.root_found:
    push si
    mov si, bx
    call root_meta_fields
    pop si
%ifdef CF_ROOT
%if CF_ROOT_EXTRA
    cmp ax, VFS_DISK_EXTRA
    je .root_required
%endif
%if CF_ROOT_THIRD
    cmp ax, VFS_DISK_THIRD
    je .root_required
%endif
    cmp ax, VFS_DISK
    jne .root_open
.root_required:
    cmp byte [cf_root_ready], 0
    je .missing
.root_open:
%endif
    clc
    ret
.source:
    call src_lookup_record
    jc .missing
    cmp byte [es:di], FS_SOURCE
%ifdef CF_COMMAND_OVERLAYS
    je .source_file
    cmp byte [es:di], FS_EXECUTABLE
%endif
    jne .missing
%ifdef CF_COMMAND_OVERLAYS
.source_file:
%endif
    push si
    push di
    mov si, di
    call src_extent_fields
    pop di
    pop si
    jc .missing
%ifndef CF_COMMAND_OVERLAYS
    test byte [src_flags], SRC_PACKED
    jz .source_ready
%endif
    mov dx, bx
    or dx, SRC_RECORD_HANDLE
.source_ready:
    mov ax, VFS_SOURCE
    clc
    ret
.missing:
    stc
    ret

vfs_scan_ram:
    call vfs_name_equal
    je .found
    add di, FILE_SIZE
    loop vfs_scan_ram
    stc
.found:
    ret

vfs_name_equal:
    push si
    push di
.next:
    lodsb
    scasb
    jne .done
    test al, al
    jne .next
.done:
    pop di
    pop si
    ret

; Match DS:SI against the fixed file catalog. Return the record in ES:BX.
vfs_locate_meta:
%ifdef CF_COMMAND_OVERLAYS
    push word ROOT_CATALOG_SEG
    pop es
    ; Disk files are ordered by path. The three built-in assets follow them.
    xor cx, cx
    mov dx, root_disk_files_bytes/ROOT_META_BYTES
.search:
    cmp cx, dx
    jae .assets
    mov bx, cx
    add bx, dx
    shr bx, 1
    push bx
    imul bx, bx, ROOT_META_BYTES
    call .compare
    pop ax
    je .found
    jb .earlier
    inc ax
    mov cx, ax
    jmp .search
.earlier:
    mov dx, ax
    jmp .search
.assets:
    mov bx, root_disk_files_bytes
%else
    mov bx, VFS_CATALOG_OFFSET
%endif
.next:
    call .compare
    je .found
    add bx, ROOT_META_BYTES
    cmp bx, VFS_CATALOG_OFFSET+root_files_bytes
    jb .next
    stc
    ret
.found:
    clc
    ret
.compare:
    mov di, [es:bx]
%ifdef CF_COMMAND_OVERLAYS
    and di, ROOT_NAME_MASK
%endif
%ifndef CF_COMMAND_OVERLAYS
    add di, VFS_CATALOG_OFFSET
%endif
    jmp vfs_name_equal

proc_fd_close:
%ifdef CF_COMMAND_OVERLAYS
    mov si, [bp+F_BX]
    call vfs_find_handle
    jc vfs_seek_invalid
    cmp word [ss:di], VFS_STD_CLOSED
    je vfs_seek_invalid
    cmp word [bp+F_BX], 2
    jbe .stdio
    cmp word [ss:di], 0
    je vfs_seek_invalid
    call vfs_unbind_handle
    jmp vfs_empty
.stdio:
    call vfs_unbind_handle
    mov word [ss:di], VFS_STD_CLOSED
    cmp word [bp+F_BX], 0
    jne vfs_empty
    mov bx, [current]
    mov es, [user_alias+bx]
    mov word [es:worker_input_size], WORKER_INPUT_STREAM
    jmp vfs_empty
%else
    call vfs_descriptor
    jc vfs_seek_invalid
    call vfs_drop_descriptor
    jmp vfs_empty
%endif

proc_fd_seek:
    call vfs_descriptor
    jc vfs_seek_invalid
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [ss:di], VFS_DIRECTORY
    je vfs_directory_seek
%endif
    call vfs_seekable
    jc vfs_seek_invalid
    mov ax, [bp+F_CX]
    call vfs_seek_base
    jc vfs_seek_invalid
    ; A signed 16-bit displacement cannot bring a position at or above
    ; 65536 back into the signed range.
    test dx, dx
    jnz vfs_seek_invalid
    mov ax, [bp+F_DX]
    cwd
    add ax, cx
    adc dx, 0
    test dx, dx
    jnz vfs_seek_invalid
    test ax, ax
    js vfs_seek_invalid
    mov [ss:di+VFS_POS], ax
%ifdef CF_ROOT
    mov word [ss:di+VFS_POS_HIGH], 0
%endif
    jmp sys_return
vfs_seek_invalid:
    jmp syscall.invalid

vfs_seekable:
%ifdef CF_NATIVE_SOCKETS
    cmp byte [ss:di], VFS_UDP
    je .bad
    cmp byte [ss:di], VFS_TCP
    je .bad
    cmp byte [ss:di], VFS_TCP_LISTENER
    je .bad
%endif
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [ss:di], VFS_PIPE
    je .bad
    cmp byte [ss:di], VFS_TTY
    je .bad
    test byte [ss:di+VFS_MODE], VFS_MODE_PIPE
    jnz .bad
%endif
    cmp byte [ss:di], VFS_NULL
    je .bad
    clc
    ret
.bad:
    stc
    ret

; Return the requested unsigned base in DX:CX without updating the handle.
vfs_seek_base:
    xor cx, cx
    xor dx, dx
    cmp ax, SEEK_SET
    je .ready
    cmp ax, SEEK_CUR
    je .current
    cmp ax, SEEK_END
    jne vfs_seekable.bad
%ifdef CF_COMMAND_OVERLAYS
    ; A directory position is an entry cookie with no end-relative base.
    cmp byte [ss:di], VFS_DIRECTORY
    je vfs_seekable.bad
%endif
%ifdef CF_ROOT
    cmp byte [ss:di], VFS_SPOOL
    jne .ram
    call spool_fd_length
    jmp .small
.ram:
%endif
    cmp byte [ss:di], VFS_RAM
    jne .fixed
    mov bx, [ss:di+2]
    call ram_location
.small:
    mov cx, ax
    xor dx, dx
    ret
.fixed:
    mov cx, [ss:di+VFS_SIZE]
%ifdef CF_ROOT
    mov dx, [ss:di+VFS_SIZE_HIGH]
%endif
    jmp .ready
.current:
    mov cx, [ss:di+VFS_POS]
%ifdef CF_ROOT
    mov dx, [ss:di+VFS_POS_HIGH]
%endif
.ready:
    clc
    ret

%ifdef CF_COMMAND_OVERLAYS
proc_fd_seek32:
    mov cx, 4
    call vfs_user_span
    jc .invalid
    test di, di
    jz .invalid
    call vfs_descriptor
    jc .invalid
    call vfs_seekable
    jc .invalid
    mov ax, [bp+F_CX]
    call vfs_seek_base
    jc .invalid
    test dx, dx
    js .invalid
    mov bx, [current]
    mov es, [user_alias+bx]
    mov si, [bp+F_DX]
    mov ax, [es:si]
    mov bx, [es:si+2]
    add cx, ax
    adc dx, bx
    jo .invalid
    js .invalid
    cmp byte [ss:di], VFS_FAT
    je .store
    test dx, dx
    jnz .invalid
    cmp byte [ss:di], VFS_SPOOL
    je .store
    test cx, cx
    js .invalid
.store:
    mov [ss:di+VFS_POS], cx
    mov [ss:di+VFS_POS_HIGH], dx
    mov [es:si], cx
    mov [es:si+2], dx
    jmp vfs_empty
.invalid:
    jmp syscall.invalid
%endif

%ifdef CF_COMMAND_OVERLAYS
proc_fd_truncate32:
    cmp word [bp+F_CX], 0
    je proc_fd_truncate.common
    jmp vfs_truncate_invalid
%endif

proc_fd_truncate:
%ifdef CF_ROOT
    cmp word [bp+F_DX], 0
    js vfs_truncate_invalid
%endif
.common:
    call vfs_descriptor
    jc vfs_truncate_invalid
    test byte [ss:di+VFS_MODE], O_ACCMODE
    jz vfs_truncate_invalid
    mov si, [bp+F_DX]
%ifdef CF_ROOT
    cmp byte [ss:di], VFS_SPOOL
    je spool_fd_truncate
%endif
    cmp byte [ss:di], VFS_RAM
    jne vfs_truncate_invalid
    cmp si, FILE_CAPACITY
    ja vfs_truncate_invalid
    jmp ram_resize
vfs_truncate_invalid:
    jmp syscall.invalid

proc_fd_read:
    cmp bx, 2*TTY_COUNT
%ifdef CF_COMMAND_OVERLAYS
    jae .buffer
    cmp word [bp+F_BX], 3
    jae .buffer
    jmp .invalid
.buffer:
%else
    jb .invalid
%endif
    call vfs_user_buffer
    jc .invalid
    cmp word [bp+F_BX], 0
%ifdef CF_COMMAND_OVERLAYS
    jne .file
    push di
    call vfs_stdin_handle
    cmp word [ss:di], 0
    pop di
    je vfs_stdin
.file:
%else
    je vfs_stdin
%endif
    call vfs_descriptor
    jc .invalid
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [ss:di], VFS_DIRECTORY
    je .invalid
%endif
%ifdef CF_NATIVE_SOCKETS
    cmp byte [ss:di], VFS_UDP
    je .invalid
    cmp byte [ss:di], VFS_TCP
    je tcp_user_read
    cmp byte [ss:di], VFS_TCP_LISTENER
    je .invalid
%endif
    mov al, [ss:di+VFS_MODE]
    and al, O_ACCMODE
    cmp al, O_WRONLY
    je .invalid
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [ss:di], VFS_PIPE
    je pipe_read
    cmp byte [ss:di], VFS_TTY
    je vfs_stdin.terminal
    cmp byte [ss:di], VFS_NULL
    je .memory_device
%endif
%ifdef CF_ROOT
    cmp byte [ss:di], VFS_FAT
    je fat_fd_read
%endif
    mov si, [ss:di+VFS_POS]
%ifdef CF_ROOT
    cmp byte [ss:di], VFS_SPOOL
    je spool_fd_read
%endif
    cmp byte [ss:di], VFS_RAM
    jne .fixed
    mov bx, [ss:di+2]
    call ram_location
    push word VFS_ROM          ; the resolved address is in STORE
    jmp .size
.fixed:
    mov dx, [ss:di+2]
    xor ax, ax
    mov al, [ss:di]
    push ax
    mov ax, [ss:di+VFS_SIZE]
.size:
    sub ax, si
    jbe .empty
    cmp cx, ax
    jbe .sized
    mov cx, ax
.sized:
    test cx, cx
    jz .empty
    pop ax
    push di
    mov di, [bp+F_DX]
    call vfs_read_span
    pop si
    jc .invalid
    add [ss:si+VFS_POS], ax
    jmp sys_return
.empty:
    pop ax
    jmp vfs_empty
%ifdef CF_COMMAND_OVERLAYS
.memory_device:
    cmp word [ss:di+2], VFS_ZERO_RECORD
    jne vfs_empty
    mov di, [bp+F_DX]
    mov dx, cx
    xor ax, ax
    rep stosb
    mov ax, dx
    jmp sys_return
%endif
.invalid:
    jmp syscall.invalid

proc_fd_write:
    cmp bx, 2*TTY_COUNT
    jae .worker
%ifdef CF_COMMAND_OVERLAYS
    cmp word [bp+F_BX], 2
    je .stdio
    ja .file
%endif
    jmp .invalid
.worker:
%ifdef CF_COMMAND_OVERLAYS
    mov si, [bp+F_BX]
    cmp si, 1
    jb .file
    cmp si, 2
    ja .file
    call vfs_stdio_handle
    cmp word [ss:di], 0
    jne .file
%else
    mov ax, [bp+F_BX]
    dec ax
    cmp ax, 1
    ja .file
%endif
.stdio:
    call vfs_user_buffer
    jc .invalid
    mov ax, cx
    cmp ax, 255
    jbe .write
    mov ax, 255
.write:
    jmp syscall.write_buffer
.file:
    call vfs_user_buffer
    jc .invalid
    call vfs_descriptor
    jc .invalid
.opened:
%ifdef CF_NATIVE_SOCKETS
    cmp byte [ss:di], VFS_TCP
    je tcp_user_write
    cmp byte [ss:di], VFS_TCP_LISTENER
    je .invalid
%endif
    test byte [ss:di+VFS_MODE], O_ACCMODE
    jz .invalid
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [ss:di], VFS_PIPE
    je pipe_write
    cmp byte [ss:di], VFS_TTY
    je vfs_tty_write
%endif
    cmp byte [ss:di], VFS_RAM
    je ram_write
%ifdef CF_ROOT
    cmp byte [ss:di], VFS_SPOOL
    je spool_fd_write
%endif
    cmp byte [ss:di], VFS_NULL
    jne .invalid
    mov ax, cx
    jmp sys_return
.invalid:
    jmp syscall.invalid

%ifdef CF_COMMAND_OVERLAYS
vfs_tty_write:
    call get_tty
    cmp cx, 255
    jbe .copy
    mov cx, 255
.copy:
    mov si, [bp+F_DX]
    mov bx, tty_direct_putchar
    test byte [ss:di+VFS_MODE], VFS_MODE_STDERR
    jz .output
    call tty_stderr_writer
.output:
    xor di, di
    jmp syscall.copy_output

tty_stderr_writer:
    mov bx, dx
    shl bx, 1
    cmp byte [capture_stderr+bx], 0
    mov bx, tty_putchar
    jne .done
    mov bx, tty_group_stderr_putchar
.done:
    ret
%endif

proc_isatty:
    call vfs_terminal_fd
    mov ax, 0
    adc ax, 0
    jmp sys_return

proc_ioctl:
    cmp word [bp+F_CX], TIOCGWINSZ
    jne .invalid
    call vfs_terminal_fd
    jnc .invalid
    mov cx, WINSIZE_BYTES
    call vfs_user_span
    jc .invalid
    call tty_size
    mov [es:di], cx
    mov [es:di+2], ax
    xor ax, ax
    mov [es:di+4], ax
    mov [es:di+6], ax
    jmp sys_return
.invalid:
    jmp syscall.invalid

; Carry is set when this descriptor is attached to the terminal.
vfs_terminal_fd:
    mov si, [bp+F_BX]
%ifdef CF_COMMAND_OVERLAYS
    cmp si, 2
    ja .file
%endif
    cmp bx, 2*TTY_COUNT
    jb .no
%ifdef CF_COMMAND_OVERLAYS
    call vfs_stdio_handle
    cmp word [ss:di], 0
    jne .file
    cmp si, 2
    je .error
%else
    cmp si, 2
    ja .no
    je .yes                     ; Standard error bypasses capture.
%endif
    test si, si
    jz .input
    tty_slot_from si, bx
%ifdef CF_COMMAND_OVERLAYS
    mov ax, [capture_on+si]
    or ax, [capture_group_base+si]
%else
    cmp word [capture_on+si], 0
%endif
    jmp .result
%ifdef CF_COMMAND_OVERLAYS
.error:
    tty_slot_from si, bx
    mov al, [capture_stderr+si]
    or al, [capture_group_stderr+si]
    jmp .result
%endif
.input:
    mov es, [user_alias+bx]
    cmp word [es:worker_input_size], -1
.result:
    jne .no
.yes:
    stc
    ret
.no:
    clc
    ret
%ifdef CF_COMMAND_OVERLAYS
.file:
    call vfs_descriptor_number
    jc .no
    cmp byte [ss:di], VFS_TTY
    je .yes
    jmp .no
%endif

; Check the entire requested span before touching caller memory.
vfs_user_buffer:
    mov cx, [bp+F_CX]
vfs_user_span:
    mov di, [bp+F_DX]
.address:
    mov ax, di
    add ax, cx
    jc .bad
    cmp ax, [user_sizes+bx]
    ja .bad
    mov es, [user_alias+bx]
    clc
    ret
.bad:
    stc
    ret

vfs_descriptor:
    mov si, [bp+F_BX]
%ifdef CF_COMMAND_OVERLAYS
vfs_descriptor_number:
    call vfs_find_handle
    jc .bad
    mov di, [ss:di]
    test di, di
    jz .bad
    cmp di, VFS_STD_CLOSED
    je .bad
    clc
    ret
.bad:
    stc
    ret

; Return the handle slot for a valid descriptor number, even if closed.
vfs_find_handle:
    cmp si, 2
    jbe .stdio
    sub si, 3
    cmp si, VFS_FDS
    jb .indexed
    cmp bx, 2*TTY_COUNT
    jae .bad
    cmp si, VFS_STORAGE_FDS
    jae .bad
.indexed:
    shl si, 1
    call vfs_worker_state
    add di, FILE_NAME
    add di, si
    clc
    ret
.stdio:
    cmp bx, 2*TTY_COUNT
    jb .bad
    call vfs_stdio_handle
    clc
    ret
.bad:
    stc
    ret
%else
    cmp bx, 2*TTY_COUNT
    jb .bad
    sub si, 3
    cmp si, VFS_FDS
    jae .bad
%ifdef CF_ROOT
    imul si, si, VFS_FD_BYTES
%else
    shl si, 3
%endif
    call vfs_worker_state
    add di, si
    add di, FILE_NAME
    cmp word [ss:di], 0
    je .bad
    clc
    ret
.bad:
    stc
    ret
%endif

vfs_stdin:
    jcxz vfs_empty
    mov ax, [es:worker_input_size]
    cmp ax, -1
    je .terminal
    cmp ax, WORKER_PIPE_BYTES
    ja syscall.invalid
    mov si, [es:worker_input_next]
    sub ax, si
    jbe vfs_empty
    cmp cx, ax
    jbe .input
    mov cx, ax
.input:
    add [es:worker_input_next], cx
    add si, worker_input
    push ds
    push es
    pop ds
    mov ax, cx
    rep movsb
    pop ds
    jmp sys_return
.terminal:
%ifdef CF_COMMAND_OVERLAYS
    jcxz vfs_empty
    mov di, [bp+F_DX]
%endif
    push di
    call tty_take_byte
    pop di
    jc .again
    cmp al, 4
    je vfs_empty
    stosb
    mov ax, 1
    jmp sys_return
.again:
    mov ax, -2                 ; libc yields and retries an empty terminal
    jmp sys_return
vfs_empty:
    xor ax, ax
    jmp sys_return

; AX is the backend, DX the data location, SI the logical position,
; CX the requested count, and ES:DI the checked destination.
%ifdef CF_ROOT
vfs_read_all:
    jcxz .empty
    push cx
.copy:
    push ax
    push dx
    push si
    push cx
    call vfs_read_span
    mov bx, ax
    pop cx
    pop si
    pop dx
    pop ax
    jc .done
    add si, bx
    sub cx, bx
    jnz .copy
.done:
    pop ax
    ret
.empty:
    xor ax, ax
    ret
%endif

; A disk read can stop at a sector boundary. DI advances by the byte count.
vfs_read_span:
    cmp ax, VFS_ASSET
    je .asset
    cmp ax, VFS_SOURCE
    je .source_span
%ifdef CF_ROOT
    cmp ax, VFS_DISK
    je .root_disk
%if CF_ROOT_EXTRA
    cmp ax, VFS_DISK_EXTRA
    je .root_extra
%endif
%if CF_ROOT_THIRD
    cmp ax, VFS_DISK_THIRD
    je .root_third
%endif
    cmp ax, VFS_SPOOL
    je .disk
%endif
.store:
    add si, dx
    push ds
    mov ax, STORE_SEG
    mov ds, ax
    mov ax, cx
    rep movsb
    pop ds
    clc
    ret
.asset:
    mov bx, dx
    mov dx, [vfs_store_files+bx]
    jmp .store
.source_span:
    test dx, SRC_RECORD_HANDLE
    jz .disk
    call src_vfs_position
    jc .error
    mov ax, VFS_SOURCE
    jmp .disk
%ifdef CF_ROOT
.root_disk:
    add si, dx                  ; packed byte offset inside the CF root
    jc .error
    mov dx, CF_ROOT_LBA
%if CF_ROOT_EXTRA
    mov bx, CF_ROOT_LBA+cf_root_sectors
    jmp .root_sector
.root_extra:
    add si, dx
    jc .error
    mov dx, CF_SPOOL_LBA-cf_root_extra_sectors
%if CF_ROOT_THIRD
    mov bx, CF_SPOOL_LBA-cf_root_extra_sectors+CF_ROOT_BANK_SECTORS
    mov ax, VFS_DISK
    jmp .root_sector
.root_third:
    add si, dx
    jc .error
    mov dx, CF_SPOOL_LBA-cf_root_extra_sectors+CF_ROOT_BANK_SECTORS
%endif
    mov bx, CF_SPOOL_LBA
    mov ax, VFS_DISK            ; Use the same read-through cache as the first bank.
.root_sector:
    push ax
    jmp .sector_bound
%endif
%endif
.disk:
    push ax
    mov bx, 4096
%ifdef CF_ROOT
%if !CF_ROOT_EXTRA
    cmp ax, VFS_DISK
    je .root_bound
%endif
    cmp ax, VFS_SOURCE
    je .wide_bound
    cmp ax, VFS_SPOOL
    jne .sector_bound
.wide_bound:
%ifdef CF_COMMAND_OVERLAYS
    mov bx, CF_SPOOL_MAX_SECTORS
%else
    mov bx, CF_SPOOL_WIDE_SECTORS
%endif
%if !CF_ROOT_EXTRA
    jmp .sector_bound
.root_bound:
    mov bx, CF_ROOT_LBA+cf_root_sectors
%endif
.sector_bound:
%else
    mov bx, SRCFS_DISK_SECTORS
%endif
    mov ax, si
    shr ax, 9
    add dx, ax
    jc .bad_sector
    cmp dx, bx
    jae .bad_sector
    and si, 511
    mov ax, 512
    sub ax, si
    cmp cx, ax
    jbe .sector
    mov cx, ax
.sector:
    pop ax
%ifdef CF_COMMAND_OVERLAYS
    cmp ax, VFS_SPOOL
    je cf_read_cached
    cmp ax, VFS_DISK
    je cf_read_cached
%ifdef CF_CACHE_SOURCE_SECTORS
    ; Source executables can stage over the cache in the STORE segment.
    push ax
    mov ax, es
    cmp ax, STORE_SEG
    pop ax
    jne cf_read_cached
%endif
%endif
    push es
    push di
    push si
    push cx
    mov di, KD
    mov es, di
    mov di, swap_sector
    mov cx, 1
    cmp ax, VFS_SOURCE
    mov al, 0x20
    jne .ata
    call src_transfer
    jmp .copied
.ata:
    call ata_transfer
.copied:
    pop cx
    pop si
    pop di
    pop es
    jc .error
    add si, swap_sector
    mov ax, cx
    rep movsb
    clc
    ret
.bad_sector:
    pop ax
.error:
    stc
    ret

vfs_store_files dw VFS_CLOCK_IMAGE,VFS_LIB_ARCHIVE,VFS_WORKER_IMAGE
vfs_null db "/dev/null",0
%ifdef CF_COMMAND_OVERLAYS
vfs_zero db "/dev/zero",0
vfs_tty db "/dev/tty",0
%endif

%ifdef CF_EXTENDED_IO
%include "vfs-stat.inc"
%include "vfs-file-ops.inc"
%endif

%macro vfs_bss 0
; The raw path is needed only while folding its components.
vfs_input equ swap_sector
%ifdef CF_EXTENDED_IO
; Keep the folded path across FAT lookup, which reuses the sector buffer.
%ifdef CF_NATIVE_SOCKETS
; Filesystem path operations finish before the next packet is sent.
vfs_path equ tx_packet
%else
vfs_path resb FILE_NAME
%endif
%else
vfs_path equ vfs_input+FILE_NAME
%endif
%ifdef CF_COMMAND_OVERLAYS
%ifdef CF_NATIVE_SOCKETS
vfs_rename_path equ vfs_path+FILE_NAME
%else
vfs_rename_path resb FILE_NAME
%endif
vfs_rename_record resw 1
vfs_open_handle resw 1
vfs_open_number resw 1
%endif
vfs_open_slot resw 1
%endmacro
