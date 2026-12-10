%define VGA_CACHE_SLOTS 128

; Plane 3 is unused for color text. Cache only read-only root and source sectors.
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
    mov bx, 0x4000
    call .test_pair
    jne .unmap
    mov bx, 0x7fff
    call .test_pair
    jne .unmap
    mov word [vga_cache_mask], 63
    mov bx, 0x8000
    call .test_pair
    jne .unmap
    mov bx, 0xffff
    call .test_pair
    jne .unmap
    mov word [vga_cache_mask], VGA_CACHE_SLOTS-1
.unmap:
    call vga_cache_unmap
.done:
    pop es
    popa
    ret

; Both offsets must hold distinct values. Restore the original bytes
; with MOV so the result remains in ZF even on an aliased aperture.
.test_pair:
    mov al, [es:0]
    mov ah, [es:bx]
    push ax
    mov byte [es:0], 0x16
    mov byte [es:bx], 0xa5
    cmp byte [es:0], 0x16
    jne .restore
    cmp byte [es:bx], 0xa5
.restore:
    pop ax
    mov [es:bx], ah
    mov [es:0], al
    ret

; DX is the read-only root sector and BX the target data cache index.
vga_root_cache_get:
    push ax
    xor al, al
    jmp short vga_root_cache_put.transfer

vga_root_cache_put:
    push ax
    mov al, 1
.transfer:
    cmp dx, CF_ROOT_LBA
    jb .extra
    cmp dx, CF_ROOT_LBA+cf_root_sectors
    jb .root
.extra:
%if CF_ROOT_EXTRA
    cmp dx, CF_SPOOL_LBA-cf_root_extra_sectors
    jb .bad
    cmp dx, CF_SPOOL_LBA
    jae .bad
%else
    jmp .bad
%endif
.root:
    push es
    push di
    push cx
    mov cx, STORE_SEG
    mov es, cx
    mov di, bx
    shl di, 8
    add di, CF_DATA_CACHE
    test al, al
    jnz .put
    call vga_cache_get
    jmp .restore
.put:
    call vga_cache_put
.restore:
    pop cx
    pop di
    pop es
    pop ax
    ret
.bad:
    pop ax
    stc
    ret

; DX is the volume-relative sector. DI returns its direct-mapped tag offset.
vga_cache_slot:
    cmp word [vga_cache_mask], 0
    je .missing
    cmp byte [vga_graphics], 0
    jne .missing
    mov di, dx
    and di, [vga_cache_mask]
    shl di, 1
    clc
    ret
.missing:
    stc
    ret

; Copy one cached sector to ES:DI or report a miss with carry set.
vga_cache_get:
    pusha
    mov bp, di
    call vga_cache_slot
    jc .missing
    cmp [vga_cache_tags+di], dx
    jne .missing
    inc word [vga_cache_hits]
    call vga_cache_map
    mov si, di
    shl si, 8
    mov di, bp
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
    popa
    ret

; Store one sector from ES:DI.
vga_cache_put:
    pusha
    push es
    mov si, di
    call vga_cache_slot
    jc .done
    mov [vga_cache_tags+di], dx
    call vga_cache_map
    push ds
    push es
    pop ds
    mov ax, VIDEO_PIXELS
    mov es, ax
    shl di, 8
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
vga_cache_size_prefix db ", capacity ",0
vga_cache_size_suffix db " KiB",13,10,0

%macro vga_cache_bss 0
vga_cache_mask resw 1
vga_cache_seq_index resb 1
vga_cache_gc_index resb 1
vga_cache_saved resb (vga_cache_registers_end-vga_cache_registers)/5
vga_cache_hits resw 1
vga_cache_tags resw VGA_CACHE_SLOTS
%endmacro
