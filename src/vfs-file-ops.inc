; All three calls take a worker pathname in DX. The spool operations
; share the checked directory commits used by the shell.
proc_unlink:
    call vfs_mutation_path
    jc vfs_mutation_invalid
    cmp bx, di
    jne vfs_mutation_invalid
    call spool_path
    jnc .spool
    call vfs_find_mutable_ram
    jc vfs_mutation_invalid
    cmp byte [es:di+FILE_KIND], FS_DIR
    je vfs_mutation_invalid
    jmp ram_remove_named
.spool:
    call vfs_find_spool_file
    jc vfs_mutation_invalid
    jmp proc_spool_directory.unlink
vfs_mutation_invalid:
    jmp syscall.invalid

proc_mkdir:
    call vfs_mutation_path
    jc vfs_mutation_invalid
    call spool_path
    jnc .spool
    call vfs_find_mutable_ram
    jnc vfs_mutation_invalid
    call ram_new_slot
    jc vfs_mutation_invalid
    jmp ram_make_directory
.spool:
    call spool_select
    jc vfs_mutation_invalid
    jmp proc_spool_directory.mkdir

proc_rmdir:
    call vfs_mutation_path
    jc vfs_mutation_invalid
    call spool_path
    jnc .spool
    call vfs_find_mutable_ram
    jc vfs_mutation_invalid
    cmp byte [es:di+FILE_KIND], FS_DIR
    jne vfs_mutation_invalid
    call ram_check_empty
    jc vfs_mutation_invalid
    jmp ram_remove_named
.spool:
    call spool_select
    jc vfs_mutation_invalid
    jmp proc_spool_directory.rmdir

%ifdef CF_COMMAND_OVERLAYS
; Attach a native stream to an existing handle without reopening it.
proc_fdopen:
    cmp bx, 2*TTY_COUNT
    jb .bad
    mov si, [bp+F_BX]
    push si
    call vfs_find_handle
    pop si
    jc .bad
    mov di, [ss:di]
    inc di
    jz .bad                    ; Closed handles contain 0xffff.
    dec di
    jnz .open
    cmp si, 2
    ja .bad
    cmp si, 1
    sbb ax, ax
    inc ax                     ; Implicit terminal input reads, output writes.
    jmp .check
.open:
    mov al, [ss:di+VFS_MODE]
.check:
    mov cx, [bp+F_CX]          ; CH is the mode and CL is the stream flags.
    mov dl, al
    and al, O_ACCMODE
    cmp al, O_RDWR
    je .attach
    cmp al, ch
    jne .bad
.attach:
    not dl
    and cl, dl                 ; O_APPEND is the shared flag bit.
    mov es, [user_alias+bx]
    mov [es:si+WORKER_STDIO_FLAGS], cl
    lea ax, [si+1]
    jmp sys_return
.bad:
    jmp vfs_empty

proc_dup:
    call vfs_descriptor
    jc syscall.invalid
    push di
    call vfs_free_handle
    pop si
    jc syscall.invalid
    call vfs_duplicate_handle
    mov ax, [vfs_open_number]
    jmp sys_return

proc_dup2:
    call vfs_descriptor
    jc syscall.invalid
    push di
    mov si, [bp+F_DX]
    call vfs_find_handle
    pop si
    jc syscall.invalid
    cmp [ss:di], si
    je .ready
    push si
    call vfs_unbind_handle
    pop si
    call vfs_duplicate_handle
.ready:
    mov ax, [bp+F_DX]
    test ax, ax
    jnz sys_return
    mov bx, [current]
    mov es, [user_alias+bx]
    mov word [es:worker_input_size], WORKER_INPUT_STREAM
    jmp sys_return

vfs_duplicate_handle:
    mov [ss:di], si
    inc word [ss:si+VFS_DESC_REFS]
    ret

; Copy and normalize both paths before changing either directory entry.
proc_rename:
    call vfs_mutation_path
    jc syscall.invalid
    cmp bx, di
    jne syscall.invalid
    mov si, vfs_path
    mov di, vfs_rename_path
    mov cx, FILE_NAME/2
    rep movsw
    mov bx, [current]
    mov si, [bp+F_SI]
    call vfs_mutation_path_at
    jc syscall.invalid
    cmp bx, di
    jne syscall.invalid
    mov si, vfs_rename_path
    call spool_path
    jc .ram
    call vfs_find_spool_file
    jc syscall.invalid
    call spool_is_directory
    jne syscall.invalid
    mov word [bp+F_CX], SPOOL_RENAME
    jmp spool_rename.native
.ram:
    call vfs_find_mutable_ram
    jc syscall.invalid
    cmp byte [es:di+FILE_KIND], FS_DIR
    je syscall.invalid
    mov [vfs_rename_record], di
    call ram_target_pool
    jc syscall.invalid
    mov ax, [vfs_rename_record]
    sub ax, bx
    jc syscall.invalid
    imul cx, dx, FILE_SIZE
    cmp ax, cx
    jae syscall.invalid
    mov di, bx
    mov cx, dx
    mov si, vfs_path
    call vfs_scan_ram
    jc .install
    cmp di, [vfs_rename_record]
    je vfs_empty
    cmp byte [es:di+FILE_KIND], FS_DIR
    je syscall.invalid
    call ram_detach_named
    mov byte [es:di], 0
.install:
    mov di, [vfs_rename_record]
    mov dx, di
    mov si, vfs_path
.name:
    lodsb
    stosb
    test al, al
    jnz .name
    call ram_changed
    jmp vfs_empty
%endif

vfs_mutation_path:
%ifdef CF_COMMAND_OVERLAYS
    mov si, [bp+F_DX]
vfs_mutation_path_at:
%endif
    cmp bx, 2*TTY_COUNT
    jb .bad
%ifdef CF_COMMAND_OVERLAYS
    call vfs_copy_path_from_si
%else
    call vfs_copy_path
%endif
    jc .bad
    ; vfs_copy_path folds dots and slashes. Mutations still require a
    ; real final name. BX and DI return the raw and trimmed end offsets.
    mov di, vfs_input
    mov cx, FILE_NAME
    xor al, al
    repne scasb
    dec di
    mov bx, di
.trim:
    cmp di, vfs_input
    jbe .bad
    cmp byte [di-1], '/'
    jne .name
    dec di
    jmp .trim
.name:
    cmp byte [di-1], '.'
    jne .ready
    lea si, [di-1]
    cmp si, vfs_input
    je .bad
    cmp byte [si-1], '/'
    je .bad
    cmp byte [si-1], '.'
    jne .ready
    dec si
    cmp si, vfs_input
    je .bad
    cmp byte [si-1], '/'
    je .bad
.ready:
    mov si, vfs_path
    clc
    ret
.bad:
    stc
    ret

vfs_find_mutable_ram:
    mov bx, [current]
    jmp vfs_lookup_ram

vfs_find_spool_file:
    cmp byte [si], 0
    jne .select
    stc
    ret
.select:
    call spool_select
    jc .done
    jmp spool_find
.done:
    ret
