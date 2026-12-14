%include "floppy-defs.inc"

%if FLOPPY_STORE != 15 && FLOPPY_STORE != 18
    %error FLOPPY_STORE must give the number of sectors per track
%endif
%define FD_CYLINDERS 80
%define FD_BLOCKS (FD_CYLINDERS*2*FLOPPY_STORE-FD_BOOT_SECTORS)
%define FD_DATA 0x3f5
%define FD_DOR 0x3f2
%define FD_CCR 0x3f7
%define FD_DIR 0x3f7
%define FD_IRQ_MASK 0xbf

; The boot loader reserves the first 128 sectors for its kernel.
fd_stage_init:
    cmp word [0], FD_BOOT_MAGIC
    jne .done
    mov ax, ss
    add ax, (STACK_REGION+15)/16
%if NETBUF_BYTES
    cmp word [boot_high], 0
    jne .room
    add ax, (NETBUF_BYTES+15)/16
.room:
%endif
    mov dx, ax
    add dx, (SAVE_SECTORS+SAVE_HOME_SECTORS)*32
    jc .done
    cmp dx, [2]
    ja .done
    mov di, gdt+BUILD_SRC
    call stage_base
    mov byte [disk_stage_ready], 1
.done:
    ret

fd_boot:
    cmp byte [disk_stage_ready], 0
    je .done
    call disk_try_mount
    mov si, fd_boot_unavailable
    jc .log
    mov si, fd_boot_mounted
    call boot_log
    call src_mount
    jc .done
    mov si, fd_source_mounted
.log:
    call boot_log
.done:
    ret

; AL selects read or write, DX is a relative sector, and CX is the count.
; DMA reaches the near bounce buffer, which keeps user selectors out of DMA.
fd_transfer:
    test cx, cx
    jz .invalid
    cmp byte [cs:disk_stage_ready], 0
    je .invalid
    push bx
    mov bx, dx
    add bx, cx
    jc .invalid_pop
    cmp bx, FD_BLOCKS
    ja .invalid_pop
    cmp al, 0x20
    je .range_ok
    cmp al, 0x30
    jne .invalid_pop
    cmp dx, SAVE_LBA_A
    jb .invalid_pop
    cmp bx, SAVE_HOME_LBA_B+SAVE_HOME_SECTORS
    ja .invalid_pop
.range_ok:
    pop bx
    pusha
    push ds
    push es
    mov [cs:fd_src], ds
    mov [cs:fd_dst], es
    mov [cs:fd_src_offset], si
    mov [cs:fd_dst_offset], di
    mov [cs:fd_blocks], cx
    add dx, FD_BOOT_SECTORS
    mov [cs:fd_lba], dx
    mov [cs:fd_operation], al
    mov ax, KD
    mov ds, ax
    mov es, ax
    mov ax, [load_base]
    mov dx, [load_base+2]
    add ax, fd_dma_buffer
    adc dx, 0
    cmp ax, 0xfe00
    ja .unmapped
    mov [fd_dma_address], ax
    mov [fd_dma_page], dl

    in al, 0x21
    push ax
    mov al, FD_IRQ_MASK
    out 0x21, al
    cmp byte [fd_motor_seconds], 0
    jne .started
    call fd_start
    jc .controller_error
.started:
    cmp byte [fd_operation], 0x30
    jne .block
    call fd_check_marker
    jc .controller_error
.block:
    call fd_sector
    jc .controller_error
    inc word [fd_lba]
    dec word [fd_blocks]
    jnz .block
    mov byte [fd_motor_seconds], 2
    clc
    jmp .stop
.controller_error:
    call fd_motor_off
    stc
.stop:
    mov al, 6
    out 0x0a, al
    pop ax
    out 0x21, al
    jmp .done
.unmapped:
    stc
.done:
    pop es
    pop ds
    popa
    ret
.invalid_pop:
    pop bx
.invalid:
    stc
    ret

