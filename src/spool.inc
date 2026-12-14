; Groups hold seven fixed extents and two checksummed directory sectors.
; Each length or name change commits to the other bank of that group.
%define SPOOL_HEADER_GEN 16
%define SPOOL_HEADER_SUM 18
%assign SPOOL_DATA CF_SPOOL_LBA+2-SPOOL_EXTENT_SECTORS
%if SPOOL_HEADER_EXEC+SPOOL_GROUP_FILES > SPOOL_RECORD
    %error Spool directory metadata exceeds the header
%endif
%if CF_SPOOL_LBA != CF_VOLUME_SECTORS
    %error Invalid CF spool layout
%endif
%if CF_SPOOL_LBA+SPOOL_GROUPS*SPOOL_GROUP_SECTORS > CF_SPOOL_SECTORS
    %error Invalid CF spool layout
%endif
%if (SPOOL_GROUP_FILES+1)*SPOOL_RECORD != 512
    %error Invalid CF spool layout
%endif
%if CF_SPOOL_LBA+SPOOL_GROUP_SECTORS > CF_SPOOL_MIN_SECTORS || SPOOL_EXTENT_SECTORS*512-1 != SPOOL_MAX
    %error Spool extent does not match the maximum file size
%endif
%if SPOOL_EXTENT_SECTORS != 2*SPOOL_RECORD
    %error Update spool_data_lba for this record to extent ratio
%endif
%if CF_SPOOL_LBA+SPOOL_WIDE_GROUPS*SPOOL_GROUP_SECTORS > CF_SPOOL_WIDE_SECTORS
    %error Invalid wide CF spool layout
%endif
%if SPOOL_WIDE_GROUPS*8-1 > SPOOL_SLOT_MASK
    %error Invalid wide CF spool layout
%endif

spool_boot:
    mov ax, [cf_limit]
    cmp ax, CF_SPOOL_MIN_SECTORS
    jb .done
    pusha
    push es
    mov word [spool_limit], 512
    cmp ax, CF_SPOOL_SECTORS
    jb .first
    mov word [spool_limit], SPOOL_GROUPS*512
    cmp ax, CF_SPOOL_WIDE_SECTORS
    jb .first
    mov word [spool_limit], SPOOL_WIDE_GROUPS*512
.first:
%ifdef CF_COMMAND_OVERLAYS
    call spool_move_recover
    jnc .scan
    mov si, spool_move_error
    call boot_log
    jmp .restore
.scan:
%endif
    xor bx, bx
.group:
    mov byte [spool_slots+bx], 0xff
    xor dx, dx
.candidate:
    call spool_header
    jc .next
    mov ax, [swap_sector+SPOOL_HEADER_GEN]
    imul di, bx, 512
    cmp di, [spool_limit]
    jae .next
    add di, SPOOL_STORE
    mov cx, STORE_SEG
    mov es, cx
    cmp byte [spool_slots+bx], 0xff
    je .install
    mov cx, ax
    sub cx, [es:di+SPOOL_HEADER_GEN]
    jle .next
.install:
    mov [spool_slots+bx], dl
    mov si, swap_sector
    mov cx, 256
    rep movsw
.next:
    inc dx
    cmp dx, 2
    jb .candidate
    inc bx
    imul ax, bx, 512
    cmp ax, [spool_limit]
    jb .group
.restore:
    pop es
    popa
.done:
    ret

; Load and verify one directory bank. BX is the group and DX the bank.
spool_header:
    pusha
    mov ax, KD
    mov es, ax
    call spool_header_lba
    call spool_read_block
    jc .bad
    mov si, spool_magic
    mov di, swap_sector
    mov cx, spool_magic_end-spool_magic-2
    repe cmpsb
    jne .bad
    cmp byte [es:di+1], 0
    jne .bad
    xor ax, ax
    mov al, [es:di]
    sub al, '0'
    cmp al, SPOOL_FORMAT_FLAT
    jb .bad
    cmp al, SPOOL_FORMAT_WIDE
    ja .bad
    jne .version
    cmp word [cf_limit], CF_SPOOL_WIDE_SECTORS
    jb .bad
.version:
    mov bp, ax
    cmp byte [spool_ready], 0
    je .checksum
    cmp al, [spool_ready]
    jne .bad
.checksum:
    mov dx, [swap_sector+SPOOL_HEADER_SUM]
    mov word [swap_sector+SPOOL_HEADER_SUM], 0
    mov si, swap_sector
    mov cx, 512
    call disk_checksum_at
    cmp ax, dx
    jne .bad
    mov bx, swap_sector+SPOOL_RECORD
.record:
    mov di, bx
    mov cx, SPOOL_LENGTH
    cmp bp, SPOOL_FORMAT_DIRS
    jb .name
    mov cx, SPOOL_PARENT_SLOT
.name:
    xor ax, ax
    repne scasb
    jne .bad
    add bx, SPOOL_RECORD
    cmp bx, swap_sector+512
    jb .record
    mov ax, bp
    mov [spool_ready], al
    cmp al, SPOOL_FORMAT_WIDE
    je .ready
    cmp word [spool_limit], SPOOL_GROUPS*512
    jbe .ready
    mov word [spool_limit], SPOOL_GROUPS*512
.ready:
    popa
    clc
    ret
.bad:
    popa
    stc
    ret

spool_header_lba:
    imul ax, bx, SPOOL_GROUP_SECTORS
    add dx, ax
    add dx, CF_SPOOL_LBA
    ret

; Commit the directory in STORE. The caller rolls back the changed record
; if this write fails. The other bank remains available during the write.
spool_commit:
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [spool_ready], 0
    je ata_unavailable
%endif
    pusha
    push es
    mov ax, STORE_SEG
    mov es, ax
    and bx, -512
    lea si, [bx+SPOOL_STORE]
    shr bx, 9
    inc word [es:si+SPOOL_HEADER_GEN]
    mov word [es:si+SPOOL_HEADER_SUM], 0
    mov cx, 512
    call disk_checksum_at
    mov [es:si+SPOOL_HEADER_SUM], ax
    xor dx, dx
    mov dl, [spool_slots+bx]
    xor dl, 1
    push bx
    push dx
    push si
    call spool_header_lba
    push ds
    push es
    pop ds
    mov cx, 1
    mov al, 0x30
    call ata_transfer
    pop ds
    pop si
    pop dx
    pop bx
    jc .rollback
    mov [spool_slots+bx], dl
    jmp .done
