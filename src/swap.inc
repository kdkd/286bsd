; Swap packs changed sectors into a fixed extent per worker.
; The sector masks and ring-0 trap frames stay resident.
%if SWAP_SECTORS > 16 || WORKER_EXT % 512 || worker_image_bytes > 512 || worker_extensions_bytes > 512
    %error Worker image does not fit the swap sector map
%endif
%if WORKER_BYTES-WORKER_EXT-worker_extensions_bytes < CC_ARRAY_MAX+CC_FRAME_BYTES+128
    %error Worker stack has insufficient room for a C byte array and calls
%endif
%ifdef CF_EXTENDED_IO
    %define SWAP_TEXT_START 512
    %assign SWAP_TEXT_MASK ((1<<(WORKER_EXT/512))-2)
    %if worker_text >= SWAP_TEXT_START+512 || worker_literals < WORKER_EXT || SWAP_TEXT_MASK > 255
        %error Native worker layout does not fit the clean text sector map
    %endif
%endif
%ifdef CF_ROOT
    %ifdef CF_XTIDE
        ; XTIDE compatibility mode. The high data latch is at ATA_DATA+8.
        %define ATA_DATA 0x300
        %define ATA_ALT 0x30e
    %else
        %define ATA_DATA 0x1f0
        %define ATA_ALT 0x3f6
    %endif
%else
    %define ATA_DATA 0x170
    %define ATA_ALT 0x376
%endif

%ifdef CF_XTIDE
    %ifndef CF_ROOT
        %error CF_XTIDE requires a CF kernel
    %endif
%endif

swap_init:
    mov si, gdt+FIRST_ALIAS+8*TTY_COUNT+2
    mov di, swap_bases
    mov cx, WORKER_BANKS
%ifdef CF_NATIVE_SOCKETS
    push ds
    push ss
    pop ds
%endif
.next:
    movsw
    movsb
    add si, 5
    loop .next
%ifdef CF_NATIVE_SOCKETS
    pop ds
%endif
%ifdef CF_ROOT
    call swap_clear_owners
%endif
    ret

; Claim one of the resident banks, evicting a stopped job if necessary.
; Preserve the calling syscall's live registers.
swap_claim:
%ifndef CF_ROOT
    cmp byte [swap_enabled], 0
    je .normal
%endif
    pusha
    mov ax, bx
    xor di, di
.find:
    cmp byte [swap_owner+di], 0xff
    je .map
    inc di
    cmp di, SWAP_FRAMES
    jb .find
    mov bx, 2*TTY_COUNT
.victim:
    cmp word [active+bx], PROC_STOP
    je .candidate
    cmp word [active+bx], PROC_SLEEP_WAIT
    jne .next
    push ax
    call worker_wait_pending
    pop ax
    jnc .next
.candidate:
    cmp bx, ax
    je .next
    push ax
    call swap_out
    pop ax
    jnc .released
.next:
    add bx, 2
    cmp bx, 2*PROC_COUNT
    jb .victim
    popa
    stc
    ret
.released:
    xor di, di
    jmp .find
.map:
    mov bx, ax
    mov [swap_owner+di], bl
    imul si, di, 3
    add si, swap_bases
    call swap_map
    popa
.normal:
    clc
    ret

swap_map:
    mov di, bx
    shl di, 2
    add di, gdt+FIRST_ALIAS+2
    mov ax, [si]
    mov [GDT_DS:di], ax
    mov dl, [si+2]
    mov [GDT_DS:di+2], dl
%ifdef CF_COMMAND_OVERLAYS
    mov word [GDT_DS:di-2], WORKER_BYTES-1
%endif
    imul di, bx, PROCESS_LDT_BYTES/2
    add di, LDT_STORAGE+8+2
    mov [ss:di], ax
    mov [ss:di+2], dl
    mov [ss:di+8], ax
    mov [ss:di+10], dl
%ifdef CF_COMMAND_OVERLAYS
    mov word [ss:di-2], WORKER_BYTES-1
    mov word [ss:di+6], WORKER_BYTES-1
    mov word [user_sizes+bx], WORKER_BYTES
    mov word [ss:WORKER_BREAKS+bx-2*TTY_COUNT], 0
%ifdef CF_SPLIT_EXEC
    mov word [ss:WORKER_SPLIT_FLOOR+bx-2*TTY_COUNT], 0
