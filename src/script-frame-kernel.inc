%define SCRIPT_FRAME_BLOCKS 6   ; Two blocks per nested source.
%define RAM_SCRIPT_NEXT 6

; Keep the caller's script state in anonymous RAM objects. Each console
; owns its own stack, which survives parking a virtual console.
proc_script_frame:
    cmp bx, 2*TTY_COUNT
    jae syscall.invalid
    mov cx, [bp+F_CX]
    test cx, cx
    jz syscall.invalid
    cmp cx, FILE_CAPACITY+1
    ja syscall.invalid
    call vfs_user_span
    jc syscall.invalid
    cmp word [bp+F_BX], SCRIPT_FRAME_SAVE
    jne .restore
    cmp word [script_frame_counts+bx], SCRIPT_FRAME_BLOCKS
    jae syscall.invalid
    push cx
    push di
    mov dx, RAM_SCRIPT_MARKER
    call ram_open
    pop si
    pop cx
    jc syscall.invalid
    mov di, dx
    mov [ss:di+RAM_SIZE], cx
    mov ax, [script_frame_heads+bx]
    mov [ss:di+RAM_SCRIPT_NEXT], ax
    mov [script_frame_heads+bx], di
    inc word [script_frame_counts+bx]
    vfs_ram_address di
    push ds
    push es
    pop ds
    mov ax, STORE_SEG
    mov es, ax
    rep movsb
    pop ds
    jmp vfs_empty
.restore:
    cmp word [bp+F_BX], SCRIPT_FRAME_RESTORE
    jne syscall.invalid
    mov si, [script_frame_heads+bx]
    test si, si
    jz syscall.invalid
    cmp cx, [ss:si+RAM_SIZE]
    jne syscall.invalid
    mov ax, [ss:si+RAM_SCRIPT_NEXT]
    mov [script_frame_heads+bx], ax
    dec word [script_frame_counts+bx]
    dec word [ss:si+RAM_REFS]
    vfs_ram_address si
    push ds
    mov ax, STORE_SEG
    mov ds, ax
    rep movsb
    pop ds
    jmp vfs_empty
script_frames_release:
    mov si, [script_frame_heads+bx]
.next:
    test si, si
    jz .done
    dec word [ss:si+RAM_REFS]
    mov si, [ss:si+RAM_SCRIPT_NEXT]
    jmp .next
.done:
    mov word [script_frame_heads+bx], 0
    mov word [script_frame_counts+bx], 0
    ret

script_frame_heads times TTY_COUNT dw 0
script_frame_counts times TTY_COUNT dw 0