.rollback:
    dec word [es:si+SPOOL_HEADER_GEN]
.done:
    pop es
    popa
    ret

%ifdef CF_COMMAND_OVERLAYS
%include "spool-mtime.inc"
%endif

; Canonical path in SI. On success SI points at the basename.
spool_path:
    cmp byte [spool_ready], 0
    je .miss
%ifdef CF_COMMAND_OVERLAYS
    cmp word [si], '/u'
    je spool_usr_path
%endif
    cmp word [si], '/s'
    jne .miss
    cmp word [si+2], 'po'
    jne .miss
    cmp word [si+4], 'ol'
    jne .miss
    cmp byte [si+6], 0
    je .root
    cmp byte [si+6], '/'
    jne .miss
    add si, 7
    clc
    ret
.root:
    add si, 6
    clc
    ret
.miss:
    stc
    ret

%ifdef CF_COMMAND_OVERLAYS
; The shipped subtrees and optional source volume keep their own paths.
spool_usr_path:
    cmp word [si+2], 'sr'
    jne .miss
    cmp byte [si+4], 0
    je .root
    cmp byte [si+4], '/'
    jne .miss
    push es
    push ds
    pop es
    add si, 5
    call spool_usr_reserved_name
    pop es
    jnc .done
    lea si, [si-5]
    ret
.root:
    lea si, [si+4]
.done:
    ret
.miss:
    stc
    ret

; Carry identifies a reserved first component in ES:SI.
spool_usr_reserved_name:
    push ax
    push di
    mov di, spool_usr_reserved
.candidate:
    call vfs_directory_prefix
    jnc .reserved
.skip:
    mov al, [di]
    inc di
    test al, al
    jnz .skip
    cmp byte [di], 0
    jne .candidate
    clc
    jmp .restore
.reserved:
    stc
.restore:
    pop di
    pop ax
    ret

spool_usr_reserved db "bin",0,"sbin",0,"lib",0,"include",0
                   db "share",0,"src",0,"obj",0,"local",0,0
%endif

; Scan a basename in SI. BX is the relative record address, DI the
; absolute STORE offset. A free record with a live handle stays reserved.
spool_find:
    mov ax, STORE_SEG
    mov es, ax
    mov bx, SPOOL_RECORD
.next:
    call spool_record_address
    jc .advance
    cmp byte [spool_ready], SPOOL_FORMAT_DIRS
    jb .name
    mov al, [es:di+SPOOL_PARENT_SLOT]
    and al, SPOOL_SLOT_MASK
    cmp al, [spool_parent_slot]
    jne .advance
    mov ax, [spool_parent_id]
    cmp ax, [es:di+SPOOL_PARENT_ID]
    jne .advance
.name:
    call vfs_name_equal
    je .found
.advance:
    add bx, SPOOL_RECORD
    cmp bx, [spool_limit]
    jb .next
    stc
.found:
    ret

; Resolve the parent components of a relative path, leaving SI at the leaf.
spool_select:
    mov word [spool_exclude], 0
.except:
    xor ax, ax
    mov [spool_parent_slot], al
    mov [spool_parent_id], ax
    cmp byte [spool_ready], SPOOL_FORMAT_DIRS
    jb .ready
.component:
    mov bx, si
    cmp byte [bx], 0
    je .bad
    cmp byte [bx], '/'
    je .bad
.scan:
    cmp byte [bx], 0
    je .ready
    cmp byte [bx], '/'
    je .parent
    inc bx
    jmp .scan
.parent:
    mov byte [bx], 0
    push bx
    call spool_find
    pop dx
    pushf
    xchg bx, dx
    mov byte [bx], '/'
    popf
    jc .bad
    cmp dx, [spool_exclude]
    je .bad
    test byte [es:di+SPOOL_PARENT_SLOT], SPOOL_DIR
    jz .bad
    mov ax, dx
    shr ax, 6
    mov [spool_parent_slot], al
    mov ax, [es:di+SPOOL_ID]
    mov [spool_parent_id], ax
    lea si, [bx+1]
    jmp .component
.ready:
    clc
    ret
.bad:
    stc
    ret

; BX is a record offset including each group's header record.
spool_record_address:
    test bx, 511
    jz .missing
    mov di, bx
    shr di, 9
    cmp byte [spool_slots+di], 2
    jae .missing
    lea di, [bx+SPOOL_STORE]
    clc
    ret
.missing:
    stc
    ret

; An unlinked file still occupies its slot while a handle pins it.
spool_record_free:
    cmp byte [es:di], 0
    jne .done
    push di
    mov di, bx
    shr di, 6
    cmp byte [ss:SPOOL_REFS+di-1], 0
    pop di
.done:
    ret

spool_open:
    cmp byte [si], 0
    je .bad
    call spool_select
    jc .bad
    call spool_find
    jc .create
    call spool_is_directory
    jne .bad
    mov ax, [bp+F_CX]
    and ax, O_CREAT | O_EXCL
    cmp ax, O_CREAT | O_EXCL
    je .bad
%ifdef CF_EXTENDED_IO
    test word [bp+F_CX], O_ACCMODE
    jz .read_only
    call spool_exec_busy
    jc .bad
.read_only:
%endif
    test word [bp+F_CX], O_TRUNC
    jz .attach
    xor cx, cx
    call spool_size_commit
    jc .bad
.attach:
    mov dx, bx
    shr bx, 6
    inc byte [ss:SPOOL_REFS+bx-1]
    mov ax, VFS_SPOOL
    xor cx, cx
    ret
.create:
    test word [bp+F_CX], O_CREAT
    jz .bad
    call spool_create
    jnc .attach
.bad:
    stc
    ret

; Validate a basename and return its size including the terminator in CX.
spool_name_size:
    push si
    mov cx, SPOOL_LENGTH
    cmp byte [spool_ready], SPOOL_FORMAT_DIRS
    jb .name
    mov cx, SPOOL_PARENT_SLOT
.name:
    lodsb
    cmp al, '/'
    je .bad
    test al, al
    jz .slots
    loop .name
.bad:
    pop si
    stc
    ret
.slots:
    pop ax
    mov cx, si
    sub cx, ax
    mov si, ax
    ret

; Install an empty file from a basename in SI, returning the record in BX.
spool_create:
    xor dx, dx
.typed:
%ifdef CF_SPLIT_SHELL
    call spool_prepare_empty
    jc .bad
    jmp spool_publish
.bad:
    ret

