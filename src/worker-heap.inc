; Keep large workers after the native assembler's source segment and
; below its spool work banks. Ordinary workers still use the CF pager.
%assign WORKER_HEAP_KIB ((WORKER_HEAP_BANK-0x10)*64+(WORKER_HEAP_BYTES/1024)*(PROC_COUNT-TTY_COUNT))
%if WORKER_HEAP_BANK < 0x1a || WORKER_HEAP_KIB > (0x20-0x10)*64 || WORKER_HEAP_BYTES >= 0x8000
    %error Large worker arenas exceed their physical or near-pointer bounds
%endif
%if PROCESS_KIB+(NETBUF_BYTES+1023)/1024 > (WORKER_HEAP_BANK-0x10)*64
    %error Large worker arenas overlap the ordinary high memory layout
%endif

proc_sbrk:
    cmp bx, 2*TTY_COUNT
    jb .invalid
    mov ax, [ss:WORKER_BREAKS+bx-2*TTY_COUNT]
    test ax, ax
    jnz .old_break
    mov ax, WORKER_BYTES
.old_break:
    mov dx, ax
    add dx, [bp+F_BX]
    cmp dx, WORKER_BYTES
    jb .invalid
    cmp dx, WORKER_HEAP_BYTES
    ja .invalid
    cmp dx, ax
    je .done
    push ax
    cmp word [ss:WORKER_BREAKS+bx-2*TTY_COUNT], 0
    jne .resize
    cmp word [boot_high], 0
    je .discard
    cmp word [boot_extended], WORKER_HEAP_KIB
    jb .discard

    ; Load DS with the old bank before remapping its ring-0 selector.
    ; The 286 keeps that physical address cached until DS is reloaded.
    call swap_release
    push ds
    mov ds, [user_alias+bx]
    push dx
    call worker_heap_map
    pop dx
    call worker_data_limit
    mov es, [es:user_alias+bx]
    xor si, si
    xor di, di
    mov cx, WORKER_BYTES/2
    rep movsw
    pop ds
    jmp .commit
.resize:
    call worker_data_limit
    mov es, [user_alias+bx]
.commit:
    mov [ss:WORKER_BREAKS+bx-2*TTY_COUNT], dx
    pop ax
    mov cx, dx
    sub cx, ax
    jbe .done
    mov di, ax
    push ax
    xor ax, ax
    rep stosb
    pop ax
.done:
    jmp sys_return
.discard:
    pop ax
.invalid:
    jmp syscall.invalid

; BX selects a dedicated physical arena. ES is the kernel data segment.
; Code and data share a base. Only the data descriptor grows with sbrk.
worker_heap_map:
    mov ax, bx
    sub ax, 2*TTY_COUNT
    mov dx, WORKER_HEAP_BYTES/2
    mul dx
    add dl, WORKER_HEAP_BANK
    mov di, bx
    shl di, 2
    add di, gdt+FIRST_ALIAS
    mov [es:di+2], ax
    mov [es:di+4], dl
    imul di, bx, 12
    add di, LDT_STORAGE+8
    mov [ss:di+2], ax
    mov [ss:di+4], dl
    mov [ss:di+10], ax
    mov [ss:di+12], dl
    ret

; DX is the accessible byte count. ES points to kernel data even when
; DS still describes the old worker bank during promotion.
worker_data_limit:
    mov [es:user_sizes+bx], dx
    mov di, bx
    shl di, 2
    dec dx
    mov [es:gdt+FIRST_ALIAS+di], dx
    imul di, bx, 12
    mov [ss:LDT_STORAGE+16+di], dx
    inc dx
    ret
