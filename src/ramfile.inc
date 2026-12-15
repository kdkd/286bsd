%ifdef CF_COMMAND_OVERLAYS
%define RAM_SCRIPT_MARKER -6
%include "script-frame-kernel.inc"

; Copy ES:DI and CX bytes into a new anonymous object of the given type.
ram_snapshot:
    push cx
    push di
    call ram_open
    pop si
    pop cx
    jc .done
    mov [ss:di+RAM_SIZE], cx
    vfs_ram_address di
    push ds
    push es
    pop ds
    push word STORE_SEG
    pop es
    rep movsb
    pop ds
.done:
    ret
%endif

; A RAM file object points to its live directory record. If the name is
; removed, one shared copy backs all the remaining open descriptors.
ram_open:
    mov di, RAM_OBJECTS
    xor si, si
.scan:
    cmp word [ss:di+RAM_REFS], 0
    je .free
%ifdef CF_NATIVE_SOCKETS
    cmp dx, RAM_UDP_MARKER
    je .next
%endif
%ifdef CF_COMMAND_OVERLAYS
    cmp dx, RAM_PIPE_MARKER
    je .next
    cmp dx, RAM_SCRIPT_MARKER
    je .next
%endif
    cmp [ss:di+RAM_FILE], dx
    je .attach
    jmp .next
.free:
    test si, si
    jnz .next
    mov si, di
.next:
    add di, RAM_OBJECT_BYTES
    cmp di, RAM_OBJECTS+VFS_OBJECTS*RAM_OBJECT_BYTES
    jb .scan
    mov di, si
    test di, di
    jz .full
    mov [ss:di+RAM_FILE], dx
.attach:
    inc word [ss:di+RAM_REFS]
    mov dx, di
    mov ax, VFS_RAM
    xor cx, cx
    ret
.full:
    stc
    ret

; Use the live file's current size, or its anonymous backing after unlink.
; BX identifies the object. Return AX length and DX data address in STORE.
ram_location:
    mov dx, [ss:bx+RAM_FILE]
    cmp dx, -1
    je .detached
    push es
    push di
    mov ax, STORE_SEG
    mov es, ax
    mov di, dx
    mov ax, [es:di+FILE_LENGTH]
    add dx, FILE_DATA
    pop di
    pop es
    ret
.detached:
    mov ax, [ss:bx+RAM_SIZE]
    mov dx, bx
    vfs_ram_address dx
    ret

vfs_close_worker:
%ifdef CF_SPLIT_EXEC
    xor ax, ax
    call worker_code_bank
%endif
%ifdef CF_NATIVE_SOCKETS
    call dns_cancel_worker
%endif
%ifdef CF_COMMAND_OVERLAYS
    call vga_release_worker
    call worker_reparent
    call vfs_close_handles
    jmp spool_exec_release

vfs_close_handles:
%endif
    push bx
    call vfs_worker_state
    add di, FILE_NAME
    mov cx, VFS_STORAGE_FDS
.next:
%ifdef CF_COMMAND_OVERLAYS
    call vfs_unbind_handle
    add di, 2
%else
    call vfs_drop_descriptor
    add di, VFS_FD_BYTES
%endif
    loop .next
    pop bx
%ifdef CF_EXTENDED_IO
%ifndef CF_COMMAND_OVERLAYS
    call spool_exec_release
%endif
%endif
    ret

%ifdef CF_COMMAND_OVERLAYS
; Backends release their object only when the last descriptor closes.
vfs_unbind_handle:
    push di
    mov si, [ss:di]
    test si, si
    jz .done
    cmp si, VFS_STD_CLOSED
    je .done
    mov word [ss:di], 0
    dec word [ss:si+VFS_DESC_REFS]
    jnz .done
    mov di, si
    call vfs_drop_descriptor
.done:
    pop di
    ret
%endif

vfs_drop_descriptor:
%ifdef CF_ROOT
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [ss:di], VFS_DIRECTORY
    jne .file
    cmp word [ss:di+VFS_SIZE], VFS_DIR_RAM
    je .ram_release
    cmp word [ss:di+VFS_SIZE], VFS_DIR_SPOOL
    jne .clear
    cmp word [ss:di+2], 0
    je .clear
    jmp .spool
.file:
%endif
    cmp byte [ss:di], VFS_SPOOL
    jne .ram
.spool:
    mov bx, [ss:di+2]
    shr bx, 6
    dec byte [ss:SPOOL_REFS+bx-1]
    jmp .clear
.ram:
%endif
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [ss:di], VFS_PIPE
    jne .other
    call pipe_drop
    jmp .ram_release
.other:
%endif
%ifdef CF_NATIVE_SOCKETS
    cmp byte [ss:di], VFS_TCP
    jne .listener
    call tcp_user_close
    jmp .clear
.listener:
    cmp byte [ss:di], VFS_TCP_LISTENER
    jne .udp
    call tcp_user_listener_close
    jmp .clear
.udp:
    cmp byte [ss:di], VFS_UDP
    je .ram_release
