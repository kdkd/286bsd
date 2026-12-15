; Keep the disk template clear of the kernel, console swap, and snapshots.
%if CF_SHELL_LBA < CF_BOOT_LBA+1+CF_BOOT_MAX || CF_SHELL_END > SAVE_LBA_A
    %error The CF shell template overlaps the kernel or snapshots
%endif
%ifdef CF_VT_SWAP
%if CF_SHELL_LBA < CF_VT_SWAP_LBA+(TTY_COUNT-1)*CF_VT_SWAP_SECTORS
    %error The CF shell template overlaps console swap
%endif
%endif
%if CF_SHELL_LBA+1+shell_image_sectors > CF_SHELL_END || shell_image_sectors*512 > USER_BYTES
    %error The CF shell template does not fit
%endif

; ES is the cleared shell arena, BX the process slot and DX its entry point.
cf_shell_restore:
%ifdef REBUILT_NET_STORE
    cmp byte [net_store_ready], 0
    je .recovery
%endif
    call cf_shell_load
    jnc .done
.recovery:
    call clear_process_memory
    mov si, cf_recovery_shell
    mov cx, cf_recovery_end-cf_recovery_shell
    rep movsb
    xor dx, dx
.done:
    ret

%macro cf_boot_read 0
%ifdef CF_RAW_INSTALL
    call cf_boot_read_slot
%else
    mov al, 0x20
    call ata_transfer
%endif
%endmacro

; Load the template into ES:0. Preserve registers and report I/O or checksum
; failure so callers restoring an existing session can keep its saved state.
cf_shell_load:
    pusha
    mov dx, CF_SHELL_LBA
    mov cx, 1
    xor di, di
    cf_boot_read
    jc .failed
    xor di, di
    call cf_shell_check_header
    jc .failed
    mov dx, CF_SHELL_LBA+1
    mov cx, shell_image_sectors
    mov bx, shell_image_checksum
    call cf_read_checked
    jc .failed
    popa
    ret
.failed:
    popa
    stc
    ret

; Read CX sectors from DX into ES:DI and verify the BX checksum.
; SI returns the start of the verified data and CX its byte count.
cf_read_checked:
    push bx
    push di
    push cx
    cf_boot_read
    pop cx
    pop si
    pop bx
    jc .done
    shl cx, 9
    call disk_checksum_at
    cmp ax, bx
    je .done
    stc
.done:
    ret

%ifdef CF_RAW_INSTALL
%if CF_SLOT_OFFSET & 255
    %error CF boot slots must begin at a multiple of 256 sectors
%endif
cf_boot_read_slot:
    add dh, [cs:cf_boot_offset_high]
    mov al, 0x20
    jmp ata_transfer
%endif

; ES:DI points at the template header. Leave DI at the start of the sector.
cf_shell_check_header:
    push di
    mov si, cf_shell_magic
    mov cx, cf_shell_magic_end-cf_shell_magic
    repe cmpsb
    pop di
    jne .bad
    cmp word [es:di+16], shell_image_bytes
    jne .bad
    cmp word [es:di+18], shell_image_checksum
    jne .bad
    ret
.bad:
    stc
    ret

cf_shell_magic db "286BSD-SHELL-v1",0
cf_shell_magic_end:

%ifdef CF_COMMAND_OVERLAYS
%if shell_overlay_base != shell_image_sectors*512 || shell_overlay_end > USER_BYTES
    %error Invalid shell overlay window
%endif
%if shell_language_overlay_lba != CF_SHELL_LANGUAGE_LBA
    %error Invalid shell language extent
%endif
%if shell_language_overlay_lba+shell_language_overlay_sectors > CF_SHELL_AS_LBA
    %error Invalid shell language extent
%endif
%if shell_build_overlay_lba != CF_SHELL_BUILD_LBA
    %error Invalid make overlay extent
%endif
%if shell_build_overlay_lba+shell_build_overlay_sectors > CF_SHELL_BUILD_END
    %error Invalid make overlay extent