%endif
%endif
    ret

swap_release:
%ifndef CF_ROOT
    cmp byte [swap_enabled], 0
    je .done
%endif
    push di
    xor di, di
.next:
    cmp [swap_owner+di], bl
    je .release
    inc di
    cmp di, SWAP_FRAMES
    jb .next
    jmp .restore
.release:
    mov byte [swap_owner+di], 0xff
.restore:
    pop di
.done:
    ret

swap_lba:
    mov dx, bx
    shr dx, 1
    sub dx, TTY_COUNT
    imul dx, dx, SWAP_SECTORS
    inc dx
    ret

swap_out:
    cmp byte [swap_enabled], 0
    je .error
%ifdef CF_COMMAND_OVERLAYS
    ; Large workers occupy private extended RAM outside the CF swap banks.
    cmp word [ss:WORKER_BREAKS+bx-2*TTY_COUNT], 0
    jne .error
%endif
    cmp word [active+bx], PROC_STOP
    je .save
    cmp word [active+bx], PROC_SLEEP_WAIT
    jne .error
.save:
    pusha
%ifdef CF_EMS_CACHE
    cmp byte [ems_swap_ready], 0
    je .disk
    mov al, 1
    call ems_swap_copy
    jmp short .saved
.disk:
%endif
    call swap_verify_disk
    jc .bad_disk
    push es
    push bx
    call swap_changed_sectors
    pop bx
%ifdef CF_EXTENDED_IO
    call swap_text_check
%endif
    pop es
    mov [ss:SWAP_MASKS+bx-2*TTY_COUNT], dx
    mov cx, dx
    call swap_lba
    push ds
    mov ds, [user_alias+bx]
    mov al, 0x30
    call swap_transfer
    pop ds
    jc .bad_disk
    add [swap_sectors_out], cx
.saved:
    popa
    mov ax, PROC_SWAPPED
    cmp word [active+bx], PROC_SLEEP_WAIT
    jne .state
    mov ax, PROC_SLEEP_SWAPPED
.state:
    mov [active+bx], ax
    inc word [swap_writes]
    call swap_release
    clc
    ret
.bad_disk:
    popa
.error:
    stc
    ret

swap_in:
    call swap_claim
    jc .error
    pusha
%ifdef CF_EMS_CACHE
    cmp byte [ems_swap_ready], 0
    je .disk
    xor al, al
    call ems_swap_copy
    jmp short .restored
.disk:
%endif
    call swap_verify_disk
    jc .bad_disk
    push es
    mov es, [user_alias+bx]
    call restore_worker_template
%ifdef CF_EXTENDED_IO
    cmp byte [ss:SWAP_TEXT_FLAGS+bx-2*TTY_COUNT], 0
    je .saved
    call swap_text_restore
    jc .no_text
.saved:
%endif
    mov cx, [ss:SWAP_MASKS+bx-2*TTY_COUNT]
    call swap_lba
    mov al, 0x20
    call swap_transfer
    pop es
    jc .bad_disk
    add [swap_sectors_in], cx
.restored:
    popa
    inc word [swap_reads]
    clc
    ret
%ifdef CF_EXTENDED_IO
.no_text:
    pop es
%endif
.bad_disk:
    popa
    call swap_release
.error:
    stc
    ret

%ifdef CF_EXTENDED_IO
; Omit sectors only when the resident bytes match the disk-backed text and
; zero padding. Older binaries can mix text and literals in a sector.
swap_text_check:
    mov byte [ss:SWAP_TEXT_FLAGS+bx-2*TTY_COUNT], 0
    test dl, SWAP_TEXT_MASK
    jz .done
    pusha
    call swap_text_prepare
    jc .restore
    push bx
    push ds
    mov ax, STORE_SEG
    mov ds, ax
    mov bp, SWAP_TEXT_START
    mov bl, 2
    xor dh, dh
.sector:
    test dl, bl
    jz .advance
    mov di, bp
    call swap_text_clean
    jc .advance
    or dh, bl
.advance:
    add bp, 512
    shl bl, 1
    cmp bp, WORKER_EXT
    jb .sector
    pop ds
    pop bx
    mov [ss:SWAP_TEXT_FLAGS+bx-2*TTY_COUNT], dh
.restore:
    popa
    mov al, [ss:SWAP_TEXT_FLAGS+bx-2*TTY_COUNT]
    not al
    and dl, al
