%define ASM_DISK_SYMBOL_BUCKETS 32
%define ASM_DISK_SYMBOL_FIRST 0x100
%define ASM_DISK_SYMBOL_END (SPOOL_WORK_EXTENTS*256)
; The `-L` overlay and its sector buffer occupy the idle RAM symbol space.
%define ASM_DISK_SYMBOL_PAGE (CF_AS_STORAGE_ADDR+CF_AS_STORAGE_BYTES)
%define ASM_DISK_SYMBOL_LINK ASM_DISK_SYMBOL_PAGE
%define ASM_DISK_SYMBOL_ROOM (ASM_DISK_SYMBOL_PAGE+1)
%define ASM_DISK_SYMBOL_RECORDS (ASM_DISK_SYMBOL_PAGE+3)

asm_disk_symbols_begin:
    mov byte [U(asm_disk_symbols)], 1
    mov di, U(asm_disk_symbol_heads)
    xor ax, ax
    mov [U(asm_disk_symbol_count)], al
    mov [U(asm_disk_symbol_cached)], al
    mov cx, ASM_DISK_SYMBOL_BUCKETS/2
    rep stosw
    mov ax, U(asm_pp_store)
    mov dx, U(asm_pp_store)+512
    cmp word [U(asm_output_base)], 0
    jne .ready
    mov word [U(asm_macro_base)], U(asm_raw_symbols)
    mov byte [U(asm_macro_limit)], ASM_MACRO_DISK_LIMIT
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
    mov al, [bx]
.page:
    test al, al
    jz .missing
    call asm_disk_symbol_read
    jc .done
    mov di, ASM_DISK_SYMBOL_RECORDS
    mov dx, [ASM_DISK_SYMBOL_ROOM]
    call asm_match_symbols
    jnc .done
    mov al, [ASM_DISK_SYMBOL_LINK]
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
    mov [U(asm_disk_symbol_head)], bx
    mov al, [bx]
    test al, al
    jz .allocate
    call asm_disk_symbol_read
    jc .done
    mov di, [ASM_DISK_SYMBOL_ROOM]
    mov ax, di
    add ax, [bp+8]
    add ax, ASM_SYMBOL_NAME
    cmp ax, ASM_DISK_SYMBOL_PAGE+512
    jbe .append
.allocate:
    mov al, [U(asm_disk_symbol_count)]
    cmp al, (SPOOL_WORK_EXTENTS-1)*SPOOL_WORK_PAGES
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
    mov di, ASM_DISK_SYMBOL_PAGE
    mov cx, 512/2
    xor ax, ax
    rep stosw
    mov bx, [U(asm_disk_symbol_head)]
    mov al, [bx]
    mov [ASM_DISK_SYMBOL_LINK], al
    mov di, ASM_DISK_SYMBOL_RECORDS
.append:
    mov ax, [bp+14]
    stosw
    mov ax, [bp+10]
    mov cx, [bp+8]
    or al, cl
    stosb
    mov si, [bp+2]
    rep movsb
    mov [ASM_DISK_SYMBOL_ROOM], di
    mov cx, SPOOL_WORK_WRITE
    call asm_disk_symbol_transfer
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
    cmp al, [U(asm_disk_symbol_cached)]
    je .cached
    dec al
    mov [U(asm_disk_symbol_page)], al
    push si
    mov cx, SPOOL_WORK_READ
    call asm_disk_symbol_transfer
    pop si
    ret
.cached:
    clc
    ret

asm_disk_symbol_transfer:
    call asm_disk_symbol_sector
    mov dx, ASM_DISK_SYMBOL_PAGE
    sys SYS_SPOOL_DIRECTORY
    test ax, ax
    jnz .failed
    mov al, [U(asm_disk_symbol_page)]
    inc al
    mov [U(asm_disk_symbol_cached)], al
    clc
    ret
.failed:
    mov byte [U(asm_disk_symbol_cached)], 0
    mov byte [U(asm_spill_failed)], 1
    stc
    ret

asm_disk_symbol_bucket:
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
    and bl, ASM_DISK_SYMBOL_BUCKETS-1
    add bx, U(asm_disk_symbol_heads)
    pop si
    ret

asm_disk_symbol_sector:
    mov bl, [U(asm_disk_symbol_page)]
    mov bh, bl
    shr bh, 6
    add bh, ASM_DISK_SYMBOL_FIRST/256
    and bl, SPOOL_WORK_PAGES-1
    ret

asm_disk_symbol_count db 0
asm_disk_symbol_page db 0
asm_disk_symbol_cached db 0
asm_disk_symbol_head dw 0
asm_disk_symbol_heads times ASM_DISK_SYMBOL_BUCKETS db 0
asm_disk_symbols_error db "as: CF label workspace exhausted at line ",0

; Keep the instruction size fixed on both passes. The inverse condition
; skips a near jump on a 286, which has only short conditional branches.
asm_disk_branch_short:
    push dx
    call skip_spaces
    mov bx, U(native_short)
    call asm_prefix
    pop dx
    ret

asm_disk_long_condition:
    call asm_disk_branch_short
    jnc asm_native_branch
    push dx
    call asm_native_value
    pop dx
    jc asm_invalid
    call asm_end_line
    jc asm_invalid
    sub ax, [U(asm_line_address)]
    sub ax, 5
    push ax
    xor dl, 1
    mov al, dl
    mov ah, 3
    call asm_word
    jmp asm_disk_long_jump

; Keep the CX update and flags of the original instruction. The short
; jump skips the near jump on the fall-through path.
asm_disk_long_loop:
    call asm_disk_branch_short
    jnc asm_native_branch
    push dx
    call asm_native_value
    pop dx
    jc asm_invalid
    call asm_end_line
    jc asm_invalid
    sub ax, [U(asm_line_address)]
    sub ax, 7
    push ax
    mov al, dl
    mov ah, 2
    call asm_word
    jc asm_disk_long_jump
    mov ax, 0x03eb
    call asm_word

asm_disk_long_jump:
    pop ax
    jc asm_invalid
    push ax
    mov al, 0xe9
    call asm_byte
    pop ax
    jc asm_invalid
    jmp asm_word