fd_start:
    mov dx, FD_DOR
    xor al, al
    out dx, al
    mov bx, 4
    call fd_delay
    mov dx, FD_DOR
    mov al, 0x1c
    out dx, al
    call fd_wait_irq
    jc .error
    mov cx, 4
.drain:
    call fd_sense
    jc .error
    loop .drain
    mov dx, FD_CCR
    xor al, al
    out dx, al
    mov si, fd_specify
    mov cx, fd_specify_end-fd_specify
    call fd_send
    jc .error
    mov bx, 110
    call fd_delay
    call fd_rewind
    jnc .positioned
    ; A 765 may need a second recalibration from the end of an 80-track disk.
    call fd_rewind
    jc .error
.positioned:
    mov byte [fd_position], 0
.error:
    ret

fd_rewind:
    mov si, fd_recalibrate
    mov cx, fd_recalibrate_end-fd_recalibrate
    call fd_seek_command
    jc .done
    test ah, ah
    jnz .failed
.done:
    ret
.failed:
    stc
    ret

fd_sector:
    cmp byte [fd_operation], 0x30
    jne .geometry
    call fd_media_changed
    jc .bad
.geometry:
    mov ax, [fd_lba]
    xor dx, dx
    mov bx, FLOPPY_STORE
    div bx
    inc dl
    mov [fd_sector_id], dl
    mov [fd_eot], dl
    mov dl, al
    and dl, 1
    mov [fd_head], dl
    shl dl, 2
    mov [fd_unit], dl
    mov [fd_seek_unit], dl
    shr ax, 1
    mov [fd_cylinder], al
    cmp al, [fd_position]
    je .transfer
    mov [fd_seek_cylinder], al
    mov si, fd_seek
    mov cx, fd_seek_end-fd_seek
    call fd_seek_command
    jc .error
    cmp ah, [fd_cylinder]
    jne .bad
    mov [fd_position], ah
.transfer:
    mov byte [fd_command], 0x46
    mov bl, 0x46
    cmp byte [fd_operation], 0x30
    jne .dma
    call fd_media_changed
    jc .bad
    mov byte [fd_command], 0x45
    mov bl, 0x4a
    mov si, [fd_src_offset]
    mov di, fd_dma_buffer
    mov cx, 256
    push ds
    mov ds, [fd_src]
    rep movsw
    pop ds
    add word [fd_src_offset], 512
.dma:
    call fd_dma_setup
    mov si, fd_command
    mov cx, fd_command_end-fd_command
    call fd_send
    jc .error
    call fd_wait_irq
    jc .error
    mov di, fd_result
    mov cx, 7
.result:
    call fd_get
    jc .error
    stosb
    loop .result
    test byte [fd_result], 0xc0
    jnz .bad
    cmp word [fd_result+1], 0
    jne .bad
    cmp byte [fd_operation], 0x30
    je .ok
    mov si, fd_dma_buffer
    mov di, [fd_dst_offset]
    mov cx, 256
    push es
    mov es, [fd_dst]
    rep movsw
    pop es
    add word [fd_dst_offset], 512
.ok:
    clc
.error:
    ret
.bad:
    stc
    ret

; The same selected disk must still carry the snapshot marker before a write.
fd_check_marker:
    push word [fd_lba]
    mov word [fd_lba], FD_BOOT_SECTORS
    mov word [fd_dst], KD
    mov word [fd_dst_offset], fd_dma_buffer
    mov byte [fd_operation], 0x20
    call fd_sector
    mov byte [fd_operation], 0x30
    pop word [fd_lba]
    jc .done
    mov si, swap_signature
    mov di, fd_dma_buffer
    mov cx, swap_geometry-swap_signature
    repe cmpsb
    je .done
    stc
.done:
    ret

fd_seek_command:
    call fd_send
    jc .done
    call fd_wait_irq
    jc .done
    call fd_sense
    jc .done
    and al, 0xe0
    cmp al, 0x20
    je .done
    stc
.done:
    ret

fd_media_changed:
    mov dx, FD_DIR
    in al, dx
    add al, al
    ret

