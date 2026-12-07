; Local-console 320x200 indexed graphics. Save the text pages and font
; data in unused VGA plane space. The glyph and palette snapshots live
; after the descriptor tables in the kernel stack segment.
%define VGA_FRAME_BYTES (VGA_WIDTH*VGA_HEIGHT)
%define VGA_SAVED_PLANE 0x8000
%define VGA_PLANE_BYTES 0x4000
%define VGA_SEQ_REGS 5
%define VGA_CRTC_REGS 25
%define VGA_GC_REGS 9
%define VGA_ATTR_REGS 21
%define VGA_REG_BYTES (1+VGA_SEQ_REGS+VGA_CRTC_REGS+VGA_GC_REGS+VGA_ATTR_REGS)
%define VGA_ATTR_MODE (1+VGA_SEQ_REGS+VGA_CRTC_REGS+VGA_GC_REGS+16)
%define VGA_TEXT_COLUMNS (VGA_WIDTH/8)

proc_vga:
    test bx, 2*TTY_COUNT-2
    jnz syscall.invalid
    test bx, bx
    jz .operation
    cmp byte [vga_worker_allowed+bx], 0
    je syscall.invalid
    cmp word [capture_on], 0
    jne syscall.invalid
.operation:
    mov ax, [bp+F_BX]
    cmp ax, VGA_ENTER
    je .enter
    cmp byte [vga_graphics], 0
    je syscall.invalid
    cmp bl, [vga_owner]
    jne syscall.invalid
    cmp ax, VGA_LEAVE
    je .leave
    cmp ax, VGA_PALETTE
    je .palette
    cmp ax, VGA_WRITE
    je .write
    cmp ax, VGA_TEXT
    je vga_draw_text
    cmp ax, VGA_MOUSE_OPEN
    je proc_vga_mouse_open
    cmp ax, VGA_MOUSE_STATE
    je proc_vga_mouse_state
    cmp ax, VGA_MOUSE_HIDE
    je proc_vga_mouse_hide
    cmp ax, VGA_MOUSE_READ
    je proc_vga_mouse_read
    cmp ax, VGA_KEY
    je .key
    cmp ax, VGA_DESK_PRESENT
    je .desk_present
    cmp ax, VGA_PRESENT
    jne syscall.invalid
.present:
    call vga_enable_display
    jmp vfs_empty
.desk_present:
    test bx, bx
    jnz syscall.invalid
    mov byte [vga_desk_refresh], 1
    call vga_desk_palette_tick
    jmp .present
.enter:
%ifdef NO_NIC
    cmp byte [vga_active], 0
    jne syscall.invalid
%endif
    call vga_enter_graphics
    jc syscall.invalid
    mov bx, [current]
    mov [vga_owner], bl
    jmp vfs_empty
.leave:
    call vga_restore
    jmp vfs_empty
.key:
    test bx, bx
    jz syscall.invalid
    call tty_take_byte
    jnc sys_return
    mov word [bp+F_AX], -1
    jmp schedule
.palette:
    mov cx, VGA_PALETTE_BYTES
    call vfs_user_span
    jc syscall.invalid
    mov si, di
    push ds
    push es
    pop ds
    mov dx, 0x3c8
    xor al, al
    out dx, al
    inc dx
.rgb:
    lodsb
    shr al, 2
    out dx, al
    loop .rgb
    pop ds
    jmp vfs_empty
.write:
    mov cx, [bp+F_CX]
    cmp cx, 512
    ja syscall.invalid
    mov ax, [bp+F_SI]
    add ax, cx
    jc syscall.invalid
    cmp ax, VGA_FRAME_BYTES
    ja syscall.invalid
    call vfs_user_span
    jc syscall.invalid
    mov si, di
    mov di, [bp+F_SI]
    push ds
    push es
    pop ds
    mov ax, VIDEO_PIXELS
    mov es, ax
    rep movsb
    pop ds
    jmp vfs_empty

vga_release_worker:
    mov byte [vga_worker_allowed+bx], 0
vga_drop_owner:
    cmp bl, [vga_owner]
    je vga_restore
    ret

vga_enter_graphics:
    cmp byte [vga_graphics], 0
    jne .bad
    mov dx, 0x3cc
    in al, dx
    cmp al, 0xff
    je .bad
    test al, 1                  ; this console uses the color VGA ports
    jz .bad
    push ds
    pop es
    mov di, vga_saved_regs
    stosb
    call vga_read_registers
    test byte [vga_saved_regs+VGA_ATTR_MODE], 1
    jz .text_mode
    call vga_enable_display
    jmp .bad
.text_mode:
    mov dx, 0x3c6
    in al, dx
    mov [vga_saved_mask], al
    inc dx
    xor al, al
    out dx, al
    mov dx, 0x3c9
    push ss
    pop es
    mov di, VGA_DAC_OFFSET
    mov cx, VGA_PALETTE_BYTES
