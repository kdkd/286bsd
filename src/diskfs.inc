; Snapshots of the shared and private RAM filesystems on the marked disk.
; Each slot is written data-first and committed with a checksummed header.
%define SAVE_LBA_A 768
%define SAVE_LBA_B 784
%assign SAVE_SECTORS ((SHARED_SIZE+511)/512)
%assign SAVE_LEGACY_SIZE (6*FILE_SIZE)
%define SAVE_HOME_LBA_A 800
%define SAVE_HOME_LBA_B 840
%assign SAVE_HOME_SIZE (HOME_ACCOUNTS*HOME_SIZE)
%assign SAVE_HOME_SECTORS ((SAVE_HOME_SIZE+511)/512)
%assign SAVE_HOME_OFFSET (SAVE_SECTORS*512)
%define SAVE_HOME_TAG 0x4d48
%define SAVE_INTERVAL 30
disk_stage_kib equ (SAVE_SECTORS+SAVE_HOME_SECTORS+1)/2
%if SAVE_LBA_A+SAVE_SECTORS >= SAVE_LBA_B
    %error Shared filesystem snapshot does not fit its slot
%endif
%if SAVE_LBA_B+SAVE_SECTORS >= SAVE_HOME_LBA_A
    %error Home filesystem snapshot overlaps another disk region
%endif
%if SAVE_HOME_LBA_A+SAVE_HOME_SECTORS > SAVE_HOME_LBA_B
    %error Home filesystem snapshot overlaps another disk region
%endif
%if SAVE_HOME_LBA_B+SAVE_HOME_SECTORS > 1024
    %error Home filesystem snapshot overlaps another disk region
%endif

%ifdef CF_ROOT
%if CF_BOOT_SNAPSHOT_SEG+(SAVE_SECTORS+SAVE_HOME_SECTORS)*32 > CF_BOOT_COM_SEGMENT
    %error Snapshot staging overlaps the standalone CF kernel
%endif
%if CF_BOOT_LBA <= (PROC_COUNT-TTY_COUNT)*SWAP_SECTORS || CF_BOOT_LBA+1+CF_BOOT_MAX > SAVE_LBA_A
    %error The CF boot image overlaps swap or snapshots
%endif
%ifdef CF_VT_SWAP
%if CF_VT_SWAP_LBA < CF_BOOT_LBA+1+CF_BOOT_MAX
    %error Virtual-console swap overlaps the CF boot image or snapshots
%endif
%if CF_VT_SWAP_LBA+(TTY_COUNT-1)*CF_VT_SWAP_SECTORS > SAVE_LBA_A
    %error Virtual-console swap overlaps the CF boot image or snapshots
%endif
%endif
; In real mode, use the assembler's staging bank if extended memory
; covers it. Otherwise place just the snapshot buffer after the live arenas,
; or below the kernel if the standalone loader reserved that space.
disk_stage_init:
%ifdef CF_COMMAND_OVERLAYS
    cmp word [boot_reclaimed], 0
    je .ordinary
    mov ax, DOS_RECLAIM_SEG+PROCESS_LOW_PARAS
    mov dx, ax
    add dx, (SAVE_SECTORS+SAVE_HOME_SECTORS)*32
    mov cx, cs
    cmp dx, cx
    jbe .buffer
.ordinary:
%endif
    mov ax, ss
    add ax, (STACK_REGION+15)/16
    cmp word [boot_high], 0
    jne .high
%if NETBUF_BYTES
    add ax, (NETBUF_BYTES+15)/16
%endif
    jmp .room
.high:
    cmp word [boot_extended], BOOT_ASM_RAM_KIB
    jae .ready
.room:
    mov dx, ax
    add dx, (SAVE_SECTORS+SAVE_HOME_SECTORS)*32
    jc .low
    cmp dx, [2]
    jbe .buffer
.low:
    cmp word [0], CF_BOOT_PSP_MAGIC
    jne .done
    mov ax, CF_BOOT_SNAPSHOT_SEG
.buffer:
    mov di, gdt+BUILD_SRC
    call stage_base
.ready:
    mov byte [disk_stage_ready], 1