fd_tick:
    cmp byte [fd_motor_seconds], 0
    je .idle
    dec byte [fd_motor_seconds]
    jz fd_motor_off
.idle:
    ret

fd_motor_off:
    mov byte [fd_motor_seconds], 0
    mov dx, FD_DOR
    mov al, 0x0c
    out dx, al
    ret

; BL is the 8237 channel 2 mode for this transfer direction.
fd_dma_setup:
    mov al, 6
    out 0x0a, al
    xor al, al
    out 0x0c, al
    mov ax, [fd_dma_address]
    out 0x04, al
    mov al, ah
    out 0x04, al
    mov al, [fd_dma_page]
    out 0x81, al
    mov ax, 511
    out 0x05, al
    mov al, ah
    out 0x05, al
    mov al, bl
    out 0x0b, al
    mov al, 2
    out 0x0a, al
    ret

; Latch the running system PIT without changing its mode or divisor.
fd_sample_timer:
    xor al, al
    out 0x43, al
    in al, 0x40
    mov ah, al
    in al, 0x40
    xchg al, ah
    ret

fd_delay:
    call fd_sample_timer
.next:
    mov bp, ax
    call fd_sample_timer
    cmp ax, bp
    jbe .next
    dec bx
    jnz .next
    ret

fd_irq:
    push ax
    push ds
    mov ax, KD
    mov ds, ax
    mov byte [fd_interrupt], 1
    mov al, 0x20
    out 0x20, al
    pop ds
    pop ax
    iret

; Only IRQ 6 is unmasked here. The PIT keeps running for the timeout.
fd_wait_irq:
    mov byte [fd_interrupt], 0
    mov bx, 400
    call fd_sample_timer
    sti
.try:
    cmp byte [fd_interrupt], 0
    jne .ready
    mov bp, ax
    call fd_sample_timer
    cmp ax, bp
    jbe .try
    dec bx
    jnz .try
    cli
    stc
    ret
.ready:
    cli
    clc
    ret

fd_send:
    lodsb
    call fd_put
    jc .done
    loop fd_send
.done:
    ret

fd_sense:
    mov al, 8
    call fd_put
    jc .done
    call fd_get
    jc .done
    push ax
    call fd_get
    mov ah, al
    pop dx
    mov al, dl
.done:
    ret

fd_put:
    push ax
    mov ah, 0x80
    call fd_fifo_ready
    pop ax
    jc .done
    out dx, al
.done:
    ret

fd_get:
    mov ah, 0xc0
    call fd_fifo_ready
    jc .done
    in al, dx
.done:
    ret

fd_fifo_ready:
    push cx
    mov cx, 0xffff
    mov dx, FD_DATA-1
.try:
    in al, dx
    and al, 0xc0
    cmp al, ah
    je .ready
    loop .try
    stc
    pop cx
    ret
.ready:
    inc dx
    pop cx
    ret

fd_specify db 3, 0xcf, 2
fd_specify_end:
fd_recalibrate db 7, 0
fd_recalibrate_end:
fd_seek db 0x0f
fd_seek_unit db 0
fd_seek_cylinder db 0
fd_seek_end:
fd_command db 0
fd_unit db 0
fd_cylinder db 0
fd_head db 0
fd_sector_id db 0
fd_size db 2
fd_eot db 0
fd_gap db 0x1b
fd_dtl db 0xff
fd_command_end:
fd_src dw 0
fd_dst dw 0
fd_src_offset dw 0
fd_dst_offset dw 0
fd_blocks dw 0
fd_lba dw 0
fd_operation db 0
fd_position db 0
fd_dma_address dw 0
fd_dma_page db 0
fd_interrupt db 0
fd_motor_seconds db 0
fd_result times 7 db 0
fd_boot_mounted db "fd0: floppy snapshots mounted on /tmp and homes",13,10,0
fd_boot_unavailable db "fd0: floppy snapshots unavailable",13,10,0
fd_source_mounted db "fd0: read-only source catalog mounted",13,10,0