%endif
    cmp byte [ss:di], VFS_RAM
    jne .clear
.ram_release:
    mov bx, [ss:di+2]
    dec word [ss:bx+RAM_REFS]
.clear:
    mov word [ss:di], 0
    ret

; DS:SI is a validated directory image, ES:DI is its live pool in STORE,
; and CX is the byte length divided by two. A disk restore replaces the
; whole pool. A shell commit only replaces names marked new or removed.
ram_restore:
    mov ax, 1
    jmp ram_commit_pool
ram_commit:
    xor ax, ax
ram_commit_pool:
    push dx
    pusha
    mov bp, di
    mov bx, si
    mov dx, cx
    shl dx, 1
    mov cx, ax
    mov si, RAM_OBJECTS
.object:
    cmp word [ss:si+RAM_REFS], 0
    je .next
    mov ax, [ss:si+RAM_FILE]
    sub ax, bp
    cmp ax, dx
    jae .next
    test cx, cx
    jnz .detach
    add ax, bx
    mov di, ax
    cmp byte [di], 0
    je .detach
    cmp byte [di+FILE_NEW], 0
    je .next
.detach:
    call ram_detach
.next:
    add si, RAM_OBJECT_BYTES
    cmp si, RAM_OBJECTS+VFS_OBJECTS*RAM_OBJECT_BYTES
    jb .object
    popa
    push di
    push si
    push cx
    rep movsw
    mov dx, di
    pop cx
    pop si
    pop di
.clear_markers:
    mov byte [es:di+FILE_NEW], 0
    mov byte [si+FILE_NEW], 0
    add si, FILE_SIZE
    add di, FILE_SIZE
    cmp di, dx
    jb .clear_markers
    pop dx
    ret

ram_detach:
    pusha
    push ds
    push es
    pop ds
    mov bx, [ss:si+RAM_FILE]
    mov cx, [bx+FILE_LENGTH]
    mov [ss:si+RAM_SIZE], cx
    mov word [ss:si+RAM_FILE], -1
    mov di, si
    vfs_ram_address di
    lea si, [bx+FILE_DATA]
    rep movsb
    pop ds
    popa
    ret

; Mark a kernel-side change, using DX as the canonical record address.
ram_changed:
    pusha
    mov ax, dx
    sub ax, SHARED_SIZE
    jc .shared
    xor dx, dx
    mov cx, HOME_SIZE
    div cx
    mov si, ax
    shl si, 1
    inc word [home_revision+si]
    jmp .dirty
.shared:
    inc word [shared_revision]
.dirty:
%ifdef CF_ROOT
    mov byte [disk_dirty], 1
%endif
    popa
    ret

%macro ram_find_free 0
    mov di, bx
    mov cx, dx
.slot:
    cmp byte [es:di], 0
    je .ready
    add di, FILE_SIZE
    loop .slot
.error:
    stc
    ret
.ready:
    clc
    ret
%endmacro

; Find a free slot below /tmp or the caller's home. For a deeper path the
; parent must already exist in the same pool.
ram_new_slot:
%ifdef CF_COMMAND_OVERLAYS
    call ram_target_pool
    jc .error
    ram_find_free
; Return the writable pool base in BX and its record count in DX.
ram_target_pool:
%endif
    push ds
    pop es
    mov si, shared_prefix
    mov di, vfs_path
    mov cx, 5
    repe cmpsb
    jne .home
    xor bx, bx
    mov dx, SHARED_COUNT
    jmp .parent
.home:
    mov bx, [current]
    tty_slot bx
    mov bx, [session_user+bx]
    dec bx
    cmp bx, HOME_ACCOUNTS
    jae .error
    shl bx, 1
    mov si, [home_prefixes+bx]
    mov cx, [home_prefix_sizes+bx]
    mov di, vfs_path
    repe cmpsb
    jne .error
    imul bx, bx, HOME_SIZE/2
    add bx, SHARED_SIZE
    mov dx, FILE_COUNT
.parent:
    cmp byte [di], 0
    je .error
    mov si, di
    dec si
    push si                     ; last slash of the known pool prefix
.slash:
    mov al, [di]
    test al, al
    jz .check_parent
    cmp al, '/'
    jne .advance
    mov si, di
.advance:
    inc di
    jmp .slash
.check_parent:
    mov ax, STORE_SEG
    mov es, ax
    pop ax
    cmp si, ax
    je .pool
    push si
    mov byte [si], 0
    mov si, vfs_path
    mov di, bx
    mov cx, dx
    call vfs_scan_ram
    pop si
    mov byte [si], '/'
    jc .error
    cmp byte [es:di+FILE_KIND], FS_DIR
    jne .error
.pool:
%ifdef CF_COMMAND_OVERLAYS
    clc
    ret
.error:
    stc
    ret
%else
    ram_find_free
%endif

%macro ram_install 1
    mov dx, di
    mov word [es:di+FILE_KIND], %1
    mov word [es:di+FILE_LENGTH], 0
    mov byte [es:di+FILE_DATA], 0
    mov si, vfs_path
