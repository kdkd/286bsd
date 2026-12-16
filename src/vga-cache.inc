%define VGA_CACHE_EXPANDED_SLOTS (13*128)
%define VGA_CACHE_BANK_PORT 0x3cd

; Look for a Tseng BIOS before accessing any extended registers.
; The SpeedSTAR Plus BIOS has its own vendor string.
vga_cache_probe_rom:
    push es
    push word 0xc000
    pop es
    cmp word [es:0], 0xaa55
    jne .done
    mov di, 0x0a71
    mov si, vga_cache_diamond
    mov cx, vga_cache_diamond_end-vga_cache_diamond
    repe cmpsb
    je .diamond
    mov di, 0x75
    mov si, vga_cache_tseng
    mov cx, vga_cache_tseng_end-vga_cache_tseng
    repe cmpsb
    jne .done
    mov byte [vga_cache_adapter], 1
    jmp short .done
.diamond:
    mov byte [vga_cache_adapter], 2
.done:
    pop es
    ret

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
    mov word [vga_cache_last_slot], 63
    mov bx, 0x8000
    call .test_pair
    jne .unmap
    mov bx, 0xffff
    call .test_pair
    jne .unmap
    mov word [vga_cache_last_slot], 127
    call vga_cache_probe_banks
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

vga_cache_probe_banks:
    cmp byte [vga_cache_adapter], 1
    jb .done
    ja .measure
    ; The generic ROM signature also occurs on the ET3000. Check
    ; ET4000 CRTC 33 and restore the address bits and index immediately.
    mov dx, 0x3d4
    in al, dx
    mov bl, al
    mov al, 0x33
    out dx, al
    inc dx
    in al, dx
    mov bh, al
    xor al, 3
    mov ah, al
    out dx, al
    in al, dx
    cmp al, ah
    mov al, bh
    out dx, al
    mov dx, 0x3d4
    mov al, bl
    out dx, al
    jne .done
.measure:
    mov dx, VGA_CACHE_BANK_PORT
    in al, dx
    push ax
    xor si, si
    mov ch, 0x10
    call vga_cache_bank_test
    push di
    mov si, 0xffff
    mov ch, 0xc0
    call vga_cache_bank_test
    pop ax
    and di, ax
    pop ax
    mov dx, VGA_CACHE_BANK_PORT
    out dx, al
    cmp di, 0x0f
    je .four
    cmp di, 0x0c
    jne .done
    mov word [vga_cache_last_slot], 255
    ret
.four:
    mov word [vga_cache_last_slot], 511
    push ax
    mov si, 0x7fff
    call vga_cache_probe_planes
    jne .restore_bank
    mov si, 0xffff
    call vga_cache_probe_planes
    jne .restore_bank
    mov byte [vga_cache_expanded], 1
    mov word [vga_cache_last_slot], VGA_CACHE_EXPANDED_SLOTS-1
.restore_bank:
    pop ax
    mov dx, VGA_CACHE_BANK_PORT
    out dx, al
.done:
    ret

; Verify all plane and bank pairs before using extra planes. Probe above
; the text-cell aperture, and restore every byte even when banks alias.
vga_cache_probe_planes:
    xor bx, bx
.save:
    call vga_cache_select_pair
    mov al, [es:si]
    push ax
    inc bx
    cmp bx, 16
    jb .save
    xor bx, bx
.write:
    call vga_cache_select_pair
    mov al, bl
    or al, 0xd0
    mov [es:si], al
    inc bx
    cmp bx, 16
    jb .write
    xor bx, bx
    xor di, di
.check:
    call vga_cache_select_pair
    mov al, bl
    or al, 0xd0
    cmp [es:si], al
    jne .next
    inc di
.next:
    inc bx
    cmp bx, 16
    jb .check
.restore:
    dec bx
    call vga_cache_select_pair
    pop ax
    mov [es:si], al
    test bx, bx
    jnz .restore
    cmp di, 16
    ret

; SI is the offset in each aperture, CH the marker base. Try all four
; banks before checking any of them so an alias cannot pass both reads.
; DI returns one bit per bank that retained its marker.
vga_cache_bank_test:
    xor bx, bx
.save:
    call vga_cache_select_bank
    mov al, [es:si]
    push ax
    inc bx
    cmp bx, 4
    jb .save
    xor bx, bx
.write:
    call vga_cache_select_bank
    mov al, ch
    add al, bl
    mov [es:si], al
    inc bx
    cmp bx, 4
    jb .write
    xor bx, bx
    xor di, di
.check:
    call vga_cache_select_bank
    mov al, ch
    add al, bl
    cmp [es:si], al
    jne .next
    mov ax, 1
    mov cl, bl
    shl ax, cl
    or di, ax
.next:
    inc bx
    cmp bx, 4
    jb .check
.restore:
    dec bx
    call vga_cache_select_bank
    pop ax
    mov [es:si], al
    test bx, bx
    jnz .restore
    ret

; Select the same 64 KiB bank for both reads and writes.
vga_cache_select_bank:
    mov dx, VGA_CACHE_BANK_PORT
    mov al, bl
    shl al, 4
    or al, bl
    out dx, al
    ret

; BX encodes the plane in bits 3:2 and the bank in bits 1:0.
vga_cache_select_pair:
    push bx
    push cx
    mov bh, bl
    shr bh, 2
    and bl, 3
    call vga_cache_select_bank
    mov dx, 0x3ce
    mov al, 4
    mov ah, bh
    out dx, ax
    mov dx, 0x3c4
    mov al, 2
    mov ah, 1
    mov cl, bh
    shl ah, cl
    out dx, ax
    pop cx
    pop bx
    ret