spool_prepare_empty:
%endif
    call spool_name_size
    jc .bad
%ifdef CF_SPLIT_SHELL
    call spool_free_slot
    jc .bad
    mov word [es:di+SPOOL_LENGTH], 0
    ret
.bad:
    stc
    ret

; Return a free, unpinned record in BX and ES:DI. ES is STORE_SEG.
spool_free_slot:
%endif
    mov bx, SPOOL_RECORD
.scan:
    call spool_record_address
    jc .next
    call spool_record_free
    je .found
.next:
    add bx, SPOOL_RECORD
    cmp bx, [spool_limit]
    jb .scan
.bad:
    stc
    ret
.found:
%ifdef CF_SPLIT_SHELL
    clc
    ret

; Publish an initialized record with a validated basename in DS:SI, CX
; bytes including its terminator, and the directory bit in DH.
spool_publish:
    call spool_initialize_record
    push si
    mov si, 2
    call spool_commit_mtime
    pop si
    jmp spool_publish_result

spool_initialize_record:
%ifdef CF_COMMAND_OVERLAYS
    push ax
    push di
    call spool_exec_mode_address
    mov byte [es:di], 0
    pop di
    pop ax
%endif
%else
    mov word [es:di+SPOOL_LENGTH], 0
%endif
    cmp byte [spool_ready], SPOOL_FORMAT_DIRS
    jb .identify
    mov al, [spool_parent_slot]
    or al, dh
    mov [es:di+SPOOL_PARENT_SLOT], al
    mov ax, [spool_parent_id]
    mov [es:di+SPOOL_PARENT_ID], ax
.identify:
    call spool_new_id
    push di
    rep movsb
    pop di
%ifdef CF_COMMAND_OVERLAYS
    ret

spool_publish_result:
%else
    call spool_commit
%endif
    jnc .done
    mov byte [es:di], 0
.done:
    ret

spool_new_id:
    push di
    mov di, bx
    and di, -512
    mov ax, [es:di+SPOOL_STORE+SPOOL_HEADER_GEN]
    inc ax
    pop di
    mov [es:di+SPOOL_ID], ax
    ret

spool_is_directory:
    cmp byte [spool_ready], SPOOL_FORMAT_DIRS
    jb .flat
    test byte [es:di+SPOOL_PARENT_SLOT], SPOOL_DIR
    ret
.flat:
    cmp ax, ax
    ret

; Load live length into AX, with relative record address in BX.
spool_fd_length:
    mov bx, [ss:di+2]
    push es
    mov ax, STORE_SEG
    mov es, ax
    mov ax, [es:bx+SPOOL_STORE+SPOOL_LENGTH]
    pop es
    ret

; BX identifies the record, CX new length. Preserve the user selector.
spool_size_commit:
    push es
    mov ax, STORE_SEG
    mov es, ax
    mov ax, [es:bx+SPOOL_STORE+SPOOL_LENGTH]
    cmp ax, cx
%ifdef CF_COMMAND_OVERLAYS
    push si
    mov si, 0
    je .commit
    inc si
.commit:
    mov [es:bx+SPOOL_STORE+SPOOL_LENGTH], cx
    call spool_commit_mtime
    pop si
%else
    je .done
    mov [es:bx+SPOOL_STORE+SPOOL_LENGTH], cx
    call spool_commit
%endif
    jnc .done
    mov [es:bx+SPOOL_STORE+SPOOL_LENGTH], ax
.done:
    pop es
    ret

spool_fd_read:
    call spool_fd_length
    call spool_data_lba
    push word VFS_SPOOL
    jmp proc_fd_read.size

spool_fd_write:
    test cx, cx
    jz vfs_empty
    jns .length
    mov cx, 0x7fff              ; Maximum positive ssize_t on the 286.
.length:
    call spool_fd_length
%ifdef CF_EXTENDED_IO
    call spool_exec_busy
    jc syscall.invalid
%endif
    mov si, [ss:di+VFS_POS]
    test byte [ss:di+VFS_MODE], O_APPEND
    jz .range
    mov si, ax
.range:
    mov dx, SPOOL_MAX
    sub dx, si
    jbe syscall.invalid
    cmp cx, dx
    jbe .grow
    mov cx, dx
.grow:
    call spool_fill
    jc syscall.invalid
    push ax                    ; previous length
    push di                    ; descriptor
    mov di, si                 ; starting offset
    mov ax, si
    mov si, [bp+F_DX]
.write_more:
    push ax
    push cx
    call spool_patch
    pop cx
    pop dx                     ; offset of this write
    jc .write_failed
    add si, ax
    add dx, ax
    sub cx, ax
    mov ax, dx
    jnz .write_more
.publish:
    mov dx, di
    sub ax, dx
    pop di
    pop cx
    add dx, ax
    cmp dx, cx
%ifdef CF_COMMAND_OVERLAYS
    jbe .commit_size
    mov cx, dx
.commit_size:
%else
    jbe .offset
    mov cx, dx
%endif
    push ax
    push dx
    call spool_size_commit
    pop dx
    pop ax
    jc syscall.invalid
.offset:
    mov [ss:di+VFS_POS], dx
    jmp sys_return
.write_failed:
    ; Report the prefix written before a disk error.
    mov ax, dx
    cmp ax, di
    jne .publish
    add sp, 4
    jmp syscall.invalid

spool_fd_truncate:
    call spool_fd_length
%ifdef CF_EXTENDED_IO
    call spool_exec_busy
    jc syscall.invalid
%endif
    call spool_fill
    jc syscall.invalid
    mov cx, si
    call spool_size_commit
    jc syscall.invalid
    jmp vfs_empty

; Extend the initialized data from AX to SI with zeros. The caller
; publishes the new length only after all necessary writes succeed.
spool_fill:
    cmp ax, si
    jae .done
    pusha
    push es
    mov dx, KD
    mov es, dx
.loop:
    mov cx, si
    sub cx, ax
    jbe .filled
    push ax
    call spool_patch
    pop dx
    jc .return
    add ax, dx
    jmp .loop
.filled:
    clc
.return:
    pop es
    popa
.done:
    ret

; BX record address, AX file offset, CX count, ES:SI data. A kernel ES
; requests zeroes. Return the bytes written within this sector in AX.
spool_patch:
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [spool_ready], 0
    je ata_unavailable
%endif
    push di
    push si
    push bx
    mov di, ax
    and di, 511
    shr ax, 9
    call spool_data_lba
    add dx, ax
    mov ax, 512
    sub ax, di
    cmp cx, ax
    jbe .prepare
    mov cx, ax