%%name:
    lodsb
    stosb
    test al, al
    jnz %%name
    call ram_changed
%endmacro

ram_create:
    call ram_new_slot
    jc .failed
    mov dx, di
    push di
    call ram_open
    pop di
    jc .failed
    push dx
    ram_install FS_TEXT
    pop dx
    mov ax, VFS_RAM
    clc
.failed:
    ret

%ifdef CF_EXTENDED_IO
ram_make_directory:
    ram_install FS_DIR
    jmp vfs_empty

; Detach the file's live object before freeing the directory slot.
ram_remove_named:
    call ram_detach_named
    mov byte [es:di], 0
    call ram_changed
    jmp vfs_empty

ram_detach_named:
    mov dx, di
    mov si, RAM_OBJECTS
.object:
    cmp word [ss:si+RAM_REFS], 0
    je .next
    cmp [ss:si+RAM_FILE], di
    je .detach
.next:
    add si, RAM_OBJECT_BYTES
    cmp si, RAM_OBJECTS+VFS_OBJECTS*RAM_OBJECT_BYTES
    jb .object
    ret
.detach:
    jmp ram_detach

; Only a matching pathname followed by '/' is a child of this directory.
ram_check_empty:
    mov dx, di
    push es
    push ds
    pop es
    mov di, vfs_path
    mov cx, FILE_NAME
    xor ax, ax
    repne scasb
    mov ax, di
    sub ax, vfs_path+1
    pop es
    xor di, di
.next:
    mov si, vfs_path
    mov cx, ax
    push di
    repe cmpsb
    jne .advance
    cmp byte [es:di], '/'
    je .child
.advance:
    pop di
    add di, FILE_SIZE
    cmp di, SHARED_SIZE+HOME_ACCOUNTS*HOME_SIZE
    jb .next
    mov di, dx
    clc
    ret
.child:
    pop di
    stc
    ret
%endif

ram_open_existing:
    cmp byte [es:di+FILE_KIND], FS_DIR
    je .error
    mov ax, [bp+F_CX]
    and ax, O_CREAT | O_EXCL
    cmp ax, O_CREAT | O_EXCL
    je .error
    mov dx, di
    push di
    call ram_open
    pop di
    jc .error
    test word [bp+F_CX], O_TRUNC
    jz .done
    mov byte [es:di+FILE_KIND], FS_TEXT
    mov word [es:di+FILE_LENGTH], 0
    mov byte [es:di+FILE_DATA], 0
    push dx
    mov dx, di
    call ram_changed
    pop dx
.done:
    clc
    ret
.error:
    stc
    ret

; DI is the descriptor, CX the validated count, ES the caller's segment.
ram_write:
    test cx, cx
    jz vfs_empty
    mov bx, [ss:di+2]
    call ram_location
    mov si, [ss:di+VFS_POS]
    test byte [ss:di+VFS_MODE], O_APPEND
    jz .position
    mov si, ax
.position:
    push bx
    mov bx, FILE_CAPACITY
    sub bx, si
    jbe .full
    cmp cx, bx
    jbe .size
    mov cx, bx
.size:
    pop bx
    add si, cx
    mov [ss:di+VFS_POS], si
    push cx                     ; count returned to caller
    push si                     ; resulting offset before extending size
    push ds
    push es
    pop ds
    mov di, STORE_SEG
    mov es, di
    sub si, cx
    call ram_zero_gap
    mov si, [bp+F_DX]
    rep movsb
    pop ds
    pop si
    cmp si, ax
    jae .publish
    mov si, ax
.publish:
    call ram_publish_length
    pop ax
    jmp sys_return
.full:
    pop bx
    jmp syscall.invalid

; SI is the requested length. Descriptor offsets survive a size change.
ram_resize:
    mov bx, [ss:di+2]
    call ram_location
    cmp si, ax
    je vfs_empty
    mov di, STORE_SEG
    mov es, di
    call ram_zero_gap
    call ram_publish_length
    jmp vfs_empty

; DX is the data address in STORE, AX is the old size, SI an offset.
; Return DI at the offset, clearing any gap before it.
ram_zero_gap:
    mov di, dx
    cmp si, ax
    jbe .existing
    push ax
    push cx
    mov cx, si
    sub cx, ax
    add di, ax
    xor ax, ax
    rep stosb
    pop cx
    pop ax
    ret
.existing:
    add di, si
    ret

; Publish the length and invalidate executable metadata after a change.
; DI points to the terminator when SI differs from the previous size.
ram_publish_length:
    mov dx, [ss:bx+RAM_FILE]
    cmp dx, -1
    je .anonymous
    mov bx, dx
    cmp si, ax
    je .changed
    mov [es:bx+FILE_LENGTH], si
    mov byte [es:di], 0
.changed:
    mov byte [es:bx+FILE_KIND], FS_TEXT
    jmp ram_changed
.anonymous:
    mov [ss:bx+RAM_SIZE], si
    ret