%endif
%if shell_assembler_overlay_lba != CF_SHELL_AS_LBA
    %error Invalid assembler overlay extent
%endif
%if shell_assembler_overlay_lba+shell_assembler_overlay_sectors > SRCFS_LBA
    %error Invalid assembler overlay extent
%endif
%ifdef CF_AS_STORAGE
%if shell_as_storage_overlay_lba != CF_AS_STORAGE_LBA
    %error Invalid assembler storage overlay extent
%endif
%if shell_as_storage_overlay_lba+shell_as_storage_overlay_sectors > CF_SHELL_FILTER_LBA
    %error Invalid assembler storage overlay extent
%endif
%if shell_pipeline_overlay_lba != CF_SHELL_PIPELINE_LBA
    %error Invalid pipeline overlay extent
%endif
%if shell_pipeline_overlay_lba+shell_pipeline_overlay_sectors > CF_AS_STORAGE_LBA
    %error Invalid pipeline overlay extent
%endif
%endif
%if shell_filter_overlay_lba != CF_SHELL_FILTER_LBA
    %error Invalid filter overlay extent
%endif
%if shell_filter_overlay_lba+shell_filter_overlay_sectors > CF_SHELL_PAGER_LBA
    %error Invalid filter overlay extent
%endif
%if shell_pager_overlay_lba != CF_SHELL_PAGER_LBA
    %error Invalid pager overlay extent
%endif
%if shell_pager_overlay_lba+shell_pager_overlay_sectors > CF_SHELL_PAGER_END
    %error Invalid pager overlay extent
%endif
%if shell_files_overlay_lba != CF_SHELL_FILES_LBA
    %error Invalid file command overlay extent
%endif
%if shell_files_overlay_lba+shell_files_overlay_sectors > CF_SHELL_BUILD_LBA
    %error Invalid file command overlay extent
%endif
%ifdef CF_VT_SWAP
%if shell_build_overlay_lba < CF_VT_SWAP_LBA+(TTY_COUNT-1)*CF_VT_SWAP_SECTORS
    %error The make overlay overlaps console swap
%endif
%endif
%if shell_cc_library_overlay_lba != CF_SHELL_CC_LIBRARY_LBA
    %error Invalid compiler library overlay extent
%endif
%if shell_cc_library_overlay_lba < CF_SHELL_LBA+1+shell_image_sectors
    %error Invalid compiler library overlay extent
%endif
%if shell_cc_library_overlay_lba+shell_cc_library_overlay_sectors > CF_SHELL_END
    %error Invalid compiler library overlay extent
%endif
%ifdef CF_VT_SWAP
%if shell_cc_library_overlay_lba < CF_VT_SWAP_LBA+(TTY_COUNT-1)*CF_VT_SWAP_SECTORS
    %error The compiler library overlay overlaps console swap
%endif
%endif
%ifdef NO_NIC
%if shell_editor_overlay_lba != CF_SHELL_AT_EDIT_LBA
    %error Invalid workstation editor overlay extent
%endif
%if shell_editor_overlay_lba+shell_editor_overlay_sectors > CF_SHELL_PIPELINE_LBA
    %error Invalid workstation editor overlay extent
%endif
%else
%if shell_editor_overlay_lba != CF_SHELL_NET_EDIT_LBA
    %error Invalid server editor overlay extent
%endif
%if shell_editor_overlay_lba < CF_BOOT_LBA+1+CF_BOOT_MAX
    %error Invalid server editor overlay extent
%endif
%if shell_editor_overlay_lba+shell_editor_overlay_sectors > CF_SHELL_EXTRA_LBA
    %error Invalid server editor overlay extent
%endif
%endif
%ifdef CF_VT_SWAP
%if shell_editor_overlay_lba < CF_VT_SWAP_LBA+(TTY_COUNT-1)*CF_VT_SWAP_SECTORS
    %error The editor overlay overlaps console swap
%endif
%endif