.prepare:
    cmp cx, 512
    je .copy
    call spool_read_block
    jc .done
.copy:
    push cx
    push es
    push ds
    mov ax, es
    mov ds, ax
    mov bx, KD
    mov es, bx
    add di, swap_sector
    cmp ax, bx
    je .zero
    rep movsb
    jmp .patch
.zero:
    xor ax, ax
    rep stosb
.patch:
    pop ds
    pop es
%ifdef CF_COMMAND_OVERLAYS
    call cf_cache_lookup
    jc .write
    mov word [cf_cache_lba+bx], 0
.write:
%endif
    mov si, swap_sector
    mov cx, 1
    mov al, 0x30
    call ata_transfer
    pop ax
.done:
    pop bx
    pop si
    pop di
    ret

; Translate a directory byte offset to the first sector of its extent.
spool_data_lba:
    mov dx, bx
    shr dx, 9
    imul dx, dx, SPOOL_GROUP_SECTORS-1024
    add dx, bx
    add dx, bx
    add dx, SPOOL_DATA
    ret

; DX volume-relative LBA. Read one sector into kernel scratch.
spool_read_block:
    pusha
    push es
    mov ax, KD
    mov es, ax
    mov di, swap_sector
    mov cx, 1
    mov al, 0x20
    call ata_transfer
    pop es
    popa
    ret

%ifdef CF_COMMAND_OVERLAYS
%if CF_DATA_CACHE+512*CF_DATA_CACHE_SLOTS > SPOOL_STORE
    %error CF data cache exceeds executable staging space
%endif
; BX returns the matching cache offset, or a free offset on a miss.
; CF is set on a miss. If all slots are occupied, BX is past the end.
cf_cache_lookup:
    mov ax, CF_DATA_CACHE_SLOTS*2
    xor bx, bx
.slot:
    cmp dx, [cf_cache_lba+bx]
    je .found
    cmp word [cf_cache_lba+bx], 0
    jne .advance
    mov ax, bx
.advance:
    add bx, 2
    cmp bx, CF_DATA_CACHE_SLOTS*2
    jb .slot
    mov bx, ax
    stc
    ret
.found:
    clc
    ret

cf_read_cached:
    call cf_cache_fetch
    jc .done
    jmp vfs_read_span.store
.done:
    ret

; DX is the partition-relative sector. Return its STORE offset in DX.
; Reuse executable staging space for root and spool data between loads.
cf_cache_fetch:
    call cf_cache_lookup
    jnc .hit
    inc word [cf_cache_misses]
    cmp bx, CF_DATA_CACHE_SLOTS*2
    jb .read
    mov bx, [cf_cache_next]
    add word [cf_cache_next], 2
    and word [cf_cache_next], (CF_DATA_CACHE_SLOTS-1)*2
.read:
    mov word [cf_cache_lba+bx], 0
%ifdef CF_READ_ONLY_CACHE
    call cf_ro_root_get
    jnc .loaded
%endif
    push es
    push di
    push si
    push cx
    push dx
    push bx
    mov ax, STORE_SEG
    mov es, ax
    mov di, bx
    shl di, 8
    add di, CF_DATA_CACHE
    mov cx, 1
    mov al, 0x20
    call ata_transfer
    pop bx
    pop dx
    pop cx
    pop si
    pop di
    pop es
    jc .done
%ifdef CF_READ_ONLY_CACHE
    call cf_ro_root_put
.loaded:
%endif
    mov [cf_cache_lba+bx], dx
    jmp .copy
.hit:
    inc word [cf_cache_hits]
.copy:
    shl bx, 8
    lea dx, [bx+CF_DATA_CACHE]
    clc
.done:
    ret

proc_cf_cache:
    call get_current_tty
    mov si, cf_cache_hits_text
    call tty_puts
    mov ax, [cf_cache_hits]
    call kdecimal
    mov si, cf_cache_misses_text
    call tty_puts
    mov ax, [cf_cache_misses]
    call kdecimal
    mov si, kernel_newline
    call tty_puts
%ifdef CF_MEMORY_CACHE
    call ram_cache_report
%endif
%ifdef CF_VGA_CACHE
    cmp word [vga_cache_mask], 0
    je .done
    mov si, vga_cache_off_msg
    cmp byte [vga_cache_disabled], 0
    jne .report
    mov si, vga_cache_msg
    call tty_puts
    mov ax, [vga_cache_hits]
    call kdecimal
    mov si, vga_cache_size_prefix
    call tty_puts
    mov ax, [vga_cache_mask]
    inc ax
    shr ax, 1
    call kdecimal
    mov si, vga_cache_size_suffix
.report:
    call tty_puts
.done:
%endif
    jmp vfs_empty

cf_cache_hits_text db "CF data cache hits ",0
cf_cache_misses_text db ", misses ",0
%endif

%ifdef CF_EXTENDED_IO
; Bind disk-backed text only when it matches the image copied at exec.
; BX is the new worker; the caller's launch buffer is in its shell arena.
spool_exec_bind:
    pusha
    push es
    push bx
    cmp word [bp+F_DX], root_buffer_a
    je .record
    cmp word [bp+F_DX], cc_source
    jne .done
.record:
    mov bx, [bp+F_SI]
%ifdef CF_COMMAND_OVERLAYS
    test bx, bx
    js .catalog
%endif
    cmp bx, [spool_limit]
    jae .done
    test bx, SPOOL_RECORD-1
    jnz .done
    call spool_record_address
    jc .done
    mov ax, STORE_SEG
    mov es, ax
    cmp byte [es:di], 0
    je .done
    mov ax, [bp+F_DI]
    cmp ax, [es:di+SPOOL_ID]
    jne .done
    mov cx, [bp+F_CX]
    cmp cx, [es:di+SPOOL_LENGTH]
    jne .done
    mov di, bx
    shr di, 6
    cmp byte [ss:SPOOL_REFS+di-1], 0
    je .stage
    call spool_exec_busy
    jnc .done
.stage:
    call spool_exec_stage
    jc .done
.compare:
    push ax
    mov di, [current]
    mov es, [user_alias+di]
    mov di, [bp+F_DX]
    push ds
    mov ax, STORE_SEG
    mov ds, ax
    mov si, SRC_CACHE_STORE
    repe cmpsb
    pop ds
    jne .stale
    pop ax
    pop di
    mov [ss:EXEC_SPOOL+di-2*TTY_COUNT], bx
    mov [ss:SWAP_TEXT_SUM+di-2*TTY_COUNT], ax
