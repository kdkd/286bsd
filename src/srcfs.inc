; Read-only source volume on the marked disk or staged by DOS. Cache one
; index sector in conventional memory and read record data on demand.
%define SRCFS_EXTRA_LBA 1152
%ifdef CF_COMMAND_OVERLAYS
    %ifndef CF_READ_ONLY_CACHE
        %define CF_CACHE_SOURCE_SECTORS 1
    %endif
%endif
%ifdef CF_COMMAND_OVERLAYS
%if CF_SHELL_AS_LBA < SRCFS_EXTRA_LBA || CF_SHELL_AS_LBA >= SRCFS_LBA
    %error The assembler overlay overlaps the source index or bootstrap records
%endif
%if CF_SHELL_LANGUAGE_LBA < SRCFS_EXTRA_LBA || CF_SHELL_LANGUAGE_LBA >= CF_SHELL_AS_LBA
    %error The language overlay overlaps source or assembler data
%endif
%if CF_SHELL_FILTER_LBA < SRCFS_EXTRA_LBA || CF_SHELL_FILTER_LBA >= CF_SHELL_PAGER_LBA
    %error The filter overlay overlaps bootstrap records or the pager overlay
%endif
%if CF_SHELL_PAGER_LBA < SRCFS_EXTRA_LBA || CF_SHELL_PAGER_LBA >= CF_SHELL_PAGER_END
    %error The pager overlay overlaps bootstrap records
%endif
%if CF_SHELL_PAGER_END > CF_SHELL_LANGUAGE_LBA
    %error The pager overlay overlaps the language overlay
%endif
%if CF_SHELL_FILES_LBA < SRCFS_LBA+1+SRCFS_MAX/8
    %error The file command overlay overlaps the source index
%endif
%if CF_SHELL_FILES_LBA >= CF_SHELL_BUILD_LBA
    %error The file command overlay overlaps the build overlay
%endif
%if CF_SHELL_BUILD_LBA < SRCFS_LBA+1+SRCFS_MAX/8 || CF_SHELL_BUILD_LBA >= CF_SHELL_BUILD_END
    %error The build overlay overlaps the source index
%endif
%if CF_SHELL_BUILD_END > CF_SPOOL_LBA-2*CF_ROOT_BANK_SECTORS
    %error The build overlay overlaps the extra root banks
%endif
%endif

proc_src_mount:
%ifdef FLOPPY_STORE
    call src_mount
    jc syscall.invalid
    jmp sys_return

src_mount:
%endif
%ifdef CF_READ_ONLY_CACHE
    call cf_ro_invalidate
%endif
%ifdef CF_COMMAND_OVERLAYS
    inc word [src_generation]
    call cf_clear_read_caches
%else
    mov word [src_cache_lba], 0
%endif
%ifdef CF_SRC_CACHE
    mov di, src_index_map
    xor ax, ax
    mov cx, (src_mount_state_end-src_index_map)/2
    rep stosw
%else
    mov word [src_count], 0
%endif
%ifndef CF_ROOT
    mov byte [src_from_dos], 0
    cmp word [dos_tree_length], 0
    je .disk
    mov byte [src_from_dos], 1
    jmp .header
.disk:
%endif
    call media_verify_disk
    jc .invalid
.header:
    mov dx, SRCFS_LBA
    call src_read_header
    jc .invalid
    mov si, src_magic
    mov cx, src_magic_end-src_magic-1
    repe cmpsb
    jne .invalid
    cmp byte [di+1], 0
    jne .invalid
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [di], '2'
    jne .invalid
    test byte [swap_sector+26], SRC_SORTED
    jz .invalid
%else
    and byte [swap_sector+26], ~SRC_PACKED
    cmp byte [di], '1'
    je .layout
    cmp byte [di], '2'
    jne .invalid
%endif
    or byte [swap_sector+26], SRC_PACKED
.layout:
%ifndef CF_ROOT
    cmp byte [src_from_dos], 0
    je .records
    mov ax, [dos_tree_length]
    shr ax, 9
    mov dx, [dos_tree2_length]
    shr dx, 9
    add ax, dx
    mov dx, [swap_sector+24]
    cmp ax, dx
    jb .invalid
    add dx, SRCFS_LBA
    mov [src_dos_end], dx
%endif
.records:
    mov cx, [swap_sector+20]
    test cx, cx
    jz .invalid
    cmp cx, SRCFS_MAX
    ja .invalid
    mov bx, cx
    add cx, 7
    shr cx, 3                 ; eight 64-byte records per sector
    mov dx, SRCFS_LBA+1
    mov ax, dx
    add ax, cx
    cmp ax, [swap_sector+22]
    jne .invalid