.done:
    ret

disk_boot:
    mov ax, [cf_volume]
    or ax, [cf_volume+2]
    jz .done
    call disk_try_mount
    mov si, disk_boot_unavailable
    jc .log
    mov si, disk_boot_mounted
.log:
    call boot_log
.done:
    ret

; The timer calls this once per second, before polling network frames.
; Failed writes leave dirty data and the previous commit intact for retry.
disk_tick:
    cmp byte [disk_mounted], 0
    je .done
    dec byte [disk_countdown]
    jnz .done
    mov byte [disk_countdown], SAVE_INTERVAL
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [disk_log_dirty], 0
    jne .sync
%endif
    cmp byte [disk_dirty], 0
    je .done
.sync:
    call disk_sync
.done:
    ret
%endif

%ifdef CF_COMMAND_OVERLAYS
proc_disk_partitions:
    mov cx, 512
    call vfs_user_span
    jc syscall.invalid
    xor bx, bx
    xor cx, cx
    call ata_primary_read
    sbb ax, ax
    jmp sys_return
%endif

proc_diskctl:
    mov ax, [bp+F_BX]
    test ax, ax
    jz .status
    cmp ax, 2
    je .sync
%ifdef CF_ROOT
    cmp ax, 4
    je .mounts
    cmp ax, 5
    je proc_spool_usage
%endif
%ifdef CF_COMMAND_OVERLAYS
    cmp ax, 6
    je proc_cf_cache
    cmp ax, DISKCTL_SPOOL_COUNTS
    je proc_spool_usage
    cmp ax, DISKCTL_FAT_GEOMETRY
    je proc_fat_geometry
    cmp ax, DISKCTL_FAT_FREE
    je proc_fat_free
    cmp ax, DISKCTL_ROOT_BLOCKS
    je .root_blocks
    cmp ax, DISKCTL_ATA_STATS
    je .ata_stats
    cmp ax, DISKCTL_PARTITIONS
    je proc_disk_partitions
%ifdef CF_RAW_INSTALL
    cmp ax, DISKCTL_BOOT_SLOT
    je proc_cf_boot_slot
%endif
%endif
%ifdef CF_VGA_CACHE
    mov cx, 2
    cmp ax, DISKCTL_VGA_256
    je proc_vga_cache_toggle
    mov cx, ax
    sub cx, DISKCTL_VGA_ON
    cmp cx, 1
    jbe proc_vga_cache_toggle
%endif
%ifdef CF_MEMORY_CACHE
    mov cx, ax
    sub cx, DISKCTL_RAM_ON
    cmp cx, 1
    jbe proc_ram_cache_toggle
%endif
    cmp bx, 0
    jne syscall.invalid
    cmp ax, 1
    je .mount
    cmp ax, 3
    jne syscall.invalid
%ifdef CF_ROOT
    cmp byte [disk_mounted], 0
    je .status
%ifndef CF_COMMAND_OVERLAYS
    cmp byte [disk_dirty], 0
    je .unmount
%endif
    call disk_sync
    jc syscall.invalid
.unmount:
%endif
    mov byte [disk_mounted], 0
    jmp .status
.sync:
    cmp byte [disk_mounted], 0
    je syscall.invalid
    call disk_sync
    jc syscall.invalid
    jmp .status
.mount:
    cmp byte [disk_mounted], 0
    jne .status
    call disk_try_mount
    jc syscall.invalid
.status:
    call get_current_tty
    mov si, disk_unmounted_msg
    cmp byte [disk_mounted], 0
    je .report
    mov si, disk_mounted_msg
.report:
    call tty_puts
    mov ax, [disk_generation]
    call kdecimal
%ifdef CF_ROOT
    cmp byte [disk_write_error], 0
    je .ending
    mov si, disk_pending_msg
    call tty_puts
.ending:
%endif
    mov si, kernel_newline
    call tty_puts
    jmp vfs_empty
%ifdef CF_ROOT
%ifdef CF_COMMAND_OVERLAYS
.root_blocks:
    cmp byte [cf_root_ready], 0
    je syscall.invalid
    mov ax, cf_root_sectors+cf_root_extra_sectors
    jmp sys_return
