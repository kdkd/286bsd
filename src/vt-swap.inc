; ttyv0 stays resident. The other consoles take turns using one shell arena.
; Their trap frames and VGA pages stay in memory while the arenas move to CF.
%ifndef CF_ROOT
    %error Virtual-console swap requires the CF build
%endif
%ifndef NO_NIC
    %error Virtual-console swap requires the AT build
%endif

; AL requests a nonzero console. Keep the current resident console on error.
vt_reserve:
    pusha
    xor ah, ah
    mov di, ax
    shl di, 1
    xor bx, bx
    mov bl, [vt_resident]
    shl bx, 1
    cmp bx, di
    je .ready
    mov si, bx
    test bx, bx
    jz .open
    cmp word [capture_on+bx], 0
    jne .fail
%ifdef CF_COMMAND_OVERLAYS
    cmp word [capture_group_base+bx], 0
    jne .fail
%endif
    cmp byte [swap_enabled], 0
    je .fail
    call vt_verify_disk
    jc .fail
    call vt_save
    jc .fail
.open:
    mov bx, di
    cmp word [active+bx], PROC_VT_PARKED
    jne .activate
    test si, si
    jnz .read
    call vt_verify_disk
    jc .fail
.read:
    call vt_restore
    jnc .resume
    test si, si
    jz .fail
    mov bx, si
    call vt_restore
    jnc .fail
    ; Neither shell can use the partly restored arena. Fall back to ttyv0.
    mov word [active+si], PROC_VT_PARKED
    mov byte [vt_resident], 0
    jmp .fail
.resume:
    mov word [active+di], PROC_RUN
.activate:
    test si, si
    jz .selected
    mov word [active+si], PROC_VT_PARKED
.selected:
    mov ax, di
    shr ax, 1
    mov [vt_resident], al
.ready:
    popa
    clc
    ret
.fail:
    popa
    stc
    ret

vt_save:
    call vt_checksum
    push ax
    mov al, 0x30
    call vt_image_io
    pop ax
    jc .done
    mov [vt_checksums+bx-2], ax
%ifdef CF_SPLIT_SHELL
    mov al, [vt_template_mode]
    mov [vt_template_backed+bx-2], al
    mov al, [vt_overlay_mode]
    mov [vt_overlay_backed+bx-2], al
%endif
.done:
    ret

vt_restore:
    mov al, 0x20
    call vt_image_io
    jc .done
    call vt_checksum
    cmp ax, [vt_checksums+bx-2]
    je .done
    stc
.done:
    ret

vt_checksum:
    push es
    push si
    push cx
    mov es, [user_alias+bx]
    xor si, si
    mov cx, USER_BYTES
    call disk_checksum_at
    pop cx
    pop si
    pop es
    ret

; AL is the ATA opcode and BX the doubled terminal index. The bitmap
; records changed sectors, written in runs at their original offsets.
vt_image_io:
    pusha
    push es
    mov dx, bx
    shr dx, 1
    dec dx
    imul dx, dx, CF_VT_SWAP_SECTORS
    add dx, CF_VT_SWAP_LBA
    mov bp, bx
    shr bp, 1
    dec bp
    imul bp, bp, VT_BITMAP_BYTES
    add bp, VT_BITMAPS
    mov es, [user_alias+bx]
    cmp al, 0x20
    je .clear
%ifdef CF_SPLIT_SHELL
    call vt_template_select
    call vt_scan_bitmap
    jnc .scan
    mov byte [vt_template_mode], 0
    mov byte [vt_overlay_mode], 0
%endif
    call vt_scan_bitmap
    jmp .scan
.clear:
    push ax
    call clear_process_memory
%ifdef CF_SPLIT_SHELL
    cmp byte [vt_template_backed+bx-2], 0
    je .cleared
    call cf_shell_load
    jc .template_failed
    add word [vt_template_reads], shell_image_sectors+1
    xor ax, ax
    mov al, [vt_overlay_backed+bx-2]
    test ax, ax
    jz .cleared
    dec ax
    mov si, ax
    call cf_shell_overlay_load
    jc .template_failed
    imul si, si, 6
    mov ax, [shell_overlay_table+si+2]
    add [vt_overlay_reads], ax
.cleared:
%endif
    pop ax
.scan:
    xor cx, cx
.next:
    cmp cx, CF_VT_SWAP_SECTORS
    jae .done
    call .present
    jc .start
    inc cx
    jmp .next
.start:
    mov bx, cx
.extend:
    inc cx
    cmp cx, CF_VT_SWAP_SECTORS
    jae .transfer
    call .present
    jc .extend
.transfer:
    call vt_run_io
    jnc .next
.done:
    pop es
    popa
    ret
%ifdef CF_SPLIT_SHELL
.template_failed:
    pop ax
    stc
    jmp .done