.done:
    ret

swap_text_clean:
%if worker_text > SWAP_TEXT_START
    ; Arguments may occupy the bytes before the first text span.
    mov cx, worker_text
    sub cx, di
    jbe .text
    xor ax, ax
    repe scasb
    jne .dirty
.text:
%endif
    call swap_text_span
    jc .dirty
    repe cmpsb
    jne .dirty
    mov cx, di
    neg cx
    and cx, 511
    xor ax, ax
    repe scasb
    jne .dirty
    clc
    ret
.dirty:
    stc
    ret

swap_text_prepare:
    push di
    push bx
    mov di, [ss:SWAP_TEXT_SUM+bx-2*TTY_COUNT]
    mov bx, [ss:EXEC_SPOOL+bx-2*TTY_COUNT]
    test bx, bx
    jz .bad
    call spool_exec_stage
    jc .done
    cmp ax, di
    jne .bad
    clc
.done:
    pop bx
    pop di
    ret
.bad:
    stc
    jmp .done

; Restore only the code whose sectors were omitted. The worker template
; already initializes surrounding padding to zero.
swap_text_restore:
    call swap_text_prepare
    jc .done
    mov dl, [ss:SWAP_TEXT_FLAGS+bx-2*TTY_COUNT]
    push ds
    push bp
    mov ax, STORE_SEG
    mov ds, ax
    mov bp, SWAP_TEXT_START
    shr dl, 1
.sector:
    shr dl, 1
    jnc .advance
    mov di, bp
    call swap_text_span
    jc .restore
    rep movsb
.advance:
    add bp, 512
    test dl, dl
    jnz .sector
.restore:
    pop bp
    pop ds
.done:
    ret

; DI is the worker sector boundary. Return its text span from the staged
; executable in DS:SI and CX, with no copy of the zero padding.
swap_text_span:
%if worker_text > SWAP_TEXT_START
    mov ax, 512
    cmp di, worker_text
    ja .offset
    mov di, worker_text
    mov ax, SWAP_TEXT_START+512-worker_text
.offset:
%endif
    mov si, di
    sub si, worker_text
    mov cx, [SRC_CACHE_STORE+2]
    sub cx, si
    jbe .empty
%if worker_text > SWAP_TEXT_START
    cmp cx, ax
    jbe .span
    mov cx, ax
%else
    cmp cx, 512
    jbe .span
    mov cx, 512
%endif
.span:
    add si, SRC_CACHE_STORE+EXEC_HEADER
    clc
    ret
.empty:
    stc
    ret
%endif

; Zeroes and the two immutable runtime fragments form the pristine image.
; Compare the full sector, including padding and writable runtime data.
; Return a mask in DX with bit zero corresponding to the first sector.
swap_changed_sectors:
    mov es, [user_alias+bx]
    push ds
    mov ax, STORE_SEG
    mov ds, ax
    xor bx, bx
    xor dx, dx
.sector:
    mov di, bx
    mov cx, 512
    test bx, bx
    jz .startup
    cmp bx, WORKER_EXT
    jne .zero
    mov si, VFS_WORKER_EXT
    mov ax, worker_extensions_bytes
    jmp .runtime
.startup:
    mov si, VFS_WORKER_IMAGE
    mov ax, worker_image_bytes
.runtime:
    sub cx, ax
    xchg ax, cx
    repe cmpsb
    jne .changed
    mov cx, ax
.zero:
    xor ax, ax
    shr cx, 1
    jnc .words
    scasb
    jne .changed
.words:
    repe scasw
    jne .changed
    clc
    jmp .record
.changed:
    stc
.record:
    rcr dx, 1
    add bx, 512
    cmp bx, WORKER_BYTES
    jb .sector
    shr dx, 16-SWAP_SECTORS
    pop ds
    ret

; CX is the worker's sector mask, AL the ATA opcode. CX returns the
; number of sectors transferred. Interrupts stay masked for the request.
swap_transfer:
    mov [ss:SWAP_TRANSFER_MASK], cx
    mov bx, cx
    xor cx, cx
.count:
    shr bx, 1
    adc cx, 0
    test bx, bx
    jnz .count
    jcxz .empty
    push cx
    xor si, si
    xor di, di
    call ata_transfer
    pop cx
    mov word [ss:SWAP_TRANSFER_MASK], 0
    ret
