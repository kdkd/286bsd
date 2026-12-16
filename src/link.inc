; The linker assembles an output from immutable kernel core bytes plus this
; session's clock module. Read requests expose the complete COM byte stream.
proc_kernel_link:
    cmp bx, 2*TTY_COUNT
    jae kernel_link_invalid
    mov cx, [bp+F_CX]
    test cx, cx
    jz kernel_link_invalid
    cmp cx, CLOCK_MODULE_BYTES
    ja kernel_link_invalid
    mov si, [bp+F_DX]
    mov ax, si
    add ax, cx
    jc kernel_link_invalid
    cmp ax, [user_sizes+bx]
    ja kernel_link_invalid
    imul di, bx, CLOCK_MODULE_BYTES/2
    add di, CLOCK_LINK_BASE
    mov ax, CLOCK_LINK_SEG
    mov es, ax
    mov ax, [user_alias+bx]
    push ds
    mov ds, ax
    rep movsb
    pop ds
    imul ax, bx, CLOCK_MODULE_BYTES/2
    add ax, CLOCK_LINK_BASE+CLOCK_MODULE_BYTES
    sub ax, di
    mov cx, ax
    mov al, 0x90
    rep stosb
    mov di, bx
    shr di, 1
    mov byte [linked_ready+di], 1
    jmp vfs_empty

proc_kernel_size:
    call kernel_link_status
    je kernel_link_invalid
    mov ax, IMAGE_BYTES
    jmp sys_return

kernel_link_invalid:
    jmp syscall.invalid

; ZF is set until this terminal has linked a kernel.
kernel_link_status:
    tty_slot_from di, bx
    shr di, 1
    cmp byte [linked_ready+di], 0
    ret

proc_kernel_read:
    call kernel_link_status
    je kernel_link_invalid
    mov si, [bp+F_BX]
    mov cx, [bp+F_CX]
    cmp cx, KERNEL_COPY_LIMIT
    ja kernel_link_invalid
    cmp si, IMAGE_BYTES
    ja kernel_link_invalid
    mov ax, IMAGE_BYTES
    sub ax, si
    cmp cx, ax
    jbe .range
    mov cx, ax
.range:
    mov di, [bp+F_DX]
    mov ax, di
    add ax, cx
    jc kernel_link_invalid
    cmp ax, USER_BYTES
    ja kernel_link_invalid
    mov es, [user_alias+bx]
    push cx
    mov bx, [current]
    tty_slot bx
    imul bx, bx, CLOCK_MODULE_BYTES/2
    add bx, CLOCK_LINK_BASE-CLOCK_MODULE_OFFSET
    jcxz .done
.next:
    cmp si, CLOCK_MODULE_OFFSET
    jb .core
    cmp si, CLOCK_MODULE_OFFSET+CLOCK_MODULE_BYTES
    jae .core
    push ds
    mov ax, CLOCK_LINK_SEG
    mov ds, ax
    mov al, [bx+si]
    pop ds
    jmp .byte
.core:
    call kernel_image_byte
.byte:
    stosb
    inc si
    loop .next
.done:
    pop ax
    jmp sys_return

; SI is the original COM byte offset. The saved prefix hides runtime edits.
kernel_image_byte:
    cmp si, TEMPLATE_BYTES
    jb .prefix
    mov al, [si+entry]
    ret
.prefix:
    push ds
    mov ax, TEMPLATE_SEG
    mov ds, ax
    mov al, [si]
    pop ds
    ret