.ata_stats:
    call get_current_tty
    mov si, ata_stats_prefix
    call tty_puts
    mov si, ata_sectors_read
    call kdecimal32
    mov si, ata_stats_read
    call tty_puts
    mov si, ata_sectors_written
    call kdecimal32
    mov si, ata_stats_written
    call tty_puts
    mov si, ata_errors
    call kdecimal32
    mov si, ata_stats_errors
    call tty_puts
    jmp vfs_empty
%endif
.mounts:
    call get_current_tty
    cmp byte [cf_root_ready], 0
    je .root_unavailable
    mov si, mount_root_cf
    call .read_only
    jmp .ram_mounts
.root_unavailable:
    mov si, mount_root_missing
    call tty_puts
.ram_mounts:
    mov si, mount_tmp
    call .ram
    mov si, mount_homes
    call .ram
    cmp byte [fat_mounted], 0
    je .mounted_result
    mov si, mount_fat
    call tty_puts
.mounted_result:
    cmp byte [spool_ready], 0
    je .return_mounts
    mov si, mount_spool
    call tty_puts
.return_mounts:
%ifdef CF_COMMAND_OVERLAYS
    cmp word [src_count], 0
    je .mounts_done
    mov si, mount_src
    call .read_only
.mounts_done:
%endif
    jmp vfs_empty
.read_only:
    call tty_puts
    mov si, mount_ro_suffix
    jmp tty_puts
.ram:
    call tty_puts
    mov si, mount_ram_end
    cmp byte [disk_mounted], 0
    je .suffix
    mov si, mount_snapshots
.suffix:
    jmp tty_puts
%ifdef CF_COMMAND_OVERLAYS
ata_stats_prefix db "wdc0: ",0
ata_stats_read db " sectors read, ",0
ata_stats_written db " sectors written, ",0
ata_stats_errors db " I/O errors",13,10,0
%endif
%endif

%ifdef CF_RAW_INSTALL
; CX selects a primary sector. A set sign bit writes the corresponding
; sector in the alternate area. DX points to 512 bytes of caller memory.
proc_cf_boot_slot:
    tty_slot_from si, bx
    test si, si
    jnz .bad
    cmp word [session_user], 1
    jne .bad
    cmp byte [cf_limit+1], CF_SLOT_VOLUME/256
    jne .bad
    cmp byte [cf_boot_offset_high], 0
    jne .bad
    mov cx, 512
    call vfs_user_span
    jc .bad
    mov dx, [bp+F_CX]
    and dx, 0x7fff
    cmp dx, CF_SHELL_BUILD_END
    jae .bad
    mov cx, 1
    mov al, 0x20
    test byte [bp+F_CX+1], 0x80
    jz .transfer
    cmp dx, CF_BOOT_LBA
    jb .bad
    add dh, CF_SLOT_OFFSET/256
    mov al, 0x30
.transfer:
    push ds
    push es
    pop ds
    mov si, di
    call ata_transfer
    pop ds
    jc .bad
    jmp vfs_empty
.bad:
    jmp syscall.invalid
%endif

proc_sync:
    cmp byte [disk_mounted], 0
    je .done
    call disk_sync
    jc syscall.invalid
.done:
    jmp vfs_empty

; Pulse the keyboard-controller reset line as in FreeBSD 2.2.8 cpu_reset().
; Save mounted files first and keep the running session if the reset fails.
proc_reboot:
    test bx, bx
    jnz syscall.invalid
    cmp word [bp+F_BX], 1
    ja syscall.invalid
%ifdef CF_COMMAND_OVERLAYS
    call vga_restore
%endif
    cmp byte [disk_mounted], 0
    je .ready
    call disk_sync
    jc syscall.invalid
.ready:
%ifdef CF_CONSOLE_BELL
    call console_bell_stop
%endif
%ifdef FLOPPY_STORE
    call fd_motor_off
%endif
    cmp word [bp+F_BX], 0
    je .reset
    mov si, halt_msg
    call kputs
    cli
.halted:
    hlt
    jmp .halted