.empty:
    clc
    ret

; AL is ATA READ/WRITE SECTORS, DX is volume-relative LBA, CX is sector count.
; Transfer a run using ES:DI on read and DS:SI on write. IRQs stay masked.
; Allow a backing device time to complete the request on a fast emulator.
%define ATA_POLL_PASSES 32
ata_transfer:
%ifdef FLOPPY_STORE
    jmp fd_transfer
%endif
%ifdef CF_ROOT
    cmp word [cs:cf_volume], 0
    jne .bounds
    cmp word [cs:cf_volume+2], 0
    je ata_unavailable
.bounds:
    mov bx, dx
    add bx, cx
    jc ata_unavailable
    cmp bx, [cs:cf_limit]
    ja ata_unavailable
%ifdef CF_DOS_IMAGE
    cmp byte [cs:cf_file_backed], 0
    jne cf_file_transfer
%endif
%endif
ata_raw:
    push bp
    mov bp, cx
    mov bx, dx
    push ax
%ifdef CF_ROOT
    add bx, [cs:cf_volume]
    mov cx, [cs:cf_volume+2]
    adc cx, 0
    jmp ata_primary_command

; Read one absolute primary-master sector at CX:BX into ES:DI.
ata_primary_read:
    push bp
    mov bp, 1
    push word 0x20
%ifdef CF_DOS_IMAGE
    jmp ata_primary_command
; AL is the command, CX:BX the absolute LBA, and DX the run length.
ata_absolute_transfer:
    push bp
    mov bp, dx
    push ax
%endif
ata_primary_command:
    push cx
    mov al, ch
    or al, 0xe0
%else
    mov al, 0xe0
%endif
    call ata_select
    jc .discard
%ifdef CF_ROOT
    pop cx
%endif
    mov dx, ATA_DATA+2
    mov ax, bp
    out dx, al
    inc dx
    mov al, bl
    out dx, al
    inc dx
    mov al, bh
    out dx, al
    inc dx
%ifdef CF_ROOT
    mov al, cl
%else
    xor al, al
%endif
    out dx, al
    inc dx
    inc dx
    pop ax
.issue:
    mov bh, al
    out dx, al
.sector:
    mov dx, ATA_ALT
    in al, dx
    in al, dx
    in al, dx
    in al, dx
    mov dx, ATA_DATA+7
    push si
    mov si, ATA_POLL_PASSES
.wait_pass:
    mov cx, 0xffff
.wait_data:
    in al, dx
    test al, 0x80
    jnz .retry
    test al, 0x21
    jnz .data_error
    test al, 8
    jnz .data
.retry:
    loop .wait_data
    dec si
    jnz .wait_pass
.data_error:
    pop si
    jmp .failure
.data:
    pop si
    mov dx, ATA_DATA
    mov cx, 256
    mov ax, [ss:SWAP_TRANSFER_MASK]
    test ax, ax
    jz .transfer
.skip:
    shr ax, 1
    jc .selected
    add si, 512
    add di, 512
    jmp .skip
.selected:
    mov [ss:SWAP_TRANSFER_MASK], ax
.transfer:
    cmp bh, 0x30
    je .write
%ifdef CF_XTIDE
.read_word:
    ; Reading the low byte latches the high byte.
    in al, dx
    stosb
    mov dl, 8
    in al, dx
    stosb
    xor dl, dl
    loop .read_word
%else
    rep insw
%endif
    jmp .check
.write:
%ifdef CF_XTIDE
.write_word:
    ; Load the high latch before the low-byte write commits the word.
    lodsw
    mov dl, 8
    xchg al, ah
    out dx, al
    xor dl, dl
    mov al, ah
    out dx, al
    loop .write_word
%else
    rep outsw
%endif
.check:
%ifdef CF_COMMAND_OVERLAYS
    push bx
    cmp bh, 0x30
    mov bx, ata_sectors_read
    jne .count_sector
    mov bx, ata_sectors_written
.count_sector:
    call ata_stat_increment
    pop bx
%endif
    dec bp
    jnz .sector
    call ata_ready
    jc .failure
    cmp bh, 0x30
    jne .success
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [cs:ata_skip_flush], 0
    jne .success
%endif
    mov dx, ATA_DATA+7
    mov al, 0xe7
    out dx, al
    call ata_ready
    jc .failure