proc_shell_overlay:
    cmp bx, 2*TTY_COUNT
    jae syscall.invalid
    mov si, [bp+F_BX]
    cmp si, shell_overlay_count
    jae syscall.invalid
    mov es, [user_alias+bx]
    call cf_shell_overlay_load
    jc syscall.invalid
    jmp vfs_empty

; ES is the shell arena and SI is the overlay table index.
cf_shell_overlay_load:
    pusha
%ifdef CF_OVERLAY_CACHE
    mov bp, si
%endif
    imul si, si, 6
    mov di, shell_overlay_base
%ifdef REBUILT_NET_ADMIN
    cmp si, shell_overlay_admin-shell_overlay_table
    je .admin
%endif
    cmp si, CF_CC_LIBRARY_OVERLAY*6
    jne .separate
    mov di, CF_CC_LIBRARY_ADDR
.separate:
%ifdef CF_AS_STORAGE
    cmp si, CF_AS_STORAGE_OVERLAY*6
    jne .read
    mov di, CF_AS_STORAGE_ADDR
%endif
.read:
    mov dx, [shell_overlay_table+si]
    mov cx, [shell_overlay_table+si+2]
    mov bx, [shell_overlay_table+si+4]
%ifdef CF_OVERLAY_CACHE
    call cf_read_overlay_cached
%else
    call cf_read_checked
%endif
.checked:
    jc .bad
    popa
    ret
.bad:
    popa
    stc
    ret
%ifdef REBUILT_NET_ADMIN
.admin:
    push di
    mov si, net_admin_path
    mov cx, shell_admin_overlay_sectors*512
    call net_file_cluster
    jc .admin_done
    call net_file_read
.admin_done:
    pop si
    jc .bad
    mov cx, shell_admin_overlay_sectors*512
    mov bx, net_admin_checksum
    call disk_checksum_at
    cmp ax, bx
    jne .bad
    jmp .checked

net_admin_path db FAT_MOUNT_PATH,"/286NET.OVL",0
%endif

%ifdef CF_OVERLAY_CACHE
; A cached overlay must fit entirely within one physical 64 KiB bank.
cf_read_overlay_cached:
    cmp byte [overlay_cache_ready], 0
    je cf_read_checked
    ; BP addresses the cache-valid bytes in the kernel stack segment.
    cmp byte [OVERLAY_CACHE_VALID_OFFSET+bp], 0
    jne .hit
    call cf_read_checked
    jc .done
    call .map
    push ds
    push es
    pop ds
    push es
    push word OVERLAY_CACHE_SEG
    pop es
    mov di, ax
    shr cx, 1
    rep movsw
    pop es
    pop ds
    inc byte [OVERLAY_CACHE_VALID_OFFSET+bp]
    clc
    ret
.hit:
    call .map
    mov si, ax
    push ds
    push word OVERLAY_CACHE_SEG
    pop ds
    shl cx, 8
    rep movsw
    pop ds
    clc
.done:
    ret
.map:
%ifdef CF_PACKED_OVERLAY_CACHE
    mov ah, [ds:overlay_cache_sectors+bp]
    shl ah, 1                  ; Carry selects the bank, AH holds the offset in 256-byte units.
    mov al, OVERLAY_CACHE_BANK
    adc al, 0
    mov [GDT_DS:gdt+OVERLAY_CACHE_SEG+4], al
    xor al, al
%else
    mov ax, bp
    shr ax, 2
    add al, OVERLAY_CACHE_BANK
    mov [GDT_DS:gdt+OVERLAY_CACHE_SEG+4], al
    mov ax, bp
    shl ax, 14
%endif
    ret
%endif

shell_overlay_table:
    dw shell_cc_overlay_lba, shell_cc_overlay_sectors, shell_cc_overlay_checksum
    dw shell_editor_overlay_lba, shell_editor_overlay_sectors, shell_editor_overlay_checksum
    dw shell_filter_overlay_lba, shell_filter_overlay_sectors, shell_filter_overlay_checksum