%ifndef CF_ROOT
    cmp byte [src_from_dos], 0
    je .store_first
    cmp ax, [src_dos_end]
    ja .invalid
.store_first:
%endif
    mov [src_first], ax
    mov al, [swap_sector+26]
    mov [src_flags], al
%ifdef CF_ROOT
    mov word [src_extra_first], SRCFS_EXTRA_LBA
%ifdef CF_COMMAND_OVERLAYS
    mov word [src_boot_first], CF_BOOT_LBA+1+CF_BOOT_MAX
%endif
%ifndef CF_COMMAND_OVERLAYS
    test al, SRC_PACKED
    jz .publish
%endif
    test al, SRC_EXTENDED
    jz .kernel_gap
    push bx
    call src_bootstrap_end
    pop bx
.kernel_gap:
%ifdef CF_COMMAND_OVERLAYS
    test byte [src_flags], SRC_BOOT_FREE
    jz .publish
    push bx
    call src_kernel_end
    pop bx
%endif
.publish:
%endif
    mov ax, bx
    mov [src_count], ax
%ifdef FLOPPY_STORE
    clc
    ret
.invalid:
    stc
    ret
%else
    jmp sys_return
.invalid:
    jmp syscall.invalid
%endif

; Read the header at DX into ES:DI and return DI at its start.
src_read_header:
    mov di, swap_sector
    mov cx, 1
    mov al, 0x20
    push di
    call src_transfer
    pop di
    ret

proc_src_entry:
%ifdef CF_COMMAND_OVERLAYS
    mov cx, SRC_RECORD
    call vfs_user_span
    jc .invalid
%else
    mov di, [bp+F_DX]
    mov ax, [user_sizes+bx]
    sub ax, SRC_RECORD
    cmp di, ax
    ja .invalid
%endif
    mov si, [bp+F_BX]
    cmp si, SRC_LOOKUP
    je .lookup
%ifdef CF_COMMAND_OVERLAYS
    cmp si, SRC_INDEX_COUNT
    je .indexed_count
    cmp si, SRC_CHILDREN
    je .lookup
%endif
    cmp si, [src_count]
    jae .invalid
    call src_record_address
    jc .invalid
.copy:
    mov ax, es
    mov es, [user_alias+bx]
    push ds
    mov ds, ax
    mov cx, SRC_RECORD
    rep movsb
    pop ds
    mov byte [es:di-SRC_RECORD+SRC_LENGTH-1], 0
    jmp vfs_empty
.lookup:
    mov es, [user_alias+bx]
    mov dx, [user_sizes+bx]
    mov si, [bp+F_SI]
    mov di, vfs_input
    call copy_user_path
    jc .invalid
    mov si, vfs_input
%ifdef CF_COMMAND_OVERLAYS
    cmp word [bp+F_BX], SRC_CHILDREN
    je .children
%endif
    call src_lookup_record
    jc .invalid
    mov [bp+F_BX], bx
    mov bx, [current]
    mov si, di
    mov di, [bp+F_DX]
    jmp .copy

%ifdef CF_COMMAND_OVERLAYS
.children:
    ; Find the insertion point for the directory prefix with its slash.
    mov bx, [src_count]
    test bx, bx
    jz .ordinal
    cmp byte [si], '/'
    jne .invalid
    cmp word [si], '/'
    je .search
    cmp di, vfs_input+FILE_NAME-1
    jae .ordinal
    mov word [di], '/'
.search:
    call src_lookup_record
    jnc .ordinal
    test di, di
    jz .invalid
    mov bx, cx
.ordinal:
    mov [bp+F_BX], bx
    jmp vfs_empty
.indexed_count:
    mov ax, [src_count]
    jmp sys_return
%endif
.invalid:
    jmp syscall.invalid

; Search for DS:SI. Return the ordinal in BX and record in ES:DI.
; A sorted miss leaves the insertion position in CX. DI is zero on I/O error.
; Embedded shells can also read source indexes in file order.
src_lookup_record:
    mov dx, [src_count]
    test dx, dx
    jz .missing
%ifndef CF_COMMAND_OVERLAYS
    xor bx, bx
    test byte [src_flags], SRC_SORTED
    jz .legacy
%endif
    xor cx, cx
.search:
    cmp cx, dx
    jae .missing
    mov bx, cx
    add bx, dx
    shr bx, 1
    call .compare
    je .match
    jb .lower
    lea cx, [bx+1]
    jmp .search