.reset:
    call kbc_input_ready
    jc syscall.invalid
    mov si, reboot_msg
    call kputs
    mov al, 0xfe
    out 0x64, al
    mov cx, -1
.waiting:
    loop .waiting
    jmp syscall.invalid

reboot_msg db "Rebooting",13,10,0
halt_msg db "System halted",13,10,0

disk_try_mount:
%ifdef CF_ROOT
    cmp byte [disk_stage_ready], 0
    je disk_mount.error
%elifdef FLOPPY_STORE
    cmp byte [disk_stage_ready], 0
    je disk_mount.error
%else
    cmp word [boot_high], 0
    je disk_mount.error
    cmp word [boot_extended], BOOT_ASM_RAM_KIB
    jb disk_mount.error
%endif
    call media_verify_disk
    jc disk_mount.error
disk_mount:
    mov byte [save_valid], 0
%ifdef CF_ROOT
    mov byte [save_unreadable], 0
%endif
    mov dx, SAVE_LBA_A
    mov di, 0
    call disk_header_read
    jc .slot_b
    mov byte [save_valid], 1
.slot_b:
    mov dx, SAVE_LBA_B
    mov di, 2
    call disk_header_read
    jc .choose
    or byte [save_valid], 2
.choose:
    xor bx, bx
    cmp byte [save_valid], 0
    je .blank
    cmp byte [save_valid], 1
    je .load
    mov bx, 2
    cmp byte [save_valid], 2
    je .load
    mov ax, [save_generations+2]
    sub ax, [save_generations]
    jg .load
    xor bx, bx
.load:
    call disk_load_slot
    jnc .found
    cmp byte [save_valid], 3
    jne .error
    xor bx, 2
    call disk_load_slot
    jc .error
.found:
    mov [disk_slot], bx
    mov ax, [save_generations+bx]
    mov [disk_generation], ax
%ifdef CF_ROOT
    cmp word [save_has_homes+bx], 0
    je .mounted
    mov byte [disk_dirty], 0
%endif
    jmp .mounted
.blank:
%ifdef CF_ROOT
    cmp byte [save_unreadable], 0
    jne .error
%endif
    mov word [disk_slot], 2
    mov word [disk_generation], 0
.mounted:
    mov byte [disk_mounted], 1
%ifdef CF_ROOT
    mov byte [disk_countdown], SAVE_INTERVAL
    mov byte [disk_write_error], 0
%endif
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [disk_log_loaded], 0
    jne .ready
    call disk_log_restore
    mov byte [disk_log_loaded], 1
.ready:
%endif
    clc
    ret
.error:
    stc
    ret

; DX chooses disk sector, DI is doubled slot number. Preserve both.
disk_header_read:
    pusha
    push es
    mov ax, KD
    mov es, ax
    push di
    mov di, swap_sector
    mov cx, 1
    mov al, 0x20
    call ata_transfer
    pop bx
    jc .bad
    mov di, swap_sector
    mov si, disk_signature
    mov cx, disk_signature_end-disk_signature
    repe cmpsb
%ifdef CF_ROOT
    jne .check_blank
%else
    jne .bad
%endif
    mov ax, [swap_sector+18]
    cmp ax, SHARED_SIZE
    je .size
    cmp ax, SAVE_LEGACY_SIZE
    jne .bad
.size:
    mov [save_sizes+bx], ax
    mov ax, [swap_sector+20]
    mov [save_generations+bx], ax
    mov ax, [swap_sector+22]
    mov [save_checksums+bx], ax
    not ax
    cmp ax, [swap_sector+24]
    jne .bad
    mov word [save_has_homes+bx], 0
    cmp word [swap_sector+26], SAVE_HOME_TAG
    jne .ready
    mov ax, [swap_sector+28]
    mov [save_home_checksums+bx], ax
    not ax
    cmp ax, [swap_sector+30]
    jne .bad
    inc word [save_has_homes+bx]
.ready:
    pop es
    popa
    clc
    ret
.bad:
%ifdef CF_ROOT
    inc byte [save_unreadable]
.absent:
%endif
    pop es
    popa
    stc
    ret
%ifdef CF_ROOT
.check_blank:
    xor ax, ax
    mov di, swap_sector
    mov cx, 256
    repe scasw
    je .absent
    jmp .bad
%endif

disk_load_slot:
    pusha
    push es
    mov dx, [save_lbas+bx]
    inc dx
    mov ax, BUILD_SRC
    mov es, ax
    xor di, di
    mov cx, [save_sizes+bx]
    add cx, 511
    shr cx, 9
    push bx
    mov al, 0x20
    call ata_transfer
    pop bx
    jc .bad
    mov cx, [save_sizes+bx]
    call disk_checksum
    cmp ax, [save_checksums+bx]
    jne .bad
    mov di, [save_sizes+bx]
    mov cx, SHARED_SIZE
    sub cx, di
    shr cx, 1
    xor ax, ax
    rep stosw
    xor di, di
    call shared_validate
    jc .bad
    cmp word [save_has_homes+bx], 0
    je .install
    call disk_read_homes
    jc .bad
.install:
    mov dx, [save_has_homes+bx]
    push ds
    mov ax, BUILD_SRC
    mov ds, ax
    mov ax, STORE_SEG
    mov es, ax
    xor di, di
    xor si, si
    mov cx, SHARED_SIZE/2
    call ram_restore
    test dx, dx
    jz .copied
    mov si, SAVE_HOME_OFFSET
    mov cx, SAVE_HOME_SIZE/2
    call ram_restore
.copied:
    pop ds
    inc word [shared_revision]
    test dx, dx
    jz .done
    mov di, home_revision
    mov cx, HOME_ACCOUNTS
.revisions:
    inc word [di]
    add di, 2
    loop .revisions
.done:
    pop es
    popa
    clc
    ret
.bad:
    pop es
    popa
    stc
    ret

disk_sync:
%ifdef CF_ROOT
    cmp byte [disk_dirty], 0
    je .clean
%endif
    call media_verify_disk
    jc .error
    push es
    mov ax, BUILD_SRC
    mov es, ax
    xor di, di
    xor ax, ax
    mov cx, (SAVE_SECTORS+SAVE_HOME_SECTORS)*256
    rep stosw
    push ds
    mov ax, STORE_SEG
    mov ds, ax
    xor di, di
    xor si, si
    mov cx, SHARED_SIZE/2
    rep movsw
    mov di, SAVE_HOME_OFFSET
    mov cx, SAVE_HOME_SIZE/2
    rep movsw
    pop ds
    mov cx, SHARED_SIZE
    call disk_checksum
    mov [disk_next_checksum], ax
    mov si, SAVE_HOME_OFFSET
    mov cx, SAVE_HOME_SIZE
    call disk_checksum_at
    mov [disk_home_checksum], ax
    mov bx, [disk_slot]
    xor bx, 2
    push bx
    mov dx, [save_lbas+bx]
    inc dx
    push ds
    mov ax, BUILD_SRC
    mov ds, ax
    xor si, si
    mov cx, SAVE_SECTORS
    mov al, 0x30
    call ata_transfer
    pop ds
    pop bx
    jc .bad
    push bx
    mov dx, [save_home_lbas+bx]
    push ds
    mov ax, BUILD_SRC
    mov ds, ax
    mov si, SAVE_HOME_OFFSET
    mov cx, SAVE_HOME_SECTORS
    mov al, 0x30
    call ata_transfer
    pop ds
    pop bx
    jc .bad
    push bx
    mov ax, KD
    mov es, ax
    mov di, swap_sector
    xor ax, ax
    mov cx, 256
    rep stosw
    mov di, swap_sector
    mov si, disk_signature
    mov cx, disk_signature_end-disk_signature
    rep movsb
    mov word [swap_sector+18], SHARED_SIZE
    mov ax, [disk_generation]
    inc ax
    mov [swap_sector+20], ax
    mov ax, [disk_next_checksum]
    mov [swap_sector+22], ax
    not ax
    mov [swap_sector+24], ax
    mov word [swap_sector+26], SAVE_HOME_TAG
    mov ax, [disk_home_checksum]
    mov [swap_sector+28], ax
    not ax
    mov [swap_sector+30], ax
    mov dx, [save_lbas+bx]
    mov si, swap_sector
    mov cx, 1
    mov al, 0x30
    call ata_transfer
    pop bx
    jc .bad
    inc word [disk_generation]
    mov [disk_slot], bx
