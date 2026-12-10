; Keep large workers after the native assembler's source segment and
; below its spool work banks. Ordinary workers still use the CF pager.
%assign WORKER_HEAP_KIB ((WORKER_HEAP_BANK-0x10)*64+(WORKER_HEAP_BYTES/1024)*(PROC_COUNT-TTY_COUNT))
%if WORKER_HEAP_BANK < 0x1a || WORKER_HEAP_KIB > (0x20-0x10)*64 || WORKER_HEAP_BYTES >= 0x8000
    %error Large worker arenas exceed their physical or near-pointer bounds
%endif
%if PROCESS_KIB+(NETBUF_BYTES+1023)/1024 > (WORKER_HEAP_BANK-0x10)*64
    %error Large worker arenas overlap the ordinary high memory layout
%endif
%if WORKER_HEAP_KIB > (SHELL_VAR_BANK-0x10)*64
    %error Shell variable banks overlap the extended worker arenas
%endif
%if SHELL_VAR_RAM_KIB > (SPOOL_WORK_RAM_BANK-0x10)*64
    %error Shell variable banks overlap the CF work memory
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
    imul di, bx, PROCESS_LDT_BYTES/2
    cmp dx, [ss:LDT_STORAGE+8+di]
    jbe .invalid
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

    call worker_promote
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

; Copy the resident bank into the dedicated extended arena. DS retains
; its cached base until reloaded, even after its descriptor changes.
; DX is the new data limit. ES initially points at kernel data.
worker_promote:
    call swap_release
    push ds
    mov ds, [user_alias+bx]
    call worker_map_limit
    mov es, [es:user_alias+bx]
    xor si, si
    xor di, di
    mov cx, WORKER_BYTES/2
    rep movsw
    pop ds
    ret

worker_map_limit:
    push dx
    call worker_heap_map
    pop dx
    jmp worker_data_limit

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
    imul di, bx, PROCESS_LDT_BYTES/2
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
    imul di, bx, PROCESS_LDT_BYTES/2
    mov [ss:LDT_STORAGE+16+di], dx
    inc dx
    ret

; AX is the highest byte address the worker can execute.
worker_code_limit:
    imul di, bx, PROCESS_LDT_BYTES/2
    mov [ss:LDT_STORAGE+8+di], ax
    ret
