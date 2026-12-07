; The linker assembles an output from immutable kernel core bytes plus this
; session's clock module. Read requests expose the complete COM byte stream.
proc_kernel_link:
    cmp bx, 2*TTY_COUNT
    jae syscall.invalid
    mov cx, [bp+F_CX]
    test cx, cx
    jz syscall.invalid
    cmp cx, CLOCK_MODULE_BYTES
    ja syscall.invalid
    mov si, [bp+F_DX]
    mov ax, si
    add ax, cx
    jc syscall.invalid
    cmp ax, [user_sizes+bx]
    ja syscall.invalid
    imul di, bx, CLOCK_MODULE_BYTES/2
    add di, CLOCK_STORE_OFFSET
    mov ax, STORE_SEG
    mov es, ax
    mov ax, [user_alias+bx]
    push ds
    mov ds, ax
    rep movsb
    pop ds
    imul ax, bx, CLOCK_MODULE_BYTES/2
    add ax, CLOCK_STORE_OFFSET+CLOCK_MODULE_BYTES
    sub ax, di
    mov cx, ax
    mov al, 0x90
    rep stosb
    mov di, bx
    shr di, 1
    mov byte [linked_ready+di], 1
    xor ax, ax
    jmp sys_return

proc_kernel_size:
    mov di, bx
    and di, 2*TTY_COUNT-2
    shr di, 1
    cmp byte [linked_ready+di], 0
    je syscall.invalid
    mov ax, IMAGE_BYTES
    jmp sys_return

proc_kernel_read:
    mov di, bx
    and di, 2*TTY_COUNT-2
    shr di, 1
    cmp byte [linked_ready+di], 0
    je syscall.invalid
    mov si, [bp+F_BX]
    mov cx, [bp+F_CX]
    cmp cx, KERNEL_COPY_LIMIT
    ja syscall.invalid
    cmp si, IMAGE_BYTES
    ja syscall.invalid
    mov ax, IMAGE_BYTES
    sub ax, si
    cmp cx, ax
    jbe .range
    mov cx, ax
.range:
    mov di, [bp+F_DX]
    mov ax, di
    add ax, cx
    jc syscall.invalid
    cmp ax, USER_BYTES
    ja syscall.invalid
    mov es, [user_alias+bx]
    push cx
    mov bx, [current]
    and bx, 2*TTY_COUNT-2
    imul bx, bx, CLOCK_MODULE_BYTES/2
    add bx, CLOCK_STORE_OFFSET-CLOCK_MODULE_OFFSET
    jcxz .done
.next:
    cmp si, CLOCK_MODULE_OFFSET
    jb .core
    cmp si, CLOCK_MODULE_OFFSET+CLOCK_MODULE_BYTES
    jae .core
    push ds
    mov ax, STORE_SEG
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