.save_dac:
    in al, dx
    stosb
    loop .save_dac
    xor si, si
    mov di, VGA_SAVED_PLANE
    call vga_copy_planes
    call vga_copy_font
    mov si, vga_mode13
    call vga_write_registers
    mov dx, 0x3c6
    mov al, 0xff
    out dx, al
    mov ax, VIDEO_PIXELS
    mov es, ax
    xor di, di
    xor ax, ax
    mov cx, VGA_FRAME_BYTES/2
    rep stosw
    mov byte [vga_graphics], 1
    clc
    ret
.bad:
    stc
    ret

vga_restore:
    cmp byte [vga_graphics], 0
    je .done
    pusha
    push es
    call ps2_mouse_close
    mov byte [vga_mouse_visible], 0
    mov si, VGA_SAVED_PLANE
    xor di, di
    call vga_copy_planes
    mov si, vga_saved_regs
    call vga_write_registers
    mov dx, 0x3c6
    mov al, [vga_saved_mask]
    out dx, al
    mov dx, 0x3c8
    xor al, al
    out dx, al
    inc dx
    mov si, VGA_DAC_OFFSET
    mov cx, VGA_PALETTE_BYTES
.dac:
    ss lodsb
    out dx, al
    loop .dac
    call vga_enable_display
    mov byte [vga_graphics], 0
    mov byte [vga_desk_refresh], 0
    pop es
    popa
.done:
    ret

; ISA QEMU can mark the plane offset dirty while drawing the linear offset.
; Changing the desktop's unused palette entry refreshes the whole display.
vga_desk_palette_tick:
    mov dx, 0x3c8
    mov al, 255
    out dx, al
    inc dx
    inc byte [vga_desk_palette]
    mov al, [vga_desk_palette]
    and al, 63
    out dx, al
    xor al, al
    out dx, al
    out dx, al
    ret

; Use write mode 1 to copy all four plane latches on each byte access.
; Chain-4 writes touch only the first 16 KiB of a plane, leaving the backup intact.
vga_copy_planes:
    call vga_blank_display
    mov dx, 0x3d4
    mov ax, 0x0014             ; clear doubleword addressing
    out dx, ax
    mov al, 0x17
    out dx, al
    inc dx
    in al, dx
    or al, 0x40                ; byte addressing while copying planes
    out dx, al
    mov dx, 0x3c4
    mov ax, 0x0604             ; unchained, odd/even disabled
    out dx, ax
    mov ax, 0x0f02             ; enable all planes for the latch write
    out dx, ax
    mov dx, 0x3ce
    mov ax, 0x0506             ; map A0000 through AFFFF
    out dx, ax
    mov ax, 0x0105             ; write mode 1, read mode 0
    out dx, ax
    push ds
    mov ax, VIDEO_PIXELS
    mov ds, ax
    mov es, ax
    mov cx, VGA_PLANE_BYTES
    rep movsb
    pop ds
    ret

; Copy the ASCII glyphs from the saved VGA character map. Combine pairs
; of rows in the 16-scanline text font to make an eight-pixel-high cell.
vga_copy_font:
    mov dx, 0x3ce
    mov ax, 0x0204             ; read text font plane 2
    out dx, ax
    mov bl, [vga_saved_regs+4] ; sequencer character map select
    mov al, bl
    and al, 3
    and bl, 0x10
    shr bl, 2
    or bl, al
    xor bh, bh
    shl bx, 1
    mov si, [vga_font_banks+bx]
    mov dl, [vga_saved_regs+1+VGA_SEQ_REGS+9]
    and dl, 31
    push ss
    pop es
    push ds
    mov ax, VIDEO_PIXELS
    mov ds, ax
    mov di, VGA_FONT_OFFSET
    mov bx, VGA_FONT_GLYPHS
.glyph:
    push si
    mov cx, 8
.row:
    cmp dl, 8
    jb .byte
    lodsw
    or al, ah
    jmp .store
.byte:
    lodsb
.store:
    stosb
    loop .row
    pop si
    add si, 32
    dec bx
    jnz .glyph
    pop ds
    ret

vga_font_banks dw 0,0x4000,0x8000,0xc000,0x2000,0x6000,0xa000,0xe000

; Draw CX eight-pixel ASCII cells from DX at pixel offset SI. DI holds
; background in the low byte and foreground in the high byte.
vga_draw_text:
    mov cx, [bp+F_CX]
    cmp cx, VGA_TEXT_COLUMNS
    ja syscall.invalid
    test cx, cx
    jz vfs_empty
    mov ax, [bp+F_SI]
    xor dx, dx
    mov si, VGA_WIDTH
    div si
    cmp ax, VGA_HEIGHT-8
    ja syscall.invalid
    mov ax, cx
    shl ax, 3
    add ax, dx
    cmp ax, VGA_WIDTH
    ja syscall.invalid
    call vfs_user_span
    jc syscall.invalid
    mov si, di
    push ds
    push es
    push ds
    pop es
    pop ds
    mov di, vga_text_run
    push cx
    rep movsb
    pop cx
    pop ds
    mov ax, VIDEO_PIXELS
    mov es, ax
    mov di, [bp+F_SI]
    mov dx, [bp+F_DI]
    mov si, vga_text_run
