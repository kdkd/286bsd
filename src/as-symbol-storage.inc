%define ASM_DISK_SYMBOL_BUCKETS 64
; Bucket heads and cache tags use page number plus one, with zero empty.
%define ASM_DISK_SYMBOL_PAGES 255
%define ASM_DISK_SYMBOL_FIRST 0x100
%define ASM_DISK_SYMBOL_END (SPOOL_WORK_EXTENTS*256)
%define ASM_DISK_SYMBOL_LINK 0
%define ASM_DISK_SYMBOL_ROOM 1
%define ASM_DISK_SYMBOL_RECORDS 3
asm_disk_symbol_filter equ U(executable)+ASM_SYMBOL_CACHE_SLOTS*512

asm_disk_symbols_begin:
    mov byte [U(asm_disk_symbols)], 1
    mov di, U(asm_disk_symbol_heads)
    xor ax, ax
    mov [U(asm_disk_symbol_count)], al
    mov cx, (ASM_DISK_SYMBOL_BUCKETS+ASM_SYMBOL_CACHE_SLOTS)/2
    rep stosw
    mov di, asm_disk_symbol_filter
    mov cx, ASM_SYMBOL_FILTER_BYTES/2
    rep stosw
    mov ax, U(asm_pp_store)
    mov dx, U(asm_pp_store)+512
    cmp word [U(asm_output_base)], 0
    jne .ready
    mov word [U(asm_macro_base)], U(asm_raw_symbols)
    mov word [U(asm_macro_limit)], ASM_RELAX_OUTPUT
    mov ax, U(asm_macros)
    mov dx, U(asm_pp_store)
.ready:
    mov [U(asm_pp_base)], dx
    mov [U(asm_pp_large_text)], ax
    add ax, 512
    mov [U(asm_pp_large_limit)], ax
    ret

asm_disk_symbols_end:
    xor bx, bx
.close:
    mov cx, SPOOL_WORK_CLOSE
    sys SYS_SPOOL_DIRECTORY
    add bx, 256
    cmp bx, ASM_DISK_SYMBOL_END
    jb .close
    mov byte [U(asm_disk_symbols)], 0
    ret

; Preserve the caller's name and registers used by the expression parser.
; Match records have the same shape as the in-memory symbol table.
asm_disk_symbol_find:
    push bx
    push cx
    push dx
    call asm_disk_symbol_bucket
    test [di], al
    jz .missing
    mov al, [bx]
.page:
    test al, al
    jz .missing
    call asm_disk_symbol_read
    jc .done
    lea di, [bx+ASM_DISK_SYMBOL_RECORDS]
    mov dx, [bx+ASM_DISK_SYMBOL_ROOM]
    add dx, bx
    call asm_match_symbols
    jnc .done
    mov al, [bx+ASM_DISK_SYMBOL_LINK]
    jmp .page
.missing:
    stc
.done:
    pop dx
    pop cx
    pop bx
    ret

; Save a known unique name of length BX with its value (AX) and tag (DL).
asm_disk_symbol_add:
    pusha
    mov bp, sp
    cmp byte [U(asm_spill_failed)], 0
    jne .failed
    call asm_disk_symbol_bucket
    or [di], al
    mov [U(asm_disk_symbol_head)], bx
    mov al, [bx]
    test al, al
    jz .allocate
    call asm_disk_symbol_read
    jc .done
    mov ax, [bx+ASM_DISK_SYMBOL_ROOM]
    mov di, bx
    add di, ax
    add ax, [bp+8]
    add ax, ASM_SYMBOL_NAME
    cmp ax, 512
    jbe .append
.allocate:
    mov al, [U(asm_disk_symbol_count)]
    cmp al, ASM_DISK_SYMBOL_PAGES
    jae .failed
    mov [U(asm_disk_symbol_page)], al
    call asm_disk_symbol_sector
    test bl, bl
    jnz .initialize
    mov cx, SPOOL_WORK_OPEN
    sys SYS_SPOOL_DIRECTORY
    test ax, ax
    jnz .failed