%ifdef CF_COMMAND_OVERLAYS
    test bx, bx
    js .restore
%endif
    shr bx, 6
    inc byte [ss:SPOOL_REFS+bx-1]
    jmp .restore
%ifdef CF_COMMAND_OVERLAYS
.catalog:
    call source_exec_stage
    jc .done
    cmp cx, [bp+F_CX]
    je .compare
    jmp .done
%endif
.stale:
    pop ax
.done:
    add sp, 2
.restore:
    pop es
    popa
    ret

; Stage the executable in the shared cache and return its checksum in AX.
; BX is a spool record offset or a tagged source index.
spool_exec_stage:
%ifdef CF_COMMAND_OVERLAYS
    test bx, bx
    js source_exec_stage
%endif
    push es
    push bx
    push cx
    push dx
    push si
    push di
    mov ax, STORE_SEG
    mov es, ax
    mov cx, [es:bx+SPOOL_STORE+SPOOL_LENGTH]
    cmp cx, EXEC_HEADER
    jb .invalid
    cmp cx, EXEC_IMAGE_MAX
    ja .invalid
    add cx, 511
    shr cx, 9
    mov word [src_cache_lba], 0
    mov byte [fat_cache_valid], 0
%ifdef CF_COMMAND_OVERLAYS
    cmp cx, 2
    jbe .read
    push cx
    sub cx, 2
    cmp cx, CF_DATA_CACHE_SLOTS
    jbe .cache_count
    mov cx, CF_DATA_CACHE_SLOTS
.cache_count:
    xor si, si
.invalidate:
    mov word [cf_cache_lba+si], 0
    add si, 2
    loop .invalidate
    pop cx
.read:
%endif
    call spool_data_lba
    mov di, SRC_CACHE_STORE
    mov al, 0x20
    push cx
    call ata_transfer
    pop cx
    jc .done
    shl cx, 9
    mov si, SRC_CACHE_STORE
    call disk_checksum_at
    clc
    jmp .done
.invalid:
    stc
.done:
    pop di
    pop si
    pop dx
    pop cx
    pop bx
    pop es
    ret

spool_exec_release:
    push si
    mov si, [ss:EXEC_SPOOL+bx-2*TTY_COUNT]
    test si, si
    jz .done
    mov word [ss:EXEC_SPOOL+bx-2*TTY_COUNT], 0
%ifdef CF_COMMAND_OVERLAYS
    js .done
%endif
    shr si, 6
    dec byte [ss:SPOOL_REFS+si-1]
.done:
    pop si
    ret

; An executable's pinned data remains immutable, including after unlink.
spool_exec_busy:
    push si
    mov si, EXEC_SPOOL
.next:
    cmp bx, [ss:si]
    je .busy
    add si, 2
    cmp si, EXEC_SPOOL+TEXT_STATE_BYTES
    jb .next
    pop si
    clc
    ret
.busy:
    pop si
    stc
    ret
%endif

; Shell directory operations. Names are already canonical. Operation 0
; looks up a path. A file returns a record offset in AX, length in CX,
; and ID in DX. A directory returns AX zero, its ID in CX and slot in DX.
; Operation 1 copies a numbered record; operation 2 removes a path.
; Rename takes the old path in DX and the new path in SI.
; Replace, append, and create take a contiguous buffer.
proc_spool_directory:
    cmp bx, 2*TTY_COUNT
%ifdef CF_COMMAND_OVERLAYS
    jb .shell
    ; Native chmod can change the execute mode of a writable CF file.
    cmp word [bp+F_CX], SPOOL_EXEC_MODE
    jne syscall.invalid
    mov ax, [bp+F_BX]
    mov dx, SPOOL_EXEC_ALLOW
    cmp ax, 0o755
    je .mode
    cmp ax, 0o644
    jne syscall.invalid
    inc dx                      ; SPOOL_EXEC_ALLOW to SPOOL_EXEC_DENY
.mode:
    mov [bp+F_BX], dx
    ; Native chmod also accepts a path relative to the worker's directory.
    call vfs_copy_path
    mov si, vfs_path
    jmp .path_ready
.shell:
    cmp word [bp+F_CX], SPOOL_STAGE_ABORT
    je spool_stage_abort
%ifdef CF_AS_STORAGE
    cmp word [bp+F_CX], SPOOL_WORK_CLOSE
    je spool_work_close
%endif
%else
    jae syscall.invalid
%endif
    cmp byte [spool_ready], 0
    je syscall.invalid
    mov ax, [bp+F_CX]
    cmp ax, 1
    je .entry
%ifdef CF_COMMAND_OVERLAYS
    cmp ax, SPOOL_LIST_MTIME
    je .entry
    cmp ax, SPOOL_LIST_USR_MTIME
    je .entry
    cmp ax, SPOOL_CHECK_PATH
    ja syscall.invalid
    cmp ax, SPOOL_EXEC_MODE
    jae .path
%ifdef CF_AS_STORAGE
    cmp ax, SPOOL_WORK_OPEN
    je spool_work_open
    cmp ax, SPOOL_WORK_READ
    je spool_work_read
    cmp ax, SPOOL_WORK_WRITE
    je spool_work_write
%endif
    cmp ax, SPOOL_TOUCH_REFERENCE_EXISTING
%elifdef CF_EXTENDED_IO
    cmp ax, SPOOL_REDIRECT
%else
    cmp ax, SPOOL_RMDIR
%endif
    ja syscall.invalid
%ifdef CF_COMMAND_OVERLAYS
    cmp ax, SPOOL_STAGE_WRITE
    je spool_stage_write
.path:
%endif
    mov dx, [user_sizes+bx]
    mov es, [user_alias+bx]
    mov si, [bp+F_DX]
    mov di, vfs_input
    call copy_user_path
    mov si, vfs_input
%ifdef CF_COMMAND_OVERLAYS
.path_ready:
%endif
    jc syscall.invalid
    call spool_path
    jc syscall.invalid
    cmp byte [si], 0
    jne .file
    cmp word [bp+F_CX], 0
    jne syscall.invalid
    mov word [bp+F_DX], 0
    jmp vfs_empty
.file:
%ifdef CF_COMMAND_OVERLAYS
    cmp word [bp+F_CX], SPOOL_CHECK_PATH
    je vfs_empty
%endif
    call spool_select
