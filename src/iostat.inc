overlay_iostat:
.option:
    cmp word [si], '-c'
    je .count
    cmp word [si], '-w'
    je .wait
    cmp byte [si], '-'
    jne .device
    inc si
.flag:
    lodsb
    cmp al, 'I'
    jne .disk_only
    mov byte [U(iostat_totals)], 1
    jmp .next
.disk_only:
    cmp al, 'd'
    jne .usage
.next:
    cmp byte [si], ' '
    ja .flag
    call skip_spaces
    jmp .option
.count:
    call .number
    jc .usage
    mov [U(iostat_count)], ax
    jmp .option
.wait:
    call .number
    jc .usage
    cmp ax, SLEEP_MAX_SECONDS
    ja .usage
    mov [U(iostat_wait)], ax
    jmp .option
.number:
    add si, 2
    call skip_spaces
    call parse_decimal_count
    jc .bad_number
    test dx, dx
    jnz .bad_number
    test ax, ax
    jle .bad_number
    cmp byte [si], ' '
    ja .bad_number
    push ax
    call skip_spaces
    pop ax
    clc
    ret
.bad_number:
    stc
    ret
.device:
    cmp byte [si], 0
    je .begin
    cmp word [si], 'wd'
    jne .usage
    cmp byte [si+2], '0'
    jne .usage
    add si, 3
    call skip_spaces
    cmp byte [si], 0
    jne .usage
.begin:
    mov ax, [U(iostat_wait)]
    cmp word [U(iostat_count)], -1
    jne .interval
    xor dx, dx
    test ax, ax
    jnz .set_count
    inc dx
.set_count:
    mov [U(iostat_count)], dx
.interval:
    test ax, ax
    jnz .ticks
    inc ax
.ticks:
    imul ax, ax, byte 100
    inc ax
    mov [U(iostat_wait)], ax
    mov si, U(iostat_rate_head)
    cmp byte [U(iostat_totals)], 0
    je .header
    mov si, U(iostat_total_head)
.header:
    call print
.sample:
    mov bx, VMSTAT_DISK_SAMPLE
    mov dx, U(iostat_sample)
    sys SYS_VMSTAT
    test ax, ax
    jnz .failed
    mov ax, [U(iostat_sample)]
    mov dx, [U(iostat_sample)+2]
    sub ax, [U(iostat_last)]
    sbb dx, [U(iostat_last)+2]
    mov bx, ax
    or bx, dx
    jnz .elapsed
    inc ax
.elapsed:
    mov [U(iostat_elapsed)], ax
    mov [U(iostat_elapsed)+2], dx
    say iostat_device
    mov di, 4
.column:
    push di
    call iostat_value
    pop di
    add di, 4
    cmp di, VMSTAT_DISK_BYTES
    jb .column
    say newline
    cmp word [U(iostat_count)], 0
    je .advance
    dec word [U(iostat_count)]
    jz ok
.advance:
    mov si, U(iostat_sample)
    mov di, U(iostat_last)
    mov cx, VMSTAT_DISK_BYTES/2
    rep movsw
    mov bx, [U(iostat_wait)]
    sys SYS_SLEEP_SPAWN
    cmp ax, -1
    je worker_error
    mov bx, ax
    call foreground
    test ax, ax
    jz .sample
    ret
.usage:
    say iostat_usage
    mov ax, 2
    ret
.failed:
    say iostat_failure
    mov ax, 1
    ret

iostat_value:
    mov ax, [U(iostat_sample)+di]
    mov dx, [U(iostat_sample)+di+2]
    sub ax, [U(iostat_last)+di]
    sbb dx, [U(iostat_last)+di+2]
    cmp byte [U(iostat_totals)], 0
    jne .print
    cmp di, 12                  ; Errors are counted over the whole sample.
    je .print
    ; Divide the sector count by elapsed seconds. DX:AX starts as the
    ; numerator and shifts in quotient bits from the SI:BX remainder.
    xor si, si
    xor bx, bx
    mov cx, 32
.bit:
    shl ax, 1
    rcl dx, 1
    rcl bx, 1
    rcl si, 1
    cmp si, [U(iostat_elapsed)+2]
    jb .continue
    ja .subtract
    cmp bx, [U(iostat_elapsed)]
    jb .continue
.subtract:
    sub bx, [U(iostat_elapsed)]
    sbb si, [U(iostat_elapsed)+2]
    inc ax
.continue:
    loop .bit
.print:
    push bp
    mov bp, 10
    jmp print_dword_width

iostat_usage db "usage: iostat [-dI] [-c count] [-w wait] [wd0]",13,10,0
iostat_failure db "iostat: disk counters unavailable",13,10,0
iostat_rate_head db "Device    read/s   write/s    errors",13,10,0
iostat_total_head db "Device      read     write    errors",13,10,0
iostat_device db "wd0   ",0
iostat_totals db 0
iostat_count dw -1
iostat_wait dw 0
iostat_elapsed dd 0
iostat_sample times VMSTAT_DISK_BYTES db 0
iostat_last times VMSTAT_DISK_BYTES db 0
