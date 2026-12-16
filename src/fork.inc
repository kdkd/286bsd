; Copy the caller into a free worker slot. Each process
; has its own arena and trap frame, with shared open file descriptions.
proc_fork:
    cmp bx, 2*TTY_COUNT
    jb syscall.invalid
    tty_slot bx
    call alloc_child
    jc syscall.invalid
    mov si, [current]
    mov ax, [ss:WORKER_BREAKS+si-2*TTY_COUNT]
    test ax, ax
    jnz .large
    call swap_claim
    jc syscall.invalid
    jmp .child
.large:
    mov dx, ax
    push ds
    pop es
    call worker_map_limit
    mov [ss:WORKER_BREAKS+bx-2*TTY_COUNT], dx
.child:
    ; Both arena setup paths preserve the parent slot in SI.
    mov dx, si
    imul si, dx, PROCESS_LDT_BYTES/2
    mov ax, [ss:LDT_STORAGE+8+si]
    call worker_code_limit
%ifdef CF_SPLIT_EXEC
    mov al, [ss:LDT_STORAGE+12+si]
    mov si, dx
    mov cx, [ss:WORKER_SPLIT_FLOOR+si-2*TTY_COUNT]
    jcxz .shared_code
    mov [ss:WORKER_SPLIT_FLOOR+bx-2*TTY_COUNT], cx
    call worker_code_bank
.shared_code:
%endif
    mov [ss:WORKER_PARENT_OFFSET+bx], dx
    mov si, dx
    mov ax, [ss:WORKER_KIND_OFFSET+si]
    mov [ss:WORKER_KIND_OFFSET+bx], ax
    mov es, [user_alias+bx]
    mov cx, [user_sizes+bx]
    push ds
    mov ds, [user_alias+si]
    xor si, si
    xor di, di
    shr cx, 1
    rep movsw
    adc cx, cx
    rep movsb
    pop ds

    mov si, dx
    imul si, si, WORKER_COMMAND_BYTES/2
    imul di, bx, WORKER_COMMAND_BYTES/2
    add si, WORKER_COMMAND_OFFSET-TTY_COUNT*WORKER_COMMAND_BYTES
    add di, WORKER_COMMAND_OFFSET-TTY_COUNT*WORKER_COMMAND_BYTES
    push ss
    pop es
    mov cx, WORKER_COMMAND_BYTES/2
    ss rep movsw

    mov ax, STACK_SEG
    mov es, ax
    mov di, [kernel_top+bx]
    sub di, FRAME_SIZE
    mov [ss:SAVED_SP_OFFSET+bx], di
    mov si, bp
    mov cx, FRAME_SIZE/2
    push ds
    push ss
    pop ds
    rep movsw
    pop ds
    mov word [es:di-FRAME_SIZE+F_AX], 0

    mov si, dx
    mov ax, [ss:EXEC_SPOOL+si-2*TTY_COUNT]
    mov [ss:EXEC_SPOOL+bx-2*TTY_COUNT], ax
    test ax, ax
    jz .files
    js .checksum
    shr ax, 6
    mov di, ax
    inc byte [ss:SPOOL_REFS+di-1]
.checksum:
    mov ax, [ss:SWAP_TEXT_SUM+si-2*TTY_COUNT]
    mov [ss:SWAP_TEXT_SUM+bx-2*TTY_COUNT], ax
.files:
    call fork_copy_files
    xor ax, ax
    mov [ss:WORKER_WAIT_OFFSET+bx], ax
    mov [ss:WORKER_TERMSIG_OFFSET+bx], ax
    mov [ss:WORKER_SLEEPING_OFFSET+bx], ax
    mov [ss:VGA_WORKER_ALLOWED+bx], al
    mov [tty_feed_state+bx], ax
    mov [ss:PROCESS_TICKS_OFFSET+bx], ax
    mov [ss:PROCESS_TICKS_HIGH+bx], ax
    mov [ss:PROCESS_SAMPLE_OFFSET+bx], ax
    mov [ss:PROCESS_PERCENT_OFFSET+bx], ax
    inc ax                     ; PROC_RUN
    mov [active+bx], ax
    jmp return_child