%ifdef CF_COMMAND_OVERLAYS
    jnc .selected
    cmp word [bp+F_CX], SPOOL_TOUCH_EXISTING
    je vfs_empty
    cmp word [bp+F_CX], SPOOL_TOUCH_REFERENCE_EXISTING
    je vfs_empty
    jmp syscall.invalid
.selected:
%else
    jc syscall.invalid
%endif
%ifdef CF_EXTENDED_IO
    cmp word [bp+F_CX], SPOOL_REDIRECT
    je spool_capture_begin
%endif
    cmp word [bp+F_CX], SPOOL_MKDIR
    je .mkdir
    cmp word [bp+F_CX], SPOOL_RMDIR
    je .rmdir
    cmp word [bp+F_CX], SPOOL_RENAME
    je spool_rename
%ifdef CF_COMMAND_OVERLAYS
    cmp word [bp+F_CX], SPOOL_RENAME_NOREPLACE
    je spool_rename
    cmp word [bp+F_CX], SPOOL_TRANSFER
    je spool_rename
    cmp word [bp+F_CX], SPOOL_STAGE_OPEN
    je spool_stage_open
    cmp word [bp+F_CX], SPOOL_STAGE_OPEN_REPLACE
    je spool_stage_open
    cmp word [bp+F_CX], SPOOL_STAGE_PUBLISH
    je spool_stage_publish
    cmp word [bp+F_CX], SPOOL_STAGE_PUBLISH_REPLACE
    je spool_stage_publish
    cmp word [bp+F_CX], SPOOL_TOUCH
    je .touch
    cmp word [bp+F_CX], SPOOL_TOUCH_EXISTING
    je .touch
    cmp word [bp+F_CX], SPOOL_EXEC_MODE
    je spool_exec_mode
    cmp word [bp+F_CX], SPOOL_TOUCH_REFERENCE
    jae .touch_reference
%endif
    cmp word [bp+F_CX], SPOOL_REPLACE
%ifdef CF_COMMAND_OVERLAYS
    jb .lookup
    cmp word [bp+F_CX], SPOOL_MTIME
    jne spool_put_buffer
.lookup:
%else
    jae spool_put_buffer
%endif
    call spool_find
    jc syscall.invalid
%ifdef CF_COMMAND_OVERLAYS
    cmp word [bp+F_CX], SPOOL_MTIME
    je .mtime
%endif
    cmp word [bp+F_CX], 2
    je .unlink
    call spool_is_directory
    jne .directory
    mov ax, [es:di+SPOOL_LENGTH]
    mov [bp+F_CX], ax
    mov ax, [es:di+SPOOL_ID]
    mov [bp+F_DX], ax
    mov ax, bx
    jmp sys_return
.directory:
    mov ax, [es:di+SPOOL_ID]
    mov [bp+F_CX], ax
    mov ax, bx
    shr ax, 6
    mov [bp+F_DX], ax
    jmp vfs_empty
.mkdir:
    cmp byte [spool_ready], SPOOL_FORMAT_DIRS
    jb syscall.invalid
    call spool_find
    jnc syscall.invalid
    mov dh, SPOOL_DIR
    call spool_create.typed
.edited:
    jc syscall.invalid
    jmp vfs_empty
%ifdef CF_COMMAND_OVERLAYS
.touch:
    call spool_find
    jc .touch_create
    xor si, si
    call spool_commit_mtime
    jmp .edited
.touch_create:
    cmp word [bp+F_CX], SPOOL_TOUCH_EXISTING
    je vfs_empty
    call spool_create
    jmp .edited
.touch_reference:
    call spool_validate_reference
    jc syscall.invalid
    call spool_find
    jc .reference_create
    xor si, si
    call .stamp_reference
    jmp .edited
.reference_create:
    cmp word [bp+F_CX], SPOOL_TOUCH_REFERENCE_EXISTING
    je vfs_empty
    xor dx, dx
    call spool_prepare_empty
    jc .edited
    call spool_initialize_record
    mov si, 2
    call .stamp_reference
    call spool_publish_result
    jmp .edited
.stamp_reference:
    mov ax, [bp+F_SI]
    mov dx, [bp+F_DI]
    jmp spool_commit_reference_mtime
%endif
.rmdir:
    call spool_find
    jc syscall.invalid
    call spool_is_directory
    je syscall.invalid
    call spool_empty_directory
    jc syscall.invalid
    jmp .remove
.unlink:
    call spool_is_directory
    jne syscall.invalid
.remove:
    mov al, [es:di]
    push ax
    mov byte [es:di], 0
    call spool_commit
    pop ax
    jnc vfs_empty
    mov [es:di], al
    jmp syscall.invalid
%ifdef CF_COMMAND_OVERLAYS
.mtime:
    mov word [bp+F_CX], FS_TEXT
    call spool_is_directory
    jne .mtime_directory
    call spool_read_exec_mode
    cmp al, SPOOL_EXEC_ALLOW
    jne .read_mtime
    mov word [bp+F_CX], FS_SPOOL_EXECUTABLE
    jmp .read_mtime
.mtime_directory:
    mov word [bp+F_CX], FS_DIR
.read_mtime:
    call spool_read_mtime
    mov [bp+F_DX], dx
    jmp sys_return
%endif
.entry:
    mov ax, [bp+F_BX]
    cmp ax, SPOOL_COUNT
    jae syscall.invalid
    xor dx, dx
    mov cx, SPOOL_GROUP_FILES
    div cx
    shl ax, 3
    add ax, dx
    inc ax
    shl ax, 6
    mov si, ax
%ifdef CF_COMMAND_OVERLAYS
    cmp word [bp+F_CX], 1
    je .record
    push es
    push bx
    mov bx, ax
    mov ax, STORE_SEG
    mov es, ax
    cmp word [bp+F_CX], SPOOL_LIST_USR_MTIME
    jne .metadata
    add si, SPOOL_STORE
    call spool_usr_reserved_name
    lea si, [bx]
    jc .reserved_entry
.metadata:
    call spool_read_exec_mode
    mov [bp+F_CX], ax
    call spool_read_mtime
    pop bx
    pop es
    mov [bp+F_SI], ax
    mov [bp+F_DI], dx