shell_overlay_admin:
    dw shell_admin_overlay_lba, shell_admin_overlay_sectors, shell_admin_overlay_checksum
    dw shell_assembler_overlay_lba, shell_assembler_overlay_sectors, shell_assembler_overlay_checksum
    dw shell_language_overlay_lba, shell_language_overlay_sectors, shell_language_overlay_checksum
    dw shell_cc_library_overlay_lba, shell_cc_library_overlay_sectors, shell_cc_library_overlay_checksum
    dw shell_build_overlay_lba, shell_build_overlay_sectors, shell_build_overlay_checksum
    dw shell_pager_overlay_lba, shell_pager_overlay_sectors, shell_pager_overlay_checksum
    dw shell_files_overlay_lba, shell_files_overlay_sectors, shell_files_overlay_checksum
%ifdef CF_AS_STORAGE
    dw shell_as_storage_overlay_lba, shell_as_storage_overlay_sectors, shell_as_storage_overlay_checksum
    dw shell_pipeline_overlay_lba, shell_pipeline_overlay_sectors, shell_pipeline_overlay_checksum
%endif
shell_overlay_table_end:
shell_overlay_count equ (shell_overlay_table_end-shell_overlay_table)/6
%ifdef REBUILT_NET_STORE
%ifdef REBUILT_SHELL
%if shell_editor_overlay_lba+shell_editor_overlay_sectors > CF_NET_RUNTIME_LBA
    %error The rebuilt server runtime overlaps the editor overlay
%endif
    ; The disk installer reads this record immediately after the overlays.
    dw CF_NET_RUNTIME_LBA, net_runtime_bytes, net_runtime_checksum
%endif
%endif
%ifdef CF_OVERLAY_CACHE
%ifdef CF_PACKED_OVERLAY_CACHE
%if shell_cc_library_overlay_sectors > OVERLAY_CACHE_BUILD-OVERLAY_CACHE_LIBRARY
    %error Compiler library overlay exceeds its packed cache slot
%endif
overlay_cache_sectors:
    db 0,OVERLAY_CACHE_EDITOR,32,64,OVERLAY_CACHE_ASSEMBLER,96
    db OVERLAY_CACHE_LIBRARY,OVERLAY_CACHE_BUILD,OVERLAY_CACHE_PAGER,OVERLAY_CACHE_FILES
%ifdef CF_AS_STORAGE
    db OVERLAY_CACHE_AS_STORAGE
    db OVERLAY_CACHE_PIPELINE
%endif
%if $-overlay_cache_sectors != shell_overlay_count
    %error Shell overlay cache offsets must match the overlay table
%endif
%endif
%if shell_overlay_count > 12 || shell_overlay_end-shell_overlay_base > 16384
    %error Shell overlays exceed the extended RAM cache
%endif
%if shell_cc_library_overlay_sectors > 32
    %error Compiler library overlay exceeds its cache slot
%endif
%ifdef CF_AS_STORAGE
%if shell_as_storage_overlay_sectors > 32
    %error Assembler storage overlay exceeds its cache slot
%endif
%endif
%endif
%endif

; Relocatable ring 3 image. Only ttyv0 can halt or reboot the machine.
cf_recovery_shell:
    mov bx, cf_recovery_end-cf_recovery_message
    mov dx, cf_recovery_message-cf_recovery_shell
    mov ax, SYS_WRITE
    int SYSCALL
.read:
    mov ax, SYS_READ
    int SYSCALL
    or al, 0x20
    xor bx, bx
    cmp al, 'r'
    je .reboot
    inc bx
    cmp al, 'h'
    jne .yield
.reboot:
    mov ax, SYS_REBOOT
    int SYSCALL
.yield:
    mov ax, SYS_YIELD
    int SYSCALL
    jmp .read
cf_recovery_message db "CF shell unavailable. ttyv0: R reboot, H halt.",13,10
cf_recovery_end:
