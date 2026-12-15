; The DOS file supplies a virtual CF partition. Validate its full chain
; while mounting, then use the coalesced sector ranges for all ATA I/O.
cf_file_mount:
    call fat_mount_primary
    jc .bad
    mov si, cf_file_name
    call fat_lookup
    jc .bad
    cmp ax, FS_FAT
    jne .bad
    test byte [di+FAT_ENTRY_ATTR], 1
    jnz .bad
    test cx, cx
    jnz .bad
%ifdef CF_RECLAIM_ROOT_PROBE
    ; The chain and root signature determine the layout after the size check.
    cmp si, CF_VOLUME_SECTORS/128
    jb .bad
    cmp si, CF_SPOOL_MAX_SECTORS/128
    ja .bad
    mov ax, si
%else
    mov ax, si
    test ah, ah
    jnz .bad
    mov si, cf_file_sizes
    mov cx, cf_file_sizes_end-cf_file_sizes
.size_option:
    cmp al, [si]
    je .size
    inc si
    loop .size_option
    stc
    ret
.size:
%endif
    shl ax, 7
    mov [cf_limit], ax
    mov si, CF_FILE_MAP
    xor bp, bp
    xor di, di
.cluster:
    call fat_valid_cluster
    jc .bad
    cmp bx, di
    je .extend
    cmp si, CF_FILE_MAP+CF_FILE_EXTENTS*CF_FILE_EXTENT_BYTES
    jae .bad
    lea ax, [bx-2]
    mul word [fat_cluster_sectors]
    add ax, [fat_data]
    adc dx, [fat_data+2]
    add ax, [fat_base]
    adc dx, [fat_base+2]
    mov [ss:si+2], ax
    mov [ss:si+4], dx
    add si, CF_FILE_EXTENT_BYTES
.extend:
    ; Image sizes are multiples of the maximum 128 sectors per cluster.
    add bp, [fat_cluster_sectors]
    mov [ss:si-CF_FILE_EXTENT_BYTES], bp
    lea di, [bx+1]
    call fat_next_cluster
    jc .bad
    cmp bp, [cf_limit]
    jb .cluster
    test bx, bx
    jnz .bad
    mov ax, [ss:CF_FILE_MAP+2]
    mov dx, [ss:CF_FILE_MAP+4]
    mov [cf_volume], ax
    mov [cf_volume+2], dx
    mov byte [cf_file_backed], 1
    clc
    ret
.bad:
    stc
    ret

; The upper word of each supported byte length, in units of 128 sectors.
%ifndef CF_RECLAIM_ROOT_PROBE
cf_file_sizes db CF_SPOOL_SECTORS/128, CF_SPOOL_LEGACY_SOURCE_SECTORS/128
              db CF_SPOOL_SOURCE_SECTORS/128, CF_SPOOL_SPLIT_SECTORS/128, CF_SPOOL_WIDE_SECTORS/128
              db CF_SPOOL_PRIOR_MAX_SECTORS/128, CF_SPOOL_MAX_SECTORS/128
cf_file_sizes_end:
%endif

; Use the same relative LBA and ES:DI or DS:SI contract as ata_transfer.
; Each extent records an exclusive file-sector end and its first disk LBA.
cf_file_transfer:
    test cx, cx
    jz ata_unavailable
    cmp al, 0x30
    jne .start
    cmp byte [cs:cf_root_ready], 0
    je ata_unavailable
    ; DS may point at sector data. Only the data selector permits this write.
    push ds
    push byte KD
    pop ds
    mov byte [fat_cache_valid], 0
    pop ds
.start:
    push bp
    mov bp, sp
    push ax
    push dx
    push cx
.next:
    mov dx, [bp-4]
    mov bx, CF_FILE_MAP
    xor ax, ax
.find:
    cmp dx, [ss:bx]
    jb .found
    mov ax, [ss:bx]
    add bx, CF_FILE_EXTENT_BYTES
    jmp .find
.found:
    mov cx, [ss:bx]
    sub cx, dx
    cmp cx, [bp-6]
    jbe .run
    mov cx, [bp-6]
.run:
    sub [bp-6], cx
    add [bp-4], cx
    push cx
    sub dx, ax
    mov cx, [ss:bx+4]
    add dx, [ss:bx+2]
    adc cx, 0
    mov bx, dx
    pop dx
    mov ax, [bp-2]
    call ata_absolute_transfer
    jc .return
    cmp word [bp-6], 0
    jne .next
.return:
    mov sp, bp
    pop bp
    ret

cf_file_name db FAT_MOUNT_PATH,"/"
; The DOS option parser can replace the default basename before boot.
%ifdef NO_NIC
cf_image_name db "286BSD.IMG",0
%else
cf_image_name db "286NET.IMG",0
%endif
    times 13-($-cf_image_name) db 0

dos_report_prefix_bytes equ cf_root_prefix_end-cf_root_mounted
%ifdef CF_RECLAIM_ROOT_PROBE
dos_image_report_suffix db " on DOS CF, separate I&D",13,10,0
%else
dos_image_report_suffix db " on DOS CF"
%endif
dos_report_suffix_bytes equ $-dos_image_report_suffix
%ifdef CF_RECLAIM_ROOT_PROBE
; The successful mount has finished using the start of the root probe.
dos_image_report equ cf_root_boot
dos_report_bytes equ dos_report_prefix_bytes+dos_report_suffix_bytes
%else
dos_image_report equ 0x80
dos_report_bytes equ dos_report_prefix_bytes+dos_report_suffix_bytes+cf_root_read_only_bytes
%endif
dos_image_report_limit equ dos_image_report+12+dos_report_bytes
%ifdef CF_RECLAIM_ROOT_PROBE
%if dos_image_report_limit > cf_root_boot_return
    %error The DOS image report overlaps the boot probe return
%endif
%else
%if dos_image_report_limit > 0x100
    %error The DOS image report exceeds the PSP command tail
%endif
%endif

dos_image_log_build:
    mov di, dos_image_report
    mov si, cf_root_mounted
    mov cx, dos_report_prefix_bytes
    rep movsb
    mov si, cf_image_name
.name:
    lodsb
    test al, al
    jz .suffix
    stosb
    jmp .name
.suffix:
    mov si, dos_image_report_suffix
    mov cx, dos_report_suffix_bytes
    rep movsb
%ifndef CF_RECLAIM_ROOT_PROBE
    mov si, cf_root_read_only
    mov cx, cf_root_read_only_bytes
    rep movsb
%endif
    ret