.record:
%endif
    add si, SPOOL_STORE
    mov cx, SPOOL_RECORD
    call vfs_user_span
    jc syscall.invalid
    push ds
    mov ax, STORE_SEG
    mov ds, ax
    rep movsb
    pop ds
    cmp byte [spool_ready], SPOOL_FORMAT_DIRS
    jae .listed
    mov word [es:di-SPOOL_RECORD+SPOOL_PARENT_ID], 0
    mov byte [es:di-SPOOL_RECORD+SPOOL_PARENT_SLOT], 0
.listed:
    jmp vfs_empty

%ifdef CF_COMMAND_OVERLAYS
.reserved_entry:
    pop bx
    pop es
    mov cx, 1
    call vfs_user_span
    jc syscall.invalid
    mov byte [es:di], 0
    jmp vfs_empty

spool_exec_mode:
    call spool_find
    jc .invalid
    call spool_is_directory
    jne .invalid
    mov cx, [bp+F_BX]
    jcxz .read
    cmp cx, SPOOL_EXEC_DENY
    ja .invalid
    call spool_exec_mode_address
    mov al, cl
    cmp al, [es:di]
    je vfs_empty
    xchg al, [es:di]
    call spool_commit
    jnc vfs_empty
    mov [es:di], al
.invalid:
    jmp syscall.invalid
.read:
    call spool_read_exec_mode
    jmp sys_return

spool_read_exec_mode:
    push di
    call spool_exec_mode_address
    xor ax, ax
    mov al, [es:di]
    pop di
    ret

; BX selects the record. ES is the live spool store.
spool_exec_mode_address:
    mov di, bx
    and di, 511
    shr di, 6
    mov ax, bx
    and ax, -512
    add di, ax
    add di, SPOOL_STORE+SPOOL_HEADER_EXEC-1
    ret
%endif

; An empty directory has no live records attached to its slot and ID.
spool_empty_directory:
    push bx
    mov dx, bx
    shr dx, 6
    mov cx, [es:di+SPOOL_ID]
    xor bx, bx
.next:
    add bx, SPOOL_RECORD
    cmp bx, [spool_limit]
    jae .empty
    call spool_record_address
    jc .next
    cmp byte [es:di], 0
    je .next
    mov al, [es:di+SPOOL_PARENT_SLOT]
    and al, SPOOL_SLOT_MASK
    cmp al, dl
    jne .next
    cmp cx, [es:di+SPOOL_PARENT_ID]
    jne .next
    pop bx
    stc
    ret
.empty:
    pop bx
    jmp spool_record_address

; One bank suffices when both names are in the same group.
spool_rename:
    call spool_find
    jc syscall.invalid
%ifdef CF_COMMAND_OVERLAYS
    cmp word [bp+F_CX], SPOOL_TRANSFER
    jne .source
    mov ax, [bp+F_DI]
    cmp [es:di+SPOOL_ID], ax
    jne syscall.invalid
.source:
%endif
    mov [spool_exclude], bx
    push si
    push bx
    mov bx, [current]
    mov dx, [user_sizes+bx]
    mov es, [user_alias+bx]
    mov si, [bp+F_SI]
    mov di, vfs_path
    call copy_user_path
    jc .bad_target
.target:
    mov si, vfs_path
    call spool_path
    jc .bad_target
    cmp byte [si], 0
    je .bad_target
    call spool_select.except
    jc .bad_target
    call spool_name_size
    jc .bad_target
    call spool_find
    pop ax
    jc .new_name
%ifdef CF_COMMAND_OVERLAYS
    cmp word [bp+F_CX], SPOOL_TRANSFER
    je .bad_source
%endif
    cmp ax, bx
    je .same
%ifdef CF_COMMAND_OVERLAYS
    cmp word [bp+F_CX], SPOOL_RENAME_NOREPLACE
    je .bad_source
%endif
    call spool_is_directory
    jne .bad_source
    xchg bx, ax
    call spool_record_address
    call spool_is_directory
    jne .bad_source
    xchg bx, ax
    lea di, [bx+SPOOL_STORE]
    mov dx, ax
    xor dx, bx
    test dx, -512
%ifdef CF_COMMAND_OVERLAYS
    jnz .cross
%else
    jnz .bad_source
%endif
    mov dl, [es:di]
    mov byte [es:di], 0
    jmp .apply
.new_name:
%ifdef CF_COMMAND_OVERLAYS
    cmp word [bp+F_CX], SPOOL_TRANSFER
    jne .empty_target
    cmp word [bp+F_BX], SPOOL_TRANSFER_MOVE
    jne spool_duplicate
.empty_target:
%endif
    xor di, di
.apply:
    push di
    push dx
    mov bx, ax
    call spool_record_address
    mov ax, [es:di+SPOOL_PARENT_ID]
    push ax
    mov al, [es:di+SPOOL_PARENT_SLOT]
    push ax
    cmp byte [spool_ready], SPOOL_FORMAT_DIRS
    jb .write_name
    and al, SPOOL_DIR
    or al, [spool_parent_slot]
    mov [es:di+SPOOL_PARENT_SLOT], al
    mov ax, [spool_parent_id]
    mov [es:di+SPOOL_PARENT_ID], ax
.write_name:
    rep movsb
    call spool_commit
    pop ax
    pop cx
    pop dx
    pop di
    pop si
    jnc vfs_empty
    test di, di
    jz .restore_source
    mov [es:di], dl
.restore_source:
    call spool_record_address
    mov [es:di+SPOOL_PARENT_SLOT], al
    mov [es:di+SPOOL_PARENT_ID], cx
    call spool_name_size
    rep movsb
    jmp syscall.invalid
.same:
    pop si
    jmp vfs_empty
%ifdef CF_COMMAND_OVERLAYS
.native:
    mov [spool_exclude], bx
    push si
    push bx
    jmp .target
.cross:
    call spool_move
    pop si
    jc syscall.invalid
    jmp vfs_empty
%endif
.bad_target:
    pop bx
.bad_source:
    pop si
    jmp syscall.invalid

%ifdef CF_COMMAND_OVERLAYS
%include "spool-stage.inc"
%ifdef CF_AS_STORAGE
%include "spool-work.inc"
%endif

; Copy data into a free extent and publish its name only after the writes.
; AX is the source record and SI/CX the checked destination basename.
spool_duplicate:
    pop dx                     ; old basename saved by spool_rename
    push si
    push cx
    mov bx, ax
    call spool_record_address
    call spool_is_directory
    jne .bad_source
    push word [es:di+SPOOL_LENGTH]
    call spool_data_lba
    push dx
    call spool_free_slot
    pop si
    pop cx
    jc .bad_source
    push cx
    call spool_duplicate_data
    pop ax
    pop cx
    pop si
    jc syscall.invalid
    mov [es:di+SPOOL_LENGTH], ax
    xor dx, dx
    call spool_publish
    jc syscall.invalid
    jmp vfs_empty