.lower:
    mov dx, bx
    jmp .search
%ifndef CF_COMMAND_OVERLAYS
.legacy:
    call .compare
    je .match
    inc bx
    cmp bx, dx
    jb .legacy
%endif
.missing:
    stc
    ret
.match:
    test di, di
    jz .missing
    dec di
    clc
    ret
.compare:
    push si
    mov si, bx
    call src_record_address
    mov di, si
    pop si
    jc .unreadable
    inc di
    jmp vfs_name_equal
.unreadable:
    xor di, di
    ret

proc_src_read:
    mov si, [bp+F_BX]
%ifdef CF_COMMAND_OVERLAYS
    test si, SRC_ROOT_HANDLE
    jnz proc_root_read.stream
%endif
    cmp si, [src_count]
    jae .invalid
    mov cx, [bp+F_CX]
    cmp cx, KERNEL_COPY_LIMIT
    ja .invalid
    call src_record_address
    jc .invalid
    cmp byte [es:si], FS_SOURCE
%ifdef CF_COMMAND_OVERLAYS
    je .file
    cmp byte [es:si], FS_EXECUTABLE
%endif
    jne .invalid
%ifdef CF_COMMAND_OVERLAYS
.file:
%endif
    mov ax, [es:si+SRC_LENGTH]
    sub ax, [bp+F_SI]
    jc .invalid
    cmp cx, ax
    jbe .length
    mov cx, ax
.length:
    jcxz .empty
    push cx
    call src_extent_fields
    pop cx
    jc .invalid
    mov si, [bp+F_SI]
    call src_advance
    jc .invalid
    mov ax, 512
    sub ax, si
    cmp cx, ax
    jbe .target
    mov cx, ax
.target:
    mov di, [bp+F_DX]
    mov ax, di
    add ax, cx
    jc .invalid
    cmp ax, [user_sizes+bx]
    ja .invalid
    jcxz .empty
%ifdef CF_CACHE_SOURCE_SECTORS
    ; The user destination cannot overlap the cache and staging buffer.
    mov es, [user_alias+bx]
    call cf_read_cached
    jc .invalid
%else
    push bx
    push cx
    push di
    push si
    mov ax, KD
    mov es, ax
    mov di, swap_sector
    mov cx, 1
    mov al, 0x20
    call src_transfer
    pop si
    pop di
    pop cx
    pop bx
    jc .invalid
    mov es, [user_alias+bx]
    add si, swap_sector
    mov ax, cx
    rep movsb
%endif
    jmp sys_return
.empty:
    jmp vfs_empty
.invalid:
    jmp syscall.invalid

%ifdef CF_ROOT
; A packed CF image can use complete sectors after its bootstrap records.
; An older image or an unreadable bootstrap header keeps the legacy bound.
src_bootstrap_end:
    mov dx, BOOT_SRC_LBA
    call src_read_header
    jc .done
    call boot_source_length
    jc .done
    dec ax
    shr ax, 9
    add ax, BOOT_SRC_LBA+1
    mov [src_extra_first], ax
.done:
    ret

%ifdef CF_COMMAND_OVERLAYS
; A disk may store source records after the last sector its boot header loads.
src_kernel_end:
    mov dx, CF_BOOT_LBA
    call src_read_header
    jc .done
    mov si, src_kernel_magic
    mov cx, src_kernel_magic_end-src_kernel_magic
    repe cmpsb
    jne .done
    mov ax, [swap_sector+16]
    dec ax
    cmp ax, CF_BOOT_MAX-1
    ja .done
    add ax, CF_BOOT_LBA+2
    mov [src_boot_first], ax
.done:
    ret

src_kernel_magic db "286BSD-BOOT-v1",0
src_kernel_magic_end:
%endif
%endif

; Decode ES:SI to DX first sector, DI offset within it, and CX length.
src_extent_fields:
    mov dx, [es:si+SRC_SECTOR]
    mov cx, [es:si+SRC_LENGTH]
%ifndef CF_COMMAND_OVERLAYS
    xor di, di
    test byte [src_flags], SRC_PACKED
    jz src_check_extent
%endif
    mov ax, dx
    and ax, 0x8000
    shr ax, 7
    mov al, [es:si+SRC_OFFSET]
    mov di, ax
    and dx, 0x7fff

; Check a file's full extent before accepting it through either read path.
; DX is its first sector, DI the displacement and CX its byte length.
src_check_extent:
    test cx, cx
    jz .invalid
    mov ax, cx
    dec ax
    add ax, di
    rcr ax, 1                  ; Include the carry from a 64 KiB file.
    shr ax, 8
    inc ax
    add ax, dx
    jc .invalid