.success:
    pop bp
    clc
    ret
.discard:
%ifdef CF_ROOT
    add sp, 4                  ; Keep the last controller status in AL.
%else
    pop ax
%endif
.failure:
%ifdef CF_COMMAND_OVERLAYS
    push bx
    mov bx, ata_errors
    call ata_stat_increment
    pop bx
%endif
%ifdef CF_ROOT
    cmp al, 0xff
    je .give_up
    test al, 0x88
    jz .give_up
    call ata_abort_request
.give_up:
%endif
    pop bp
ata_unavailable:
    stc
    ret

%ifdef CF_COMMAND_OVERLAYS
; ATA transfers may have a file or worker data selector in DS.
ata_stat_increment:
    push ds
    push byte KD
    pop ds
    add word [bx], 1
    adc word [bx+2], 0
    pop ds
    ret
%endif

%ifdef CF_ROOT
; The old command can still move from BUSY to DRQ after timing out.
; Reset the channel before accepting another request.
ata_abort_request:
    pusha
    mov dx, ATA_ALT
    mov al, 6                  ; SRST with device interrupts disabled.
    out dx, al
    call ata_reset_delay
    mov al, 2
    out dx, al
    call ata_reset_delay
    call ata_wait_idle
    popa
    ret

; Two PIT channel 0 reloads include a full count period. This covers
; both SRST delays with the BIOS clock or the scheduler's 100 Hz timer.
ata_reset_delay:
    xor cx, cx
    mov ah, 0xff
    mov bl, 2
.next:
    xor al, al
    out 0x43, al
    in al, 0x40
    in al, 0x40
    cmp al, ah
    mov ah, al
    jbe .poll
    dec bl
    jz .done
.poll:
    loop .next
.done:
    ret
%endif

ata_select:
    mov dx, ATA_DATA+6
    out dx, al
    mov dx, ATA_ALT
    in al, dx
    in al, dx
    in al, dx
    in al, dx
    jmp ata_wait_idle

ata_ready:
    mov ah, 0x21
    jmp ata_wait_status
ata_wait_idle:
    mov ah, 0x20               ; ERR may be left over from another command
ata_wait_status:
    mov dx, ATA_DATA+7
    push si
    mov si, ATA_POLL_PASSES
.pass:
    mov cx, 0xffff
.poll:
    in al, dx
    test al, al
    jz .error
    cmp al, 0xff
    je .error
    test al, 0x88
    jnz .next
    test al, ah
    jnz .error
    pop si
    clc
    ret
.next:
    loop .poll
    dec si
    jnz .pass
.error:
    pop si
    stc
    ret

proc_swapctl:
    mov ax, [bp+F_DX]
    cmp ax, 3
    je .out
    cmp ax, 0
    je .status
    cmp bx, 0
    jne syscall.invalid
    cmp ax, 1
    jne .check_off
    cmp byte [swap_enabled], 0
    jne .status
    jmp .check_idle
.check_off:
    cmp ax, 2
    jne syscall.invalid
    cmp byte [swap_enabled], 0
    je .status
.check_idle:
    xor di, di
    add di, 2*TTY_COUNT
.idle:
    cmp word [active+di], 0
    jne syscall.invalid
    add di, 2
    cmp di, 2*PROC_COUNT
    jb .idle
    cmp ax, 2
    je .disable
    call swap_verify_disk
    jc syscall.invalid
    call swap_clear_owners
    mov byte [swap_enabled], 1
    jmp .status
.disable:
    mov byte [swap_enabled], 0
%ifndef CF_ROOT
    mov bx, 2*TTY_COUNT
    mov si, swap_bases
.defaults:
    call swap_map
    add bx, 2
    add si, 3
    cmp bx, 2*PROC_COUNT
    jb .defaults
%endif
    jmp .status
.out:
    call select_child
    jc syscall.invalid
    call swap_out
    jc syscall.invalid
.status:
    call get_current_tty
    mov si, swap_off_text
    cmp byte [swap_enabled], 0
    je .report
    mov si, swap_on_text
%ifdef CF_EMS_CACHE
    cmp byte [ems_swap_ready], 0
    je .report
    mov si, ems_swap_text