.bad_source:
    add sp, 4
    jmp syscall.invalid

; SI is the source LBA, BX the destination record, CX the file length.
spool_duplicate_data:
    pusha
    mov di, si
    add cx, 511
    shr cx, 9
    jcxz .complete
    call spool_data_lba
.next:
    xchg dx, di
    call spool_read_block
    xchg dx, di
    jc .done
    call cf_cache_lookup
    jc .write
    mov word [cf_cache_lba+bx], 0
.write:
    push cx
    push dx
    push di
    mov si, swap_sector
    mov cx, 1
    mov al, 0x30
    call ata_transfer
    pop di
    pop dx
    pop cx
    jc .done
    inc dx
    inc di
    loop .next
.complete:
    clc
.done:
    popa
    ret
%endif

; DX supplied the pathname. BX is the byte count and SI the caller buffer.
spool_put_buffer:
    mov di, [current]
    mov cx, [bp+F_BX]
    mov ax, [bp+F_SI]
    add ax, cx
    jc syscall.invalid
    cmp ax, [user_sizes+di]
    ja syscall.invalid
    call spool_find
    jc .create
%ifdef CF_COMMAND_OVERLAYS
    cmp word [bp+F_CX], SPOOL_CREATE
    je syscall.invalid
%endif
    call spool_is_directory
    jne syscall.invalid
%ifdef CF_EXTENDED_IO
    call spool_exec_busy
    jc syscall.invalid
%endif
    jmp .copy
.create:
    call spool_create
    jc syscall.invalid
.copy:
    xor ax, ax
    cmp word [bp+F_CX], SPOOL_APPEND
    jne .range
    mov ax, [es:di+SPOOL_LENGTH]
.range:
    mov cx, [bp+F_BX]
    mov dx, SPOOL_MAX
    sub dx, ax
    cmp cx, dx
    ja syscall.invalid
    mov di, [current]
    mov es, [user_alias+di]
    mov si, [bp+F_SI]
    call spool_write_span
    jc syscall.invalid
    mov cx, ax
    call spool_size_commit
    jc syscall.invalid
    jmp vfs_empty

; Write CX bytes from ES:SI at AX in record BX, returning the new offset.
spool_write_span:
    jcxz .done
.write:
    push cx
    push ax
    call spool_patch
    pop dx
    pop cx
    jc .error
    add si, ax
    sub cx, ax
    add ax, dx
    jcxz .done
    jmp .write
.done:
    clc
.error:
    ret

; Shell read from record BX, identity DI, byte offset SI, count CX, target DX.
proc_spool_read:
    cmp bx, 2*TTY_COUNT
    jae syscall.invalid
    cmp byte [spool_ready], 0
    je syscall.invalid
    call vfs_user_buffer
    jc syscall.invalid
    mov bx, [bp+F_BX]
%ifdef CF_COMMAND_OVERLAYS
    test bx, bx
    jz .pipe
%endif
    test bx, SPOOL_RECORD-1
    jnz syscall.invalid
    cmp bx, [spool_limit]
    jae syscall.invalid
    test bx, 511
    jz syscall.invalid
    push es
    mov ax, STORE_SEG
    mov es, ax
    cmp byte [es:bx+SPOOL_STORE], 0
    je .stale
    mov ax, [bp+F_DI]
    cmp ax, [es:bx+SPOOL_STORE+SPOOL_ID]
    jne .stale
.length:
    mov ax, [es:bx+SPOOL_STORE+SPOOL_LENGTH]
    pop es
    mov si, [bp+F_SI]
    sub ax, si
    jbe vfs_empty
    cmp cx, ax
    jbe .read
    mov cx, ax
.read:
    jcxz .empty
    call spool_data_lba
    mov ax, VFS_SPOOL
    call vfs_read_span
    jc syscall.invalid
    jmp sys_return
.empty:
    jmp vfs_empty
.stale:
    pop es
    jmp syscall.invalid
%ifdef CF_COMMAND_OVERLAYS
.pipe:
    mov bx, [current]
    mov bx, [pipe_record+bx]
    test bx, bx
    jz syscall.invalid
    push es
    mov ax, STORE_SEG
    mov es, ax
    jmp .length
%endif

proc_spool_usage:
    cmp byte [spool_ready], 0
%ifdef CF_COMMAND_OVERLAYS
    jne .count
    cmp word [bp+F_BX], DISKCTL_SPOOL_COUNTS
    je syscall.invalid
    jmp vfs_empty
.count:
%else
    je vfs_empty
%endif
    mov ax, STORE_SEG
    mov es, ax
    xor ax, ax
    xor cx, cx
    xor bx, bx
.next:
    add bx, SPOOL_RECORD
    cmp bx, [spool_limit]
    jae .report
    call spool_record_address
    jc .next
    call spool_record_free
    jne .occupied
    inc cx
    jmp .next
.occupied:
    inc ax
    jmp .next
.report:
%ifdef CF_COMMAND_OVERLAYS
%if SPOOL_COUNT > 255
    %error The native atinfo slot counts must fit in bytes
%endif
    cmp word [bp+F_BX], DISKCTL_SPOOL_COUNTS
    jne .text
    cmp word [bp+F_AX], SYS_ATINFO
    jne .counts
    mov ah, cl
    jmp sys_return
.counts:
    mov [bp+F_CX], cx
    jmp sys_return
.text:
%endif
    call get_current_tty
    mov si, spool_usage_name
    call tty_puts
    call kdecimal
    mov si, spool_usage_name+11
    call tty_puts
    mov ax, cx
    call kdecimal
    mov si, kernel_newline
    call tty_puts
    jmp vfs_empty

spool_usage_name db "/spool                ",0
spool_magic db "286BSD-SPOOL-v4",0
spool_magic_end:

%ifdef CF_COMMAND_OVERLAYS
%include "spool-move.inc"
%endif

%macro spool_bss 0
spool_ready resb 1
spool_limit resw 1
spool_slots resb SPOOL_WIDE_GROUPS
spool_parent_slot resb 1
spool_parent_id resw 1
spool_exclude resw 1
%ifdef CF_COMMAND_OVERLAYS
cf_cache_lba resw CF_DATA_CACHE_SLOTS
%endif
%endmacro
