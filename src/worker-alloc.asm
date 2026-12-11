; Each block begins with its even size, including the header word.
; The low bit marks allocated blocks. The break lives outside text.
allocator:
.allocate:
    push bp
    mov bp, sp
    mov dx, [bp+4]
    ; Include the header and round the block size up to an even number.
    add dx, 3
    jc .no_space
    and dx, -2
    cmp dx, 4
    jb .no_space
    cmp dx, WORKER_HEAP_BYTES-WORKER_BYTES
    ja .no_space
    call .bounds
    jne .no_space
.search:
    cmp si, di
    jb .inspect
    xor cx, cx
    jmp .grow
.inspect:
    call .next_block
    jc .no_space
    test byte [si], 1
    jnz .skip
    cmp cx, dx
    jae .split
    cmp bx, di
    jne .skip
    sub dx, cx                 ; extend the free block at the break
    jmp .grow
.split:
    sub cx, dx
    cmp cx, 4
    jb .take
    mov bx, si
    add bx, dx
    mov [bx], cx
    mov [si], dx
.take:
    or byte [si], 1
    lea ax, [si+2]
    jmp .return
.skip:
    mov si, bx
    jmp .search
.grow:
    mov bx, dx
    call .grow_space
    cmp ax, di
    jne .no_space
    add di, dx
    mov [WORKER_ALLOC_END], di
    add dx, cx
    or dx, 1
    mov [si], dx
    lea ax, [si+2]
    jmp .return
.no_space:
    xor ax, ax
.return:
    pop bp
    ret 2

.release:
    push bp
    mov bp, sp
    mov dx, [bp+4]
    test dx, dx
    jz .done
    sub dx, 2
    call .bounds
    jne .done
    xor ax, ax
.locate:
    cmp si, di
    jae .done
    call .next_block
    jc .done
    cmp si, dx
    je .found
    ja .done
    xor ax, ax
    test byte [si], 1
    jnz .advance
    mov ax, si
.advance:
    mov si, bx
    jmp .locate
.found:
    test byte [si], 1
    jz .done
    mov [si], cx
    cmp bx, di
    jae .previous
    test byte [bx], 1
    jnz .previous
    push si
    mov si, bx
    call .next_block
    pop si
    jc .previous
    add [si], cx
.previous:
    test ax, ax
    jz .done
    mov bx, ax
    mov cx, [si]
    add [bx], cx
.done:
    xor ax, ax
    pop bp
    ret 2

; A raw change to the break can invalidate the allocator's block list.
.bounds:
    xor bx, bx
    sys SYS_SBRK
    mov di, ax
    mov si, WORKER_BYTES
    mov bx, [WORKER_ALLOC_END]
    test bx, bx
    jnz .check_break
    mov bx, si
.check_break:
    cmp ax, bx
    ret

; Grow by the unsigned block size in BX. sbrk takes a signed increment.
.grow_space:
    test bh, 0x80
    jnz .grow_large
    sys SYS_SBRK
    ret
.grow_large:
    mov ax, di
    add ax, bx
    jc .grow_invalid
    cmp ax, WORKER_HEAP_BYTES
    ja .grow_invalid
    push bx
    mov bx, 0x7ffe
    sys SYS_SBRK
    cmp ax, di
    jne .grow_done
    pop bx
    push bx
    sub bx, 0x7ffe
    sys SYS_SBRK
    cmp ax, -1
    je .grow_undo
    mov ax, di
.grow_done:
    pop bx
    ret
.grow_undo:
    mov bx, -0x7ffe
    sys SYS_SBRK
    pop bx
.grow_invalid:
    mov ax, -1
    ret

; SI is the current header, DI the break. Return its size and successor.
.next_block:
    mov cx, [si]
    and cx, -2
    cmp cx, 4
    jb .invalid
    mov bx, si
    add bx, cx
    jc .invalid
    cmp bx, di
    ja .invalid
    clc
    ret
.invalid:
    stc
    ret

.calloc_entry:
    push bp
    mov bp, sp
    mov ax, [bp+4]
    mul word [bp+6]
    test dx, dx
    jnz .calloc_failure
    push ax
    push ax
    call .allocate
    pop cx
    test ax, ax
    jz .calloc_return
    mov di, ax
    push ax
    xor ax, ax
    rep stosb
    pop ax
    jmp .calloc_return
.calloc_failure:
    xor ax, ax
.calloc_return:
    pop bp
    ret 4

.reallocate:
    push bp
    mov bp, sp
    mov dx, [bp+4]
    cmp word [bp+6], 0
    je .new
    test dx, dx
    jz .release_original
    call .bounds
    jne .extended_failure
    mov si, [bp+6]
    cmp si, WORKER_BYTES+2
    jb .extended_failure
    sub si, 2
    cmp si, di
    jae .extended_failure
    call .next_block
    jc .extended_failure
    test byte [si], 1
    jz .extended_failure
    sub cx, 2
    cmp dx, cx
    ja .regrow

.shrink:
    ; Publish an allocated remainder and let free merge it with its neighbor.
    mov bx, dx
    add bx, 3
    and bx, -2
    add cx, 2
    sub cx, bx
    lea ax, [si+2]
    cmp cx, 4
    jb .return_pair
    mov di, si
    add di, bx
    or bx, 1
    or cx, 1
    mov [si], bx
    mov [di], cx
    add di, 2
    push ax
    push di
    call .release
    pop ax
    jmp .return_pair

.regrow:
    cmp dx, WORKER_HEAP_BYTES-WORKER_BYTES-2
    ja .extended_failure
    cmp bx, di
    je .grow_at_break
    test byte [bx], 1
    jnz .move
    mov ax, [bx]
    cmp ax, 4
    jb .extended_failure
    push di
    sub di, bx
    cmp ax, di
    pop di
    ja .extended_failure
    push cx
    add cx, ax
    cmp dx, cx
    ja .check_tail
    add sp, 2
    add [si], ax
    jmp .shrink
.check_tail:
    add bx, ax
    cmp bx, di
    jne .restore_move
    add sp, 2

    ; Extend a block at the break without moving or duplicating its data.
.grow_at_break:
    mov bx, dx
    sub bx, cx
    inc bx
    and bx, -2
    call .grow_space
    cmp ax, di
    jne .extended_failure
    add di, bx
    mov [WORKER_ALLOC_END], di
    add dx, 3
    and dx, -2
    or dx, 1
    mov [si], dx
    lea ax, [si+2]
    jmp .return_pair

.restore_move:
    pop cx
.move:
    push cx
    push dx
    call .allocate
    pop cx
    test ax, ax
    jz .return_pair
    mov si, [bp+6]
    mov di, ax
    rep movsb
    push ax
    push word [bp+6]
    call .release
    pop ax
    jmp .return_pair

.new:
    push dx
    call .allocate
    jmp .return_pair
.release_original:
    push word [bp+6]
    call .release
.extended_failure:
    xor ax, ax
.return_pair:
    pop bp
    ret 4