%endif
.report:
    call tty_puts
    mov ax, [swap_writes]
    mov si, swap_out_text
    call tty_puts
    call kdecimal
    mov si, swap_in_text
    call tty_puts
    mov ax, [swap_reads]
    call kdecimal
    mov si, kernel_newline
    call tty_puts
    mov si, swap_sector_out_text
    call tty_puts
    mov ax, [swap_sectors_out]
    call kdecimal
    mov si, swap_sector_in_text
    call tty_puts
    mov ax, [swap_sectors_in]
    call kdecimal
    mov si, kernel_newline
    call tty_puts
%ifdef CF_VT_SWAP
    mov si, vt_sector_out_text
    call tty_puts
    mov ax, [vt_sectors_out]
    call kdecimal
    mov si, swap_sector_in_text
    call tty_puts
    mov ax, [vt_sectors_in]
    call kdecimal
    mov si, kernel_newline
    call tty_puts
%ifdef CF_SPLIT_SHELL
    mov si, vt_template_in_text
    call tty_puts
    mov ax, [vt_template_reads]
    call kdecimal
    mov si, kernel_newline
    call tty_puts
    mov si, vt_overlay_in_text
    call tty_puts
    mov ax, [vt_overlay_reads]
    call kdecimal
    mov si, kernel_newline
    call tty_puts
%endif
%endif
    jmp vfs_empty

swap_clear_owners:
    mov di, swap_owner
    mov cx, SWAP_FRAMES
    mov al, 0xff
    rep stosb
    ret

media_verify_disk:
    xor ah, ah
    jmp verify_disk

swap_verify_disk:
%ifdef FLOPPY_STORE
    ; Paging can run inside the timer IRQ, which blocks floppy IRQs.
    stc
    ret
%endif
    mov ah, 1
%ifdef CF_VT_SWAP
    jmp verify_disk
vt_verify_disk:
    mov ah, 2
%endif
verify_disk:
    pusha
    push es
    push ax
    mov ax, KD
    mov es, ax
    xor dx, dx
    mov cx, 1
    mov di, swap_sector
    mov al, 0x20
    call ata_transfer
    pop ax
    jc .failure
    mov si, swap_signature
    mov di, swap_sector
    mov cx, swap_geometry-swap_signature
    repe cmpsb
    jne .failure
    test ah, ah
    jz .verified
    mov cx, 2
%ifdef CF_VT_SWAP
    cmp ah, 2
    jne .geometry
    add cx, (swap_signature_end-vt_swap_geometry)/2
.geometry:
%endif
    repe cmpsw
    jne .failure
.verified:
    pop es
    popa
    clc
    ret
.failure:
    pop es
    popa
    stc
    ret

swap_signature:
%ifdef FLOPPY_STORE
    %include "floppy-defs.inc"
    db FD_VOLUME_MAGIC,0
%else
    db "286BSD-SWAP-v1",0
%endif
swap_geometry:
    ; The historical marker identifies the reserved area. Swap images
    ; are valid only within one boot, and all CF slots end before LBA 128.
    dw SWAP_MARKER_SECTORS, PROC_COUNT-TTY_COUNT
%ifdef CF_VT_SWAP
vt_swap_geometry:
    ; Disk builders copy this extension only for kernels that park consoles.
    db "VTv1"
    dw CF_VT_SWAP_SECTORS
%endif
swap_signature_end:
swap_off_text db "swap: disabled",13,10,0
%ifdef CF_EMS_CACHE
ems_swap_text db "swap: EMS, 4 resident worker banks",13,10,0
%endif
%ifdef CF_ROOT
swap_on_text db "swap: CF partition, 4 resident worker banks",13,10,0
%else
swap_on_text db "swap: secondary IDE master, 4 resident worker banks",13,10,0
%endif
swap_out_text db "page-outs ",0
swap_in_text db ", page-ins ",0
swap_sector_out_text db "sectors written ",0
swap_sector_in_text db ", sectors read ",0
%ifdef CF_VT_SWAP
vt_sector_out_text db "console sectors written ",0
%ifdef CF_SPLIT_SHELL
vt_template_in_text db "console template sectors read ",0
vt_overlay_in_text db "console overlay sectors read ",0
%endif
%endif

%macro swap_bss 0
swap_enabled resb 1
swap_owner resb SWAP_FRAMES
swap_bases resb WORKER_BANKS*3
swap_writes resw 1
swap_reads resw 1
swap_sectors_out resw 1
swap_sectors_in resw 1
%endmacro