%ifndef CF_ROOT
    cmp byte [src_from_dos], 0
    jne .dos
%endif
    cmp dx, CF_SPOOL_LBA
    jae .tail
    cmp dx, [src_first]
    jb .extra
%ifdef CF_COMMAND_OVERLAYS
    cmp ax, CF_SHELL_FILES_LBA
    jmp short .bound
%else
%ifdef CF_ROOT
%if CF_ROOT_EXTRA
    cmp ax, CF_SPOOL_LBA-cf_root_extra_sectors
    jbe .bound
    cmp byte [cf_root_ready], 0
    jne .invalid
%endif
%endif
    cmp ax, CF_SPOOL_LBA
    jmp short .bound
%endif
.extra:
%ifdef CF_ROOT
    cmp dx, [src_extra_first]
    jb .after_root
%else
    cmp dx, SRCFS_EXTRA_LBA
    jb .invalid
%endif
    test byte [src_flags], SRC_EXTENDED
    jz .invalid
%ifdef CF_COMMAND_OVERLAYS
    cmp ax, CF_SHELL_FILTER_LBA
%else
    cmp ax, SRCFS_LBA
%endif
    jmp short .bound
%ifdef CF_ROOT
.after_root:
%if CF_ROOT_LBA+cf_root_sectors > CF_ROOT_SOURCE_LBA
    cmp dx, CF_ROOT_LBA+cf_root_sectors
%else
    cmp dx, CF_ROOT_SOURCE_LBA
%endif
%ifdef CF_COMMAND_OVERLAYS
    jb .after_kernel
%else
    jb .unused_shell
%endif
    test byte [src_flags], SRC_AFTER_ROOT
    jz .invalid
    cmp ax, BOOT_SRC_LBA
%ifndef CF_COMMAND_OVERLAYS
    jmp short .bound
.unused_shell:
    test byte [src_flags], SRC_SHELL_FREE
    jz .invalid
    cmp dx, CF_SHELL_LBA
    jb .invalid
    cmp ax, CF_SHELL_END
%endif
%endif
.bound:
    ja .invalid
    clc
    ret
.tail:
    test byte [src_flags], SRC_TAIL
    jz .invalid
%ifdef CF_ROOT
    cmp word [cf_limit], CF_SPOOL_SECTORS
    jb .invalid
    cmp ax, [cf_limit]
    ja .invalid
%ifdef CF_RAW_INSTALL
    cmp ax, CF_SPOOL_MAX_SECTORS
    ja .invalid
%endif
    cmp word [cf_limit], CF_SPOOL_WIDE_SECTORS
    jae .wide
    cmp dx, CF_SPOOL_LBA+SPOOL_GROUPS*SPOOL_GROUP_SECTORS
    jmp short .floor
.wide:
    cmp dx, CF_SPOOL_LBA+SPOOL_WIDE_GROUPS*SPOOL_GROUP_SECTORS
.floor:
    jb .invalid
    ret
%else
    cmp dx, CF_SPOOL_LBA+SPOOL_GROUPS*SPOOL_GROUP_SECTORS
    jb .invalid
    cmp ax, SRCFS_DISK_SECTORS
    jmp short .bound
%endif
%ifdef CF_COMMAND_OVERLAYS
.after_kernel:
    test byte [src_flags], SRC_BOOT_FREE
    jz .invalid
    cmp dx, [src_boot_first]
    jb .invalid
    cmp ax, CF_BOOT_LBA+1+CF_BOOT_MAX
    jmp short .bound
%endif
%ifndef CF_ROOT
.dos:
    cmp dx, [src_first]
    jb .invalid
    cmp ax, [src_dos_end]
    jmp short .bound
%endif
.invalid:
    stc
    ret

; Advance DX:DI by the 16-bit byte position in SI. Return sector:offset in DX:SI.
src_advance:
    mov ax, si
    shr ax, 9
    add dx, ax
    jc .bad
    and si, 511
    add si, di
    test si, 512
    jz .ready
    and si, 511
    inc dx
    jz .bad
.ready:
    clc
    ret
.bad:
    stc
    ret

; Resolve a packed source descriptor without disturbing its user buffer.
src_vfs_position:
%ifndef CF_COMMAND_OVERLAYS
    test byte [src_flags], SRC_PACKED
    jz .bad
%endif
    push es
    push di
    push cx
    push si
    mov si, dx
    and si, ~SRC_RECORD_HANDLE
    cmp si, [src_count]
    jae .discard
    call src_record_address
    jc .discard
    cmp byte [es:si], FS_SOURCE
