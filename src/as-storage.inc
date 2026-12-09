%define ASM_SPILL_BUCKETS 32
%define ASM_SPILL_SLOT (ASM_PP_NAME+ASM_PP_NAME_BYTES+1)
%define ASM_SPILL_SLOTS ((512-2)/ASM_SPILL_SLOT)

; Each bucket is a chain of pages with 14 numeric definition slots.
; Its pointer is one greater than the page number, with zero for no page.
asm_spill_reset:
    pusha
    xor bx, bx
    mov cx, SPOOL_WORK_CLOSE
    sys SYS_SPOOL_DIRECTORY
    xor ax, ax
    mov word [U(asm_spill_pages)], ax
    mov byte [U(asm_spill_failed)], al
    mov di, U(asm_spill_heads)
    mov cx, ASM_SPILL_BUCKETS/2
    rep stosw
    popa
    ret

asm_spill_lookup:
    push di
    call asm_spill_find
    jc .missing
    add sp, 2
    clc
    ret
.missing:
    pop di
    ret

asm_spill_fallback:
    cmp dl, ASM_PP_EXPRESSION
    jae asm_pp_full
    call asm_spill_add
    jc asm_pp_full
    ret

; The main table keeps text definitions so their packed value buffers
; can move without changing any pointers on disk.
asm_spill_replace:
    pop ax
    pop si
    cmp dl, ASM_PP_EXPRESSION
    jae .promote
    mov [di+ASM_PP_NUMBER], ax
    mov [di+ASM_PP_HAS_NUMBER], dl
    jmp asm_spill_write
.promote:
    push ax
    call asm_spill_remove
    pop ax
    jc asm_invalid
    jmp asm_pp_record

asm_spill_find:
    push bx
    push cx
    push dx
    call asm_spill_bucket
    mov al, [bx]
.page:
    test al, al
    jz .missing
    call asm_spill_read
    jc .missing
    mov di, U(root_buffer_a)+2
    mov cx, ASM_SPILL_SLOTS
.slot:
    cmp byte [di+ASM_PP_NAME], 0
    je .next
    add di, ASM_PP_NAME
    call same
    lea di, [di-ASM_PP_NAME]
    je .found
.next:
    add di, ASM_SPILL_SLOT
    loop .slot
    mov al, [U(root_buffer_a)]
    jmp .page
.missing:
    stc
    jmp .done
.found:
    clc
.done:
    pop dx
    pop cx
    pop bx
    ret

; AX and DL contain the value and type of a new flag or number.
asm_spill_add:
    pusha
    mov bp, sp
    mov si, U(asm_pp_ident)
    call asm_spill_bucket
    mov [U(asm_spill_selected)], bx
    mov al, [bx]
.page:
    test al, al
    jz .new
    call asm_spill_read
    jc .done
    mov di, U(root_buffer_a)+2
    mov cx, ASM_SPILL_SLOTS
.slot:
    cmp byte [di+ASM_PP_NAME], 0
    je .record
    add di, ASM_SPILL_SLOT
    loop .slot
    mov al, [U(root_buffer_a)]
    jmp .page
.new:
    mov bx, [U(asm_spill_pages)]
    cmp bx, SPOOL_EXTENT_SECTORS
    jae .full
    test bx, bx
    jnz .initialize
    xor bx, bx
    mov cx, SPOOL_WORK_OPEN
    sys SYS_SPOOL_DIRECTORY
    test ax, ax
    jnz .full
.initialize:
    mov [U(asm_spill_page)], bl
    xor ax, ax
    mov di, U(root_buffer_a)
    mov cx, 512/2
    rep stosw
    mov bx, [U(asm_spill_selected)]
    mov al, [bx]
    mov [U(root_buffer_a)], al
    mov di, U(root_buffer_a)+2
.record:
    mov ax, [bp+14]
    mov [di+ASM_PP_NUMBER], ax
    mov ax, [bp+10]
    mov [di+ASM_PP_HAS_NUMBER], al
    add di, ASM_PP_NAME
    mov si, U(asm_pp_ident)
    call copy_string
    call asm_spill_write
    jc .done
    xor ax, ax
    mov al, [U(asm_spill_page)]
    cmp ax, [U(asm_spill_pages)]
    jb .success
    inc ax
    mov [U(asm_spill_pages)], ax
    mov bx, [U(asm_spill_selected)]
    mov [bx], al
.success:
    clc
    jmp .done
.full:
    stc
.done:
    popa
    ret

asm_spill_remove:
    mov byte [di+ASM_PP_NAME], 0
    jmp asm_spill_write

asm_spill_read:
    dec al
    mov [U(asm_spill_page)], al
    push si
    mov cx, SPOOL_WORK_READ
    call asm_spill_transfer
    pop si
    ret

asm_spill_write:
    pusha
    mov cx, SPOOL_WORK_WRITE
    call asm_spill_transfer
    popa
    ret

asm_spill_transfer:
    xor bx, bx
    mov bl, [U(asm_spill_page)]
    mov dx, U(root_buffer_a)
    sys SYS_SPOOL_DIRECTORY
    test ax, ax
    jz .success
    mov byte [U(asm_spill_failed)], 1
    stc
.success:
    ret

asm_spill_bucket:
    push si
    xor bx, bx
.byte:
    lodsb
    test al, al
    jz .done
    rol bl, 1
    xor bl, al
    jmp .byte
.done:
    and bl, ASM_SPILL_BUCKETS-1
    add bx, U(asm_spill_heads)
    pop si
    ret

asm_spill_heads times ASM_SPILL_BUCKETS db 0
asm_spill_pages dw 0
asm_spill_selected dw 0
asm_spill_page db 0
asm_spill_failed db 0