.initialize:
    call asm_disk_symbol_slot
    mov di, bx
    mov cx, 512/2
    xor ax, ax
    rep stosw
    mov si, [U(asm_disk_symbol_head)]
    mov al, [si]
    mov [bx+ASM_DISK_SYMBOL_LINK], al
    lea di, [bx+ASM_DISK_SYMBOL_RECORDS]
.append:
    mov ax, [bp+14]
    stosw
    mov ax, [bp+10]
    mov cx, [bp+8]
    or al, cl
    stosb
    mov si, [bp+2]
    rep movsb
    mov ax, di
    sub ax, bx
    mov [bx+ASM_DISK_SYMBOL_ROOM], ax
    mov cx, SPOOL_WORK_WRITE
    call asm_disk_symbol_write
    jc .done
    mov al, [U(asm_disk_symbol_page)]
    cmp al, [U(asm_disk_symbol_count)]
    jb .stored
    inc al
    mov [U(asm_disk_symbol_count)], al
    mov bx, [U(asm_disk_symbol_head)]
    mov [bx], al
.stored:
    clc
    jmp .done
.failed:
    mov word [U(asm_error_text)], U(asm_disk_symbols_error)
    stc
.done:
    popa
    ret

asm_disk_symbol_read:
    dec al
    mov [U(asm_disk_symbol_page)], al
    call asm_disk_symbol_slot
    cmp al, [di]
    je .cached
    mov cx, SPOOL_WORK_READ
    jmp short asm_disk_symbol_transfer
.cached:
    clc
    ret

; The C compiler's output buffer is idle during assembly. A cached page
; holds relative record offsets so it can occupy any slot in that buffer.
asm_disk_symbol_slot:
    xor bx, bx
    mov al, [U(asm_disk_symbol_page)]
    mov bl, al
    and bl, ASM_SYMBOL_CACHE_SLOTS-1
    lea di, [bx+U(asm_disk_symbol_tags)]
    shl bx, 9
    add bx, U(executable)
    inc al
    ret

asm_disk_symbol_write:
    call asm_disk_symbol_slot
asm_disk_symbol_transfer:
    mov dx, bx
    call asm_disk_symbol_sector
    sys SYS_SPOOL_DIRECTORY
    mov bx, dx
    test ax, ax
    jnz .failed
    mov al, [U(asm_disk_symbol_page)]
    inc al
    mov [di], al
    clc
    ret
.failed:
    mov byte [di], 0
    mov byte [U(asm_spill_failed)], 1
    stc
    ret

; Skip searching temporary label pages when their name hash has not
; been added. Collisions still go through the exact name comparison.
asm_disk_symbol_bucket:
    push si
    xor bx, bx
.byte:
    lodsb
    test al, al
    jz .done
    rol bx, 3
    xor bl, al
    jmp .byte
.done:
    mov di, bx
    shr di, 3
    and di, ASM_SYMBOL_FILTER_BYTES-1
    add di, asm_disk_symbol_filter
    mov cl, bl
    and cl, 7
    mov al, 1
    shl al, cl
    and bx, ASM_DISK_SYMBOL_BUCKETS-1
    add bx, U(asm_disk_symbol_heads)
    pop si
    ret

asm_disk_symbol_sector:
    mov bl, [U(asm_disk_symbol_page)]
    mov bh, bl
    shr bh, 7
    add bh, ASM_DISK_SYMBOL_FIRST/256
    and bl, SPOOL_EXTENT_SECTORS-1
    ret

asm_disk_symbol_count db 0
asm_disk_symbol_page db 0
asm_disk_symbol_head dw 0
asm_disk_symbol_heads times ASM_DISK_SYMBOL_BUCKETS db 0
asm_disk_symbol_tags times ASM_SYMBOL_CACHE_SLOTS db 0
asm_disk_symbols_error db "as: CF label workspace exhausted at line ",0