; BX is the child and DX the parent. The per-worker state is just the
; working directory and descriptor handles.
fork_copy_files:
    pusha
    push ds
    call vfs_worker_state
    push di
    mov bx, dx
    call vfs_worker_state
    mov si, di
    pop di
    push ss
    pop ds
    mov cx, VFS_STATE_BYTES/2
    rep movsw
    sub di, VFS_STORAGE_FDS*2
    mov cx, VFS_STORAGE_FDS
.handle:
    mov si, [di]
    test si, si
    jz .next
    cmp si, VFS_STD_CLOSED
    je .next
    inc word [si+VFS_DESC_REFS]
.next:
    inc di
    inc di
    loop .handle
    pop ds
    popa
    ret

proc_waitpid:
    cmp bx, 2*TTY_COUNT
    jb syscall.invalid
    mov word [ss:WORKER_WAIT_OFFSET+bx], 0
    cmp word [bp+F_CX], 1
    ja syscall.invalid
    mov si, [bp+F_BX]
    cmp si, -1
    je .any
    dec si
    cmp si, TTY_COUNT
    jb syscall.invalid
    cmp si, PROC_COUNT
    jae syscall.invalid
    shl si, 1
    cmp [ss:WORKER_PARENT_OFFSET+si], bx
    jne syscall.invalid
    cmp word [active+si], 0
    je syscall.invalid
    jmp .status
.any:
    xor dx, dx
    mov si, 2*TTY_COUNT
.next:
    cmp [ss:WORKER_PARENT_OFFSET+si], bx
    jne .advance
    mov cx, [active+si]
    test cx, cx
    jz .advance
    cmp cx, PROC_DONE
    je .status
    mov dx, si
.advance:
    add si, 2
    cmp si, 2*PROC_COUNT
    jb .next
    mov si, dx
    test si, si
    jz syscall.invalid
.status:
    mov ax, si
    shr ax, 1
    inc ax
    mov di, [bp+F_DX]
    mov cx, [user_sizes+bx]
    sub cx, 2
    cmp di, cx
    ja syscall.invalid
    cmp word [active+si], PROC_DONE
    jne .running
    test di, di
    jz .reap
    mov dx, [ss:WORKER_TERMSIG_OFFSET+si]
    test dx, dx
    jnz .save_status
    mov dx, [ss:WORKER_STATUS_OFFSET+si]
    shl dx, 8
.save_status:
    mov es, [user_alias+bx]
    mov [es:di], dx
.reap:
    xor dx, dx
    mov [active+si], dx
    mov [ss:WORKER_PARENT_OFFSET+si], dx
    jmp sys_return
.running:
    test byte [bp+F_CX], 1
    jnz vfs_empty
    mov [ss:WORKER_WAIT_OFFSET+bx], si
    jmp syscall.retry

; Complement the parent slot to mark a child for automatic reaping.
; Valid parent slots all have a zero high byte.
worker_reparent:
    xor ax, ax
    mov si, 2*TTY_COUNT
.next:
    cmp [ss:WORKER_PARENT_OFFSET+si], bx
    jne .advance
    not word [ss:WORKER_PARENT_OFFSET+si]
    cmp byte [active+si], PROC_DONE
    jne .live
    mov [active+si], ax
    jmp .advance
.live:
    cmp byte [tty_interrupt_tree], 0
    je .advance
    pusha
    mov bx, si
    mov ax, 130
    call worker_terminate
    popa
.advance:
    add si, 2
    cmp si, 2*PROC_COUNT
    jb .next
    mov [ss:WORKER_WAIT_OFFSET+bx], ax
    ret