%endif
.present:
    push cx
    push si
    mov si, cx
    shr si, 3
    and cl, 7
    mov ah, [bp+si]
    shr ah, cl
    shr ah, 1
    pop si
    pop cx
    ret

; BP is the bitmap and ES the arena. Scan each sector without changing
; its contents. Use zeroes or a verified CF template as the baseline.
vt_scan_bitmap:
    pusha
    xor si, si
    mov bx, bp
    xor dx, dx
    xor ax, ax
%ifdef CF_SPLIT_SHELL
    mov [vt_template_sum], ax
    mov [vt_overlay_sum], ax
%endif
.sector:
%ifdef CF_SPLIT_SHELL
    cmp byte [vt_template_mode], 0
    je .zero
    cmp si, shell_image_sectors*512
    jae .overlay
    call vt_compare_template
    jmp .compared
.overlay:
    cmp si, [vt_overlay_end]
    jae .zero
    call vt_compare_overlay
.compared:
    jc .failed
    jne .nonzero
    jmp .unchanged
.zero:
%endif
    mov di, si
    mov cx, 256
    repe scasw
    jne .nonzero
.unchanged:
    clc
    jmp .record
.nonzero:
    stc
.record:
    rcr dl, 1
    add si, 512
    test si, 4095
    jnz .advance
    mov [ss:bx], dl
    xor dl, dl
    inc bx
.advance:
%if CF_VT_SWAP_SECTORS = 128
    test si, si
    jnz .sector
%else
    cmp si, SHELL_ARENA_BYTES
    jb .sector
%endif
%if CF_VT_SWAP_SECTORS % 8
    shr dl, 8-(CF_VT_SWAP_SECTORS % 8)
    mov [ss:bx], dl
%endif
%ifdef CF_SPLIT_SHELL
    cmp byte [vt_template_mode], 0
    je .ready
    cmp word [vt_template_sum], shell_image_checksum
    jne .failed
    cmp byte [vt_overlay_mode], 0
    je .ready
    mov ax, [vt_overlay_sum]
    cmp ax, [vt_overlay_checksum]
    jne .failed
.ready:
%endif
    popa
    clc
    ret
%ifdef CF_SPLIT_SHELL
.failed:
    popa
    stc
    ret

vt_template_select:
    pusha
    push es
    mov byte [vt_template_mode], 0
    mov byte [vt_overlay_mode], 0
    mov word [vt_overlay_end], shell_overlay_base
    mov dx, CF_SHELL_LBA
    call spool_read_block
    jc .done
    inc word [vt_template_reads]
    push ds
    pop es
    mov di, swap_sector
    call cf_shell_check_header
    jc .done
    inc byte [vt_template_mode]
.done:
    pop es
    cmp byte [vt_template_mode], 0
    je .return
    mov al, [es:overlay_current]
    test al, al
    jz .return
    cmp al, shell_overlay_count
    ja .return
    cmp al, CF_CC_LIBRARY_OVERLAY+1
    je .return
    mov [vt_overlay_mode], al
    xor ah, ah
    dec ax
    imul si, ax, 6
    mov ax, [shell_overlay_table+si]
    mov [vt_overlay_lba], ax
    mov ax, [shell_overlay_table+si+4]
    mov [vt_overlay_checksum], ax
    mov ax, [shell_overlay_table+si+2]
    shl ax, 9
    add ax, shell_overlay_base
    mov [vt_overlay_end], ax
.return:
    popa
    ret

; SI is the arena sector offset. CF reports a disk error, and ZF says
; the resident sector and the on-disk template are identical.
vt_compare_template:
    pusha
    mov dx, si
    shr dx, 9
    add dx, CF_SHELL_LBA+1
    mov bx, vt_template_sum
    mov ax, vt_template_reads
    jmp vt_compare_sector

vt_compare_overlay:
    pusha
    mov dx, si
    sub dx, shell_overlay_base
    shr dx, 9
    add dx, [vt_overlay_lba]
    mov bx, vt_overlay_sum
    mov ax, vt_overlay_reads
vt_compare_sector:
    push es
    mov di, ax
    call spool_read_block
    jc .failed
    inc word [di]
    push ds
    pop es
    mov di, si
    mov si, swap_sector
    mov cx, 512
    mov ax, [bx]
    call disk_checksum_update
    mov [bx], ax
    pop es
    mov cx, 256
    repe cmpsw
    popa
    clc
    ret
.failed:
    pop es
    popa
    stc
    ret
%endif

; BX and CX are the first and past-last sectors of this run.
vt_run_io:
    pusha
    push ds
    mov si, bx
    shl si, 9
    mov di, si
    add dx, bx
    sub cx, bx
    push es
    pop ds
    push ax
    push cx
    call ata_transfer
    pop cx
    pop ax
    pop ds
    jc .done
    cmp al, 0x20
    je .read
    add [vt_sectors_out], cx
    jmp .success
.read:
    add [vt_sectors_in], cx
.success:
    clc
.done:
    popa
    ret
