; Keep large workers after the native assembler's source segment and
; below its spool work banks. Ordinary workers still use the CF pager.
%assign WORKER_HEAP_COMPACT_KIB (WORKER_HEAP_BANK-0x10)*64+WORKER_HEAP_COMPACT_RAM_KIB
%if WORKER_HEAP_SLOT_KIB >= 64
    %error Large worker arenas exceed their near-pointer bounds
%endif
%if WORKER_HEAP_COMPACT_BYTES % 256
    %error Compact worker bases must stay byte aligned in the LDT
%endif
%if SHELL_VAR_RAM_KIB > (SPOOL_WORK_RAM_BANK-0x10)*64
    %error Shell variable banks overlap the CF work memory
%endif

; DX and BP carry the high-arena flag and extended KiB from the boot probe.
worker_memory_layout:
    mov ax, WORKER_BYTES
    xor cx, cx
    test dx, dx
    je .ready
    cmp bp, WORKER_HEAP_COMPACT_KIB
    jb .ready
    mov ah, WORKER_HEAP_BYTES/256
    mov cx, TTY_COUNT*256+SHELL_VAR_BANK
    cmp bp, SHELL_VAR_RAM_KIB
    jae .ready
    mov ah, WORKER_HEAP_MID_KIB*4
    mov cl, SHELL_VAR_MID_BANK
    cmp bp, SHELL_VAR_MID_RAM_KIB
    jae .ready
    mov ah, WORKER_HEAP_COMPACT_BYTES/256
    ; Reserve as many 16 KiB shell banks as fit after the compact heap.
    mov cx, bp
    sub cx, SHELL_VAR_COMPACT_BASE_KIB
    jbe .no_variables
    shr cx, 4
    jcxz .ready
    cmp cx, TTY_COUNT
    jbe .count
    mov cx, TTY_COUNT
.count:
    mov ch, cl
    mov cl, SHELL_VAR_COMPACT_BANK
    jmp .ready
.no_variables:
    xor cx, cx
.ready:
    test dx, dx
    jz .save
    cmp bp, SHELL_VAR_WIDE_RAM_KIB
    jb .save
    mov cx, TTY_COUNT*256+SHELL_VAR_WIDE_BANK
.save:
    mov [boot_worker_heap_limit], ax
    mov [boot_shell_var_bank], cl
    mov [boot_shell_var_count], ch
    ret

proc_sbrk:
    cmp bx, 2*TTY_COUNT
    jb .invalid
    mov ax, [ss:WORKER_BREAKS+bx-2*TTY_COUNT]
    test ax, ax
    jnz .old_break
    mov ax, WORKER_BYTES
.old_break:
    mov dx, ax
    ; The break is unsigned and the increment is signed. Reject wraparound.
    mov cx, [bp+F_BX]
    mov di, cx
    sar di, 15
    add dx, cx
    adc di, 0
    jnz .invalid
%ifdef CF_SPLIT_EXEC
    mov di, [ss:WORKER_SPLIT_FLOOR+bx-2*TTY_COUNT]
    test di, di
    jnz .check_floor
    imul di, bx, PROCESS_LDT_BYTES/2
    mov di, [ss:LDT_STORAGE+8+di]
.check_floor:
    cmp dx, di
%else
    imul di, bx, PROCESS_LDT_BYTES/2
    cmp dx, [ss:LDT_STORAGE+8+di]
%endif
    jbe .invalid
    cmp dx, [boot_worker_heap_limit]
    ja .invalid
    cmp dx, ax
    je .done
    push ax
    cmp word [ss:WORKER_BREAKS+bx-2*TTY_COUNT], 0
    jne .resize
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

; BX selects a dedicated physical arena. ES still points to kernel data
; while DS may address the worker's old bank.
worker_heap_map:
    mov ax, bx
    sub ax, 2*TTY_COUNT
    mov dx, [es:boot_worker_heap_limit]
    shr dx, 1
    mul dx
    add dl, WORKER_HEAP_BANK
    mov di, bx
    shl di, 2
    add di, gdt+FIRST_ALIAS
    mov [GDT_ES:di+2], ax
    mov [GDT_ES:di+4], dl
    imul di, bx, PROCESS_LDT_BYTES/2
    add di, LDT_STORAGE+8
    mov [ss:di+2], ax
    mov [ss:di+4], dl
    mov [ss:di+10], ax
    mov [ss:di+12], dl
%ifdef CF_SPLIT_EXEC
    mov word [ss:WORKER_SPLIT_FLOOR+bx-2*TTY_COUNT], 0
%endif
    ret

; DX is the accessible byte count. ES points to kernel data even when
; DS still describes the old worker bank during promotion.
worker_data_limit:
    mov [es:user_sizes+bx], dx
    mov di, bx
    shl di, 2
    dec dx
    mov [GDT_ES:gdt+FIRST_ALIAS+di], dx
    imul di, bx, PROCESS_LDT_BYTES/2
    mov [ss:LDT_STORAGE+16+di], dx
    inc dx
    ret

; AX is the highest byte address the worker can execute.
worker_code_limit:
    imul di, bx, PROCESS_LDT_BYTES/2
    mov [ss:LDT_STORAGE+8+di], ax
    ret

%ifdef CF_SPLIT_EXEC
; Restore the common code and data base before replacing an executable.
worker_code_shared:
    imul di, bx, PROCESS_LDT_BYTES/2
    add di, LDT_STORAGE+8
    mov ax, [ss:di+10]
    mov [ss:di+2], ax
    mov al, [ss:di+12]
    mov [ss:di+4], al
    mov word [ss:WORKER_SPLIT_FLOOR+bx-2*TTY_COUNT], 0
    ret

; Find an unreferenced text bank for exec. The caller has released its
; old mapping, leaving at most one bank in use per other worker.
worker_code_private:
    mov al, SPLIT_EXEC_MIN_BANK
    cmp word [cs:boot_extended], SPLIT_EXEC_RAM_KIB
    jb .find
    mov al, SPLIT_EXEC_BANK
.find:
    call worker_code_first
    jc .map
    inc ax
    jmp .find
.map:
    mov [ss:gdt+SPLIT_EXEC_COPY_SEG+4], al
    push word SPLIT_EXEC_COPY_SEG
    pop es
; The worker heap base is already KiB aligned. Change the upper two
; base bytes to map bank AL through the read-only code selector.
worker_code_bank:
    imul di, bx, PROCESS_LDT_BYTES/2
    mov ah, al
    xor al, al
    mov [ss:LDT_STORAGE+11+di], ax
    ret

; Find the first worker whose code descriptor points at bank AL, or set carry.
worker_code_first:
    mov si, 2*TTY_COUNT
.next:
    imul di, si, PROCESS_LDT_BYTES/2
    cmp [ss:LDT_STORAGE+12+di], al
    je .done
    add si, 2
    cmp si, 2*PROC_COUNT
    jb .next
    stc
.done:
    ret
%endif