%ifdef CF_ROOT
    mov byte [disk_dirty], 0
    mov byte [disk_write_error], 0
%endif
    pop es
.clean:
%ifdef CF_COMMAND_OVERLAYS
    call disk_log_sync
    jc .error
%endif
    clc
    ret
.bad:
    pop es
.error:
%ifdef CF_ROOT
    mov byte [disk_write_error], 1
%endif
    stc
    ret

; ES contains the staging image and CX its length in bytes.
disk_checksum:
    xor si, si
disk_checksum_at:
    xor ax, ax
disk_checksum_update:
    push si
    push cx
    shr cx, 1
.next:
    rol ax, 1
    add ax, [es:si]
    add si, 2
    loop .next
    pop cx
    pop si
    ret

disk_read_homes:
    pusha
    mov dx, [save_home_lbas+bx]
    mov di, SAVE_HOME_OFFSET
    mov cx, SAVE_HOME_SECTORS
    mov al, 0x20
    push bx
    call ata_transfer
    pop bx
    jc .bad
    mov si, SAVE_HOME_OFFSET
    mov cx, SAVE_HOME_SIZE
    call disk_checksum_at
    cmp ax, [save_home_checksums+bx]
    jne .bad
    mov di, SAVE_HOME_OFFSET
    xor bx, bx
.home:
    mov si, [home_prefixes+bx]
    mov cx, [home_prefix_sizes+bx]
    mov dx, FILE_COUNT
    push bx
    call validate_file_records
    pop bx
    jc .bad
    add di, HOME_SIZE
    add bx, 2
    cmp bx, 2*HOME_ACCOUNTS
    jb .home
    popa
    clc
    ret
.bad:
    popa
    stc
    ret

disk_signature db "286BSD-FILES-v1",0
disk_signature_end:
disk_unmounted_msg db "Shared /tmp is RAM-only. Last disk generation ",0
%ifdef FLOPPY_STORE
disk_mounted_msg db "Shared /tmp backed by floppy snapshots. Disk generation ",0
%else
disk_mounted_msg db "Shared /tmp backed by IDE snapshots. Disk generation ",0
%endif
%ifdef CF_ROOT
disk_boot_mounted db "disk0: CF snapshots mounted on /tmp and homes",13,10,0
disk_boot_unavailable db "disk0: CF snapshots unavailable",13,10,0
disk_pending_msg db ", last write failed",0
mount_root_cf db "cfroot on /",0
mount_fat db "msdosfs on /mnt/dos"
mount_ro_suffix db " (read-only)",13,10,0
%ifdef CF_COMMAND_OVERLAYS
mount_spool db "usrfs on /usr (rw)",13,10,0
mount_src db "srcfs on /usr/src",0
%else
mount_spool db "spoolfs on /spool (shared, CF)",13,10,0
%endif
mount_root_missing db "cfroot on / (file data unavailable)",13,10,0
mount_tmp db "ramfs on /tmp (shared",0
mount_homes db "ramfs on /root and /home (private",0
mount_snapshots db ", CF snapshots"
mount_ram_end db ")",13,10,0
%endif
save_lbas dw SAVE_LBA_A,SAVE_LBA_B
save_home_lbas dw SAVE_HOME_LBA_A,SAVE_HOME_LBA_B

%macro diskfs_bss 0
disk_mounted resb 1
disk_slot resw 1
disk_generation resw 1
disk_next_checksum resw 1
disk_home_checksum resw 1
save_valid resb 1
%ifdef CF_ROOT
save_unreadable resb 1
%endif
save_generations resw 2
save_checksums resw 2
save_sizes resw 2
save_has_homes resw 2
save_home_checksums resw 2
%ifdef CF_ROOT
disk_dirty resb 1
disk_countdown resb 1
disk_write_error resb 1
%endif
%endmacro