; DX is the volume-relative sector. DI returns its direct-mapped tag offset.
; The expanded cache also returns a nonzero quotient tag in AL.
vga_cache_slot:
    cmp word [vga_cache_last_slot], 0
    je .missing
    cmp byte [vga_cache_disabled], 0
    jne .missing
    cmp byte [vga_graphics], 0
    jne .missing
    cmp word [vga_cache_last_slot], VGA_CACHE_EXPANDED_SLOTS-1
    jne .small
    push dx
    mov ax, dx
    xor dx, dx
    mov bx, VGA_CACHE_EXPANDED_SLOTS
    div bx
    inc ax
    mov di, dx
    pop dx
    jmp short .slot
.small:
    mov di, dx
    and di, [vga_cache_last_slot]
.slot:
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
    cmp word [vga_cache_last_slot], VGA_CACHE_EXPANDED_SLOTS-1
    jne .word_tag
    mov bx, di
    shr bx, 1
    cmp [vga_cache_tags+bx], al
    jmp short .check_tag
.word_tag:
    cmp [vga_cache_tags+di], dx
.check_tag:
    jne .missing
    inc word [vga_cache_hits]
    call vga_cache_map_slot
    mov si, di
    shl si, 8
    mov di, bp
    push ds
    mov ax, VIDEO_PIXELS
    mov ds, ax
    mov cx, 256
    rep movsw
    pop ds
    call vga_cache_unmap_slot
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
    cmp word [vga_cache_last_slot], VGA_CACHE_EXPANDED_SLOTS-1
    jne .word_tag
    mov bx, di
    shr bx, 1
    mov [vga_cache_tags+bx], al
    jmp short .copy
.word_tag:
    mov [vga_cache_tags+di], dx
.copy:
    call vga_cache_map_slot
    push ds
    push es
    pop ds
    mov ax, VIDEO_PIXELS
    mov es, ax
    shl di, 8
    mov cx, 256
    rep movsw
    pop ds
    call vga_cache_unmap_slot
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
    mov cx, [vga_cache_last_slot]
    inc cx
    cmp cx, VGA_CACHE_EXPANDED_SLOTS
    jne .clear
    shr cx, 1
.clear:
    xor ax, ax
    rep stosw
    pop es
    popa
    ret

; Compare full capacity, 256 KiB, or no cache from the console.
proc_vga_cache_toggle:
    test bx, bx
    jnz syscall.invalid
    cmp word [vga_cache_last_slot], 0
    je syscall.invalid
    cmp cl, 2
    jne .enable
    cmp word [vga_cache_last_slot], 511
    jb syscall.invalid
    mov word [vga_cache_last_slot], 511
    xor cl, cl
    jmp short .set
.enable:
    test cl, cl
    jnz .set
    cmp byte [vga_cache_expanded], 0
    je .set
    mov word [vga_cache_last_slot], VGA_CACHE_EXPANDED_SLOTS-1
.set:
    mov [vga_cache_disabled], cl
    call vga_cache_invalidate
    jmp proc_cf_cache

vga_cache_map_slot:
    call vga_cache_map
    cmp word [vga_cache_last_slot], 255
    jb .done
    pusha
    mov dx, VGA_CACHE_BANK_PORT
    in al, dx
    mov [vga_cache_saved_bank], al
    mov bx, di
    shr bx, 8
    cmp word [vga_cache_last_slot], VGA_CACHE_EXPANDED_SLOTS-1
    jne .bank
    mov bl, [vga_cache_pairs+bx]
    call vga_cache_select_pair
    jmp short .selected
.bank:
    cmp word [vga_cache_last_slot], 255
    jne .select
    add bl, 2                   ; The alias test validated these two selectors.
.select:
    call vga_cache_select_bank
.selected:
    popa
.done:
    ret

vga_cache_unmap_slot:
    cmp word [vga_cache_last_slot], 255
    jb vga_cache_unmap
    push ax
    push dx
    mov dx, VGA_CACHE_BANK_PORT
    mov al, [vga_cache_saved_bank]
    out dx, al
    pop dx
    pop ax
    jmp short vga_cache_unmap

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
; Plane 3 is unused by the console. Keep bank zero of planes 0 through
; 2 available for text cells and fonts.
vga_cache_pairs db 12,13,14,15,1,2,3,5,6,7,9,10,11
vga_cache_expanded_msg db "vga0: 1024 KiB banked, 832 KiB available for CF cache",13,10,0
vga_cache_adapter db 0
vga_cache_diamond db "SpeedSTAR Plus"
vga_cache_diamond_end:
vga_cache_tseng db " Tseng "
vga_cache_tseng_end:
vga_cache_msg db "VGA CF cache hits ",0
vga_cache_off_msg db "VGA CF cache disabled",13,10,0
vga_cache_size_prefix db ", capacity ",0
vga_cache_size_suffix db " KiB",13,10,0

%macro vga_cache_bss 0
vga_cache_last_slot resw 1
vga_cache_expanded resb 1
vga_cache_disabled resb 1
vga_cache_seq_index resb 1
vga_cache_gc_index resb 1
vga_cache_saved_bank resb 1
vga_cache_saved resb (vga_cache_registers_end-vga_cache_registers)/5
vga_cache_hits resw 1
vga_cache_tags resb VGA_CACHE_EXPANDED_SLOTS
%endmacro
