vmstat_activity:
    xor ax, ax
    mov [U(vmstat_wait)], ax
    mov [U(vmstat_count)], ax
    mov di, U(vmstat_last)
    mov cx, VMSTAT_ACTIVITY_CPU/2
    rep stosw
.options:
    cmp byte [si], 0
    je .begin
    mov bx, U(vmstat_wait)
    cmp word [si], '-w'
    je .option
    cmp word [si], '-c'
    je .count
    cmp word [U(vmstat_wait)], 0
    je .number
    mov bx, U(vmstat_count)
    jmp .number
.count:
    mov bx, U(vmstat_count)
.option:
    add si, 2
    call skip_spaces
.number:
    push bx
    call parse_line_count.number
    pop bx
    jc vmstat_bad_option
    test ax, ax
    jz vmstat_bad_option
    cmp word [bx], 0
    jne vmstat_bad_option
    mov [bx], ax
    jmp .options
.begin:
    mov ax, [U(vmstat_wait)]
    cmp ax, SLEEP_MAX_SECONDS
    ja vmstat_bad_option
    test ax, ax
    jnz .delay
    inc ax
.delay:
    imul ax, ax, byte 100
    inc ax
    mov [U(vmstat_wait)], ax
    say vmstat_activity_header
.sample:
    mov bx, VMSTAT_ACTIVITY_SAMPLE
    mov dx, U(vmstat_now)
    sys SYS_VMSTAT
    test ax, ax
    jnz .unavailable
    call vmstat_activity_row
    cmp word [U(vmstat_count)], 0
    je .advance
    dec word [U(vmstat_count)]
    jz ok
.advance:
    mov si, U(vmstat_now)
    mov di, U(vmstat_last)
    mov cx, VMSTAT_ACTIVITY_CPU/2
    rep movsw
    mov bx, [U(vmstat_wait)]
    sys SYS_SLEEP_SPAWN
    cmp ax, -1
    je worker_error
    mov bx, ax
    call foreground
    test ax, ax
    jz .sample
    ret
.unavailable:
    say vmstat_activity_error
    mov ax, 1
    ret

vmstat_activity_row:
    mov ax, [U(vmstat_now)+VMSTAT_ACTIVITY_TICKS]
    mov dx, [U(vmstat_now)+VMSTAT_ACTIVITY_TICKS+2]
    sub ax, [U(vmstat_last)+VMSTAT_ACTIVITY_TICKS]
    sbb dx, [U(vmstat_last)+VMSTAT_ACTIVITY_TICKS+2]
    mov bx, ax
    or bx, dx
    jnz .elapsed
    inc ax
.elapsed:
    mov [U(vmstat_elapsed)], ax
    mov [U(vmstat_elapsed)+2], dx
    mov ax, [U(vmstat_now)+VMSTAT_ACTIVITY_FREE]
    xor dx, dx
    mov cx, 6
    call pager_dword_field
    mov di, VMSTAT_ACTIVITY_TICKS
.counter:
    mov ax, [U(vmstat_now)+di]
    mov dx, [U(vmstat_now)+di+2]
    sub ax, [U(vmstat_last)+di]
    sbb dx, [U(vmstat_last)+di+2]
    push di
    mov di, U(vmstat_elapsed)
    call vmstat_divide_dword
    mov cx, 7
    call pager_dword_field
    pop di
    add di, 4
    cmp di, VMSTAT_ACTIVITY_CPU
    jb .counter
.cpu:
    xor ax, ax
    mov al, [U(vmstat_now)+di]
    xor dx, dx
    mov cx, 4
    push di
    call pager_dword_field
    pop di
    inc di
    cmp di, VMSTAT_ACTIVITY_FREE
    jb .cpu
    say newline
    ret

%include "stat-divide.inc"
stat_divide vmstat_divide_dword, 100

vmstat_activity_header db " freeK     in     sy     cs  us  sy  id",13,10,0
vmstat_activity_error db "vmstat: activity counters unavailable",13,10,0
vmstat_wait dw 0
vmstat_count dw 0
vmstat_elapsed dd 0
vmstat_last times VMSTAT_ACTIVITY_CPU db 0
vmstat_now times VMSTAT_ACTIVITY_BYTES db 0
