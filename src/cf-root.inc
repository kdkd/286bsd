; A primary ATA master can host DOS and a separate 286BSD volume.
; Read the MBR and require a marked, inactive type 0xda primary partition.
%if (CF_VOLUME_SECTORS | CF_SPOOL_MIN_SECTORS | CF_SPOOL_SECTORS) & 255
    %error CF partition thresholds must be multiples of 256 sectors
%endif
%if (CF_SPOOL_SOURCE_SECTORS | CF_SPOOL_SPLIT_SECTORS | CF_SPOOL_WIDE_SECTORS | CF_SPOOL_MAX_SECTORS) & 255
    %error CF partition thresholds must be multiples of 256 sectors
%endif
%if (CF_SPOOL_LEGACY_SOURCE_SECTORS | CF_SPOOL_PRIOR_MAX_SECTORS) & 255
    %error CF partition thresholds must be multiples of 256 sectors
%endif
cf_root_mounted db "rootfs: "
cf_root_prefix_end:
%ifdef CF_RAW_INSTALL
    db "CF slot "
cf_root_slot db "?"
%elifdef CF_RECLAIM_ROOT_PROBE
    db "CF"
%else
    db "CF partition"
%endif
%ifdef CF_RECLAIM_ROOT_PROBE
cf_root_read_only db " (ro)",13,10,0
%else
cf_root_read_only db ", read-only files loaded on demand",13,10,0
%endif
cf_root_read_only_bytes equ $-cf_root_read_only

cf_root_boot:
    mov dx, ATA_ALT
    mov al, 2
    out dx, al                 ; PIO with device interrupts disabled
    xor dx, dx
    mov cx, 1
    mov di, swap_sector
    mov al, 0x20
    call ata_raw
    jc .missing
%ifdef CF_COMMAND_OVERLAYS
    mov byte [ata_readable], 1
%endif
    cmp word [swap_sector+510], 0xaa55
    jne .missing
%ifdef CF_DOS_IMAGE
    cmp byte [dos_image_selected], 0
    jne .file
%endif
    mov si, swap_sector+446
    mov cx, 4
    xor di, di
.next:
    cmp byte [si+4], 0xda
    jne .advance
    test di, di
    jnz .missing
    mov di, si
.advance:
    add si, 16
    loop .next
    test di, di
%ifdef CF_DOS_IMAGE
    jz .file
%else
    jz .missing
%endif
    cmp byte [di], 0
    jne .missing
    xor cx, cx
%ifdef CF_RAW_INSTALL
    cmp word [0], CF_BOOT_PSP_MAGIC
    jne .ordinary
    cmp word [di+12], CF_SLOT_VOLUME
    jne .ordinary
    cmp word [di+14], 0
    jne .ordinary
    mov ch, CF_SLOT_VOLUME/256
    mov byte [cf_root_slot], "A"
    cmp word [4], CF_SLOT_OFFSET
    jne .size_ok
    mov byte [cf_boot_offset_high], CF_SLOT_OFFSET/256
    mov byte [cf_root_slot], "B"
    jmp short .size_ok
.ordinary:
%endif
%ifdef CF_COMMAND_OVERLAYS
    mov ch, CF_SPOOL_MAX_SECTORS/256
%else
    mov ch, CF_SPOOL_WIDE_SECTORS/256
%endif
    cmp word [di+14], 0
    jne .size_ok
%ifdef CF_RECLAIM_ROOT_PROBE
    ; The spool and source mounts select their layouts from this limit.
    ; Bound I/O by the actual partition instead of a legacy image size.
    mov al, [di+13]
    cmp al, ch
    jae .size_ok
    cmp al, CF_VOLUME_SECTORS/256
    jb .missing
    mov ch, al
%else
    mov al, [di+13]
    cmp al, ch
    jae .size_ok
%ifdef CF_COMMAND_OVERLAYS
    mov ch, CF_SPOOL_PRIOR_MAX_SECTORS/256
    cmp al, ch
    jae .size_ok
    mov ch, CF_SPOOL_WIDE_SECTORS/256
    cmp al, ch
    jae .size_ok
    mov ch, CF_SPOOL_SPLIT_SECTORS/256
    cmp al, ch
    jae .size_ok
%endif
    mov ch, CF_SPOOL_SOURCE_SECTORS/256
    cmp al, ch
    jae .size_ok
    mov ch, CF_SPOOL_LEGACY_SOURCE_SECTORS/256
    cmp al, ch
    jae .size_ok
    mov ch, CF_SPOOL_SECTORS/256
    cmp al, ch
    jae .size_ok
    mov ch, CF_SPOOL_MIN_SECTORS/256
    cmp al, ch
    jae .size_ok
    mov ch, CF_VOLUME_SECTORS/256
    cmp al, ch
    jb .missing
