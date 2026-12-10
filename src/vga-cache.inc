%define VGA_CACHE_SLOTS 64

; Plane 3 is unused for color text. Only immutable CF root sectors use it.
vga_cache_probe:
    pusha
    push es
    mov dx, 0x3cc
    in al, dx
    cmp al, 0xff
    je .done
    test al, 1
    jz .done
    call vga_cache_map
    test byte [vga_cache_saved+VGA_CACHE_MISC_INDEX], 1
    jnz .unmap                  ; Graphics mode can be using every plane.
    mov ax, VIDEO_PIXELS
    mov es, ax
    mov al, [es:0]
    mov ah, [es:VGA_CACHE_SLOTS*512-1]
    push ax
    mov byte [es:0], 0x16
    mov byte [es:VGA_CACHE_SLOTS*512-1], 0xa5
    cmp byte [es:0], 0x16
    jne .restore
    cmp byte [es:VGA_CACHE_SLOTS*512-1], 0xa5
    jne .restore
    mov byte [vga_cache_on], 1
.restore:
    pop ax
    mov [es:VGA_CACHE_SLOTS*512-1], ah
    mov [es:0], al
.unmap:
    call vga_cache_unmap
.done:
    pop es
    popa
    ret

; DX is the volume-relative sector. DI returns its direct-mapped tag offset.
vga_cache_slot:
    cmp byte [vga_cache_on], 0
    je .missing
    cmp byte [vga_graphics], 0
    jne .missing
    cmp dx, CF_ROOT_LBA
    jb .extra
    cmp dx, CF_ROOT_LBA+cf_root_sectors
    jb .root
.extra:
%if CF_ROOT_EXTRA
    cmp dx, CF_SPOOL_LBA-cf_root_extra_sectors
    jb .missing
    cmp dx, CF_SPOOL_LBA
    jae .missing
%else
    jmp .missing
%endif
.root:
    mov di, dx
    and di, VGA_CACHE_SLOTS-1
    shl di, 1
    clc
    ret
.missing:
    stc
    ret

; BX identifies the normal CF cache slot, and DX is the requested sector.
vga_cache_get:
    pusha
    push es
    call vga_cache_slot
    jc .missing
    cmp [vga_cache_tags+di], dx
    jne .missing
    inc word [vga_cache_hits]
    call vga_cache_map
    mov ax, STORE_SEG
    mov es, ax
    mov si, di
    shl si, 8
    mov di, bx
    shl di, 8
    add di, CF_DATA_CACHE
    push ds
    mov ax, VIDEO_PIXELS
    mov ds, ax
    mov cx, 256
    rep movsw
    pop ds
    call vga_cache_unmap
    clc
    jmp .done
.missing:
    stc
.done:
    pop es
    popa
    ret

vga_cache_put:
    pusha
    push es
    call vga_cache_slot
    jc .done
    mov [vga_cache_tags+di], dx
    call vga_cache_map
    mov ax, VIDEO_PIXELS
    mov es, ax
    shl di, 8
    mov si, bx
    shl si, 8
    add si, CF_DATA_CACHE
    push ds
    mov ax, STORE_SEG
    mov ds, ax
    mov cx, 256
    rep movsw
    pop ds
    call vga_cache_unmap
.done:
    pop es
    popa
    ret

vga_cache_invalidate:
    pusha
    push es
    push ds
    pop es
    mov di, vga_cache_tags
    mov cx, VGA_CACHE_SLOTS
    xor ax, ax
    rep stosw
    pop es
    popa
    ret

vga_cache_map:
    pusha
    mov dx, 0x3c4
    in al, dx
    mov [vga_cache_seq_index], al
    mov dx, 0x3ce
    in al, dx
    mov [vga_cache_gc_index], al
    mov si, vga_cache_registers
    mov di, vga_cache_saved
    mov cx, (vga_cache_registers_end-vga_cache_registers)/5
.next:
    lodsw
    mov dx, ax
    lodsb
    out dx, al
    inc dx
    in al, dx
    mov [di], al
    inc di
    and al, [si]
    or al, [si+1]
    out dx, al
    add si, 2
    loop .next
    popa
    ret

vga_cache_unmap:
    pusha
    mov si, vga_cache_registers
    mov di, vga_cache_saved
    mov cx, (vga_cache_registers_end-vga_cache_registers)/5
.next:
    lodsw
    mov dx, ax
    lodsb
    out dx, al
    inc dx
    mov al, [di]
    out dx, al
    inc di
    add si, 2
    loop .next
    mov dx, 0x3c4
    mov al, [vga_cache_seq_index]
    out dx, al
    mov dx, 0x3ce
    mov al, [vga_cache_gc_index]
    out dx, al
    popa
    ret

vga_cache_registers:
    dw 0x3c4
    db 2, 0xf0, 8             ; Write plane 3.
    dw 0x3c4
    db 4, 0xf7, 4             ; Sequential host memory access.
    dw 0x3ce
    db 1, 0, 0                ; Disable host set/reset.
    dw 0x3ce
    db 3, 0, 0                ; No data rotate or logical operation.
    dw 0x3ce
    db 4, 0xfc, 3             ; Read plane 3.
    dw 0x3ce
    db 5, 0xe4, 0             ; Read and write mode zero.
VGA_CACHE_MISC_INDEX equ ($-vga_cache_registers)/5
    dw 0x3ce
    db 6, 0xf1, 4             ; Map A0000 through AFFFF.
    dw 0x3ce
    db 8, 0, 255              ; Write every data bit.
vga_cache_registers_end:
vga_cache_msg db "VGA CF cache hits ",0

%macro vga_cache_bss 0
vga_cache_on resb 1
vga_cache_seq_index resb 1
vga_cache_gc_index resb 1
vga_cache_saved resb (vga_cache_registers_end-vga_cache_registers)/5
vga_cache_hits resw 1
vga_cache_tags resw VGA_CACHE_SLOTS
%endmacro