%ifdef CF_COMMAND_OVERLAYS
    je .file
    cmp byte [es:si], FS_EXECUTABLE
%endif
    jne .discard
%ifdef CF_COMMAND_OVERLAYS
.file:
%endif
    call src_extent_fields
    jc .discard
    mov ax, cx
    pop si
    pop cx
    sub ax, si
    jc .unwind
    cmp ax, cx
    jb .unwind
    call src_advance
    pop di
    pop es
    ret
.discard:
    pop si
    pop cx
.unwind:
    pop di
    pop es
.bad:
    stc
    ret

; SI is a checked record number. Return ES:SI at the cached record.
src_record_address:
%ifdef CF_SRC_CACHE
    cmp si, [src_index_limit]
    jb src_cached_record
%endif
src_single_record:
    mov ax, STORE_SEG
    mov es, ax
    pusha
    mov dx, si
    shr dx, 3
    add dx, SRCFS_LBA+1
    cmp dx, [src_cache_lba]
    je .loaded
    push dx
    mov word [src_cache_lba], 0
    mov di, SRC_CACHE_STORE
    mov cx, 1
    mov al, 0x20
    call src_transfer
    pop dx
    jc .done
    mov [src_cache_lba], dx
.loaded:
    clc
.done:
    popa
    jc .error
    and si, 7
    shl si, 6
    add si, SRC_CACHE_STORE
.error:
    ret

%ifdef CF_SRC_CACHE
; Each validity bit covers one sector containing eight source records.
src_cached_record:
    pusha
    push word SRC_CACHE_SEG
    pop es
    mov dx, si
    shr dx, 3
    mov bx, dx
    shr bx, 3
    mov cl, dl
    and cl, 7
    mov ax, 0x0120              ; Mask base in AH, ATA read command in AL.
    shl ah, cl
    test [src_index_map+bx], ah
    jnz .ready
    push bx
    push ax
    mov di, dx
    shl di, 9
    add dx, SRCFS_LBA+1
    mov cx, 1
    call src_transfer
    pop ax
    pop bx
    jc .failed
    or [src_index_map+bx], ah
.ready:
    popa
    shl si, 6                   ; A cached ordinal is below 1024, clearing CF.
    ret
.failed:
    popa
    jmp src_single_record
%endif

%ifdef CF_READ_ONLY_CACHE
; Read through the disk cache one source sector at a time.
src_transfer:
    cmp cx, 1
    jne ata_transfer
    call cf_ro_get
    jc .disk_read
    add di, 512
    clc
    ret
.disk_read:
    push dx
    call ata_transfer
    pop dx
    jc .done
    sub di, 512
    call cf_ro_put
    add di, 512
    clc
.done:
    ret
%elifdef CF_ROOT
src_transfer equ ata_transfer
%else
; Read the source sectors from the marked disk or DOS memory.
src_transfer:
    cmp byte [src_from_dos], 0
    je ata_transfer
    pusha
    mov si, dx
    sub si, SRCFS_LBA
    mov ax, DOS_TREE_SEG
    mov dx, [dos_tree_length]
    cmp si, DOS_TREE_BANK_SECTORS
    jb .bank
    sub si, DOS_TREE_BANK_SECTORS
    cmp si, DOS_TREE_BANK_SECTORS
    jae .bad
    mov ax, DOS_TREE2_SEG
    mov dx, [dos_tree2_length]
.bank:
    shl si, 9
    mov bx, cx
    shl bx, 9
    add bx, si
    jc .bad
    cmp bx, dx
    ja .bad
    push ds
    mov ds, ax
    shl cx, 8
    rep movsw
    pop ds
    popa
    clc
    ret
.bad:
    popa
    stc
    ret
%endif

%ifdef CF_SRC_CACHE
src_index_limit dw 0
%endif
src_magic db "286BSD-SRCFS-v",0
src_magic_end:

%macro srcfs_bss 0
%ifdef CF_SRC_CACHE
src_index_map resb SRCFS_CACHED_RECORDS/64
%endif
src_count resw 1
src_mount_state_end:
src_first resw 1
%ifdef CF_ROOT
src_extra_first resw 1
%ifdef CF_COMMAND_OVERLAYS
src_boot_first resw 1
%endif
%endif
src_cache_lba resw 1
src_flags resb 1
%ifndef CF_ROOT
src_dos_end resw 1
src_from_dos resb 1
%endif
%ifdef CF_COMMAND_OVERLAYS
src_generation resw 1
%endif
%endmacro