%endif
.size_ok:
    mov [cf_limit], cx
    mov ax, [di+8]
    mov dx, [di+10]
    mov bx, ax
    or bx, dx
    jz .missing
    dec cx
    add ax, cx
    adc dx, 0
    jc .missing
    cmp dx, 0x1000
    jae .missing
    call cf_partition_disjoint
    jc .missing
    mov ax, [di+8]
    mov [cf_volume], ax
    mov ax, [di+10]
    mov [cf_volume+2], ax
.verify:
    call media_verify_disk
    jc .unmarked
    call swap_verify_disk
    jc .root
    mov byte [swap_enabled], 1
.root:
    mov dx, CF_ROOT_LBA
    mov cx, 1
    mov di, swap_sector
    mov al, 0x20
    call ata_transfer
    jc .bad_root
    mov si, cf_root_signature
    mov di, swap_sector
    mov cx, cf_root_signature_end-cf_root_signature
    repe cmpsb
    jne .bad_root
    mov byte [cf_root_ready], 1
    mov si, cf_root_mounted
%ifdef CF_DOS_IMAGE
    cmp byte [cf_file_backed], 0
    je .mounted
    call dos_image_log_build
    mov si, dos_image_report
.mounted:
%ifdef CF_RECLAIM_ROOT_PROBE
cf_root_boot_return equ $
%endif
%endif
    ret
.bad_root:
%ifdef CF_DOS_IMAGE
    cmp byte [cf_file_backed], 0
    jne .unmarked
%endif
    jmp .missing
.unmarked:
%ifdef CF_DOS_IMAGE
    mov byte [cf_file_backed], 0
%endif
%ifdef CF_COMMAND_OVERLAYS
    mov byte [swap_enabled], 0
%endif
    mov word [cf_volume], 0
    mov word [cf_volume+2], 0
.missing:
    mov si, cf_root_missing
    ret
%ifdef CF_DOS_IMAGE
.file:
    cmp word [0], 0x20cd
    jne .missing
    call cf_file_mount
    jc .missing
    jmp .verify
%endif
%ifdef CF_RECLAIM_ROOT_PROBE
cf_root_boot_end:
%endif

%ifdef CF_COMMAND_OVERLAYS
; Expose the library to ring 3 only after the complete root file verifies.
cf_library_load:
    cmp byte [cf_root_ready], 0
    je .bad
    push es
    push word STACK_SEG
    pop es
    mov di, WORKER_LIBRARY_OFFSET
    mov ax, cf_library_backend
    mov dx, cf_library_offset
    mov cx, WORKER_LIBRARY_BYTES
    xor si, si
    call vfs_read_all
    jc .restore
    mov si, WORKER_LIBRARY_OFFSET
    mov cx, WORKER_LIBRARY_BYTES
    call disk_checksum_at
    cmp ax, cf_library_checksum
    jne .restore
    pop es
    mov ax, [GDT_DS:gdt+STACK_SEG+2]
    mov dl, [GDT_DS:gdt+STACK_SEG+4]
    add ax, WORKER_LIBRARY_OFFSET
    adc dl, 0
    mov [GDT_DS:gdt+LIBRARY_CODE+2], ax
    mov [GDT_DS:gdt+LIBRARY_CODE+4], dl
    or byte [GDT_DS:gdt+LIBRARY_CODE+5], 0x80
    ret
.restore:
    pop es
.bad:
    mov si, cf_library_unavailable
    jmp boot_log

cf_library_unavailable db "native library unreadable or damaged",13,10,0
%ifdef CF_DOS_IMAGE
%include "cf-file.inc"
%endif
%include "ata-identify.inc"
%endif

; DI selects the partition entry in swap_sector and DX:AX is its last LBA.
cf_partition_disjoint:
    push bp
    mov si, swap_sector+446
    mov cx, 4
.check:
    cmp si, di
    je .next
    cmp byte [si+4], 0
    je .next
    mov bx, [si+8]
    mov bp, [si+10]
    cmp bp, dx
    ja .next
    jb .end
    cmp bx, ax
    ja .next
.end:
    add bx, [si+12]
    adc bp, [si+14]
    jc .bad
    cmp bp, [di+10]
    ja .bad
    jb .next
    cmp bx, [di+8]
    ja .bad
.next:
    add si, 16
    loop .check
    pop bp
    clc
    ret
.bad:
    pop bp
    stc
    ret

%if CF_ROOT_LBA < SAVE_HOME_LBA_B+SAVE_HOME_SECTORS || CF_ROOT_LBA+cf_root_sectors > 1024
    %error CF root data overlaps another volume region
%endif
%if cf_root_extra_sectors > 2*CF_ROOT_BANK_SECTORS || CF_SPOOL_LBA-cf_root_extra_sectors <= SRCFS_LBA
    %error Extra CF root data overlaps another volume region
%endif
cf_root_missing db "rootfs: matching CF root data unavailable",13,10,0