.char:
    lodsb
    and ax, 0x7f
    shl ax, 3
    mov bx, ax
    add bx, VGA_FONT_OFFSET
    push cx
    push di
    mov cx, 8
.row:
    mov ah, [ss:bx]
    inc bx
    push cx
    mov cx, 8
.bit:
    shl ah, 1
    mov al, dl
    jnc .pixel
    mov al, dh
.pixel:
    stosb
    loop .bit
    pop cx
    add di, VGA_WIDTH-8
    loop .row
    pop di
    add di, 8
    pop cx
    loop .char
    jmp vfs_empty

; DI is the saved register stream after its miscellaneous output byte.
vga_read_registers:
    mov dx, 0x3c4
    mov cx, VGA_SEQ_REGS
    call vga_read_indexed
    mov dx, 0x3d4
    mov cx, VGA_CRTC_REGS
    call vga_read_indexed
    mov dx, 0x3ce
    mov cx, VGA_GC_REGS
    call vga_read_indexed
    xor bx, bx
.attr:
    mov dx, 0x3da
    in al, dx
    mov dx, 0x3c0
    mov al, bl
    out dx, al
    inc dx
    in al, dx
    stosb
    inc bl
    cmp bl, VGA_ATTR_REGS
    jb .attr
    ret

vga_read_indexed:
    xor ah, ah
.index:
    mov al, ah
    out dx, al
    inc dx
    in al, dx
    dec dx
    stosb
    inc ah
    loop .index
    ret

; SI points to a register stream. Leave the display blank until the
; palette and frame (or text pages) are ready to present.
vga_write_registers:
    mov dx, 0x3c2
    lodsb
    out dx, al
    mov dx, 0x3c4
    mov cx, VGA_SEQ_REGS
    xor bx, bx
.sequencer:
    lodsb
    cmp bl, 1
    jne .seq_value
    or al, 0x20
.seq_value:
    mov ah, al
    mov al, bl
    out dx, ax
    inc bl
    loop .sequencer
    mov dx, 0x3d4
    mov ax, 0x0011             ; unlock CRTC registers 0 through 7
    out dx, ax
    mov cx, VGA_CRTC_REGS
    call vga_write_indexed
    mov dx, 0x3ce
    mov cx, VGA_GC_REGS
    call vga_write_indexed
    xor bx, bx
.attr:
    mov dx, 0x3da
    in al, dx
    mov dx, 0x3c0
    mov al, bl
    out dx, al
    lodsb
    out dx, al
    inc bl
    cmp bl, VGA_ATTR_REGS
    jb .attr
    ret

vga_write_indexed:
    xor bx, bx
.index:
    lodsb
    mov ah, al
    mov al, bl
    out dx, ax
    inc bl
    loop .index
    ret

vga_blank_display:
    mov dx, 0x3c4
    mov al, 1
    out dx, al
    inc dx
    in al, dx
    or al, 0x20
    out dx, al
    ret

vga_enable_display:
    mov dx, 0x3da
    in al, dx
    mov dx, 0x3c0
    mov al, 0x20               ; enable attribute output
    out dx, al
    mov dx, 0x3c4
    mov al, 1
    out dx, al
    inc dx
    in al, dx
    and al, 0xdf
    out dx, al
    ret

; Standard VGA mode 13h register values, grouped by register bank.
vga_mode13:
    db 0x63
    db 0x03,0x01,0x0f,0x00,0x0e
    db 0x5f,0x4f,0x50,0x82,0x54,0x80,0xbf,0x1f,0x00,0x41
    db 0x00,0x00,0x00,0x00,0x00,0x00,0x9c,0x8e,0x8f,0x28
    db 0x40,0x96,0xb9,0xa3,0xff
    db 0x00,0x00,0x00,0x00,0x00,0x40,0x05,0x0f,0xff
    db 0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,0x41,0,0x0f,0,0
%if $-vga_mode13 != VGA_REG_BYTES
    %error VGA register table size mismatch
%endif

%macro vga_graphics_bss 0
vga_graphics resb 1
vga_owner resb 1
vga_desk_refresh resb 1
vga_desk_palette resb 1
vga_worker_allowed resb 2*PROC_COUNT
vga_saved_mask resb 1
vga_saved_regs resb VGA_REG_BYTES
vga_text_run resb VGA_TEXT_COLUMNS
vga_mouse_visible resb 1
vga_mouse_offset resw 1
vga_mouse_width resw 1
vga_mouse_height resw 1
vga_mouse_pixels resb 64
%endmacro
