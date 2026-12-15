; PIT accounting samples the task interrupted by each timer tick. The
; displayed CPU percentage describes the most recent 100-tick interval.
sample_cpu:
    pusha
    xor di, di
.next:
    mov ax, [ss:PROCESS_TICKS_OFFSET+di]
    mov dx, ax
    sub ax, [ss:PROCESS_SAMPLE_OFFSET+di]
    mov [ss:PROCESS_SAMPLE_OFFSET+di], dx
    mov [ss:PROCESS_PERCENT_OFFSET+di], ax
    add di, 2
    cmp di, 2*PROC_COUNT
    jb .next
%ifdef CF_COMMAND_OVERLAYS
    ; The user and system bytes form one word in both counter sets.
    mov ax, [cpu_user_ticks]
    mov [cpu_user_percent], ax
    mov al, [cpu_idle_ticks]
    mov [cpu_idle_percent], al
    xor ax, ax
    mov [cpu_user_ticks], ax
    mov [cpu_idle_ticks], al
    inc byte [load_sample_seconds]
    cmp byte [load_sample_seconds], 5
    jb .done
    mov byte [load_sample_seconds], 0
    call sample_load
.done:
%endif
    popa
    ret

%ifdef CF_COMMAND_OVERLAYS
; Count runnable workers and shells executing a command. A shell at its
; prompt polls for input without contributing to the load average.
sample_load:
    xor cx, cx
    xor di, di
.count:
    cmp word [active+di], PROC_RUN
    jne .next
    cmp di, 2*TTY_COUNT
    jae .runnable
    imul si, di, (COMMAND_CHARS+1)/2
    cmp byte [ss:SESSION_COMMAND_OFFSET+si], 0
    je .next
.runnable:
    inc cx
.next:
    add di, 2
    cmp di, 2*PROC_COUNT
    jb .count
    xor di, di
.decay:
    mov ax, [load_averages+di]
    mul word [load_decay+di]
    shr ax, LOAD_SHIFT
    shl dx, 16-LOAD_SHIFT
    or ax, dx
    mov bx, ax
    mov ax, LOAD_SCALE
    sub ax, [load_decay+di]
    mul cx
    add ax, bx
    mov [load_averages+di], ax
    add di, 2
    cmp di, 6
    jb .decay
    ret

; Five-second decay factors for 1, 5, and 15 minutes at scale 2048.
load_decay dw 1884, 2014, 2036
%endif

proc_ticks:
    mov ax, [ticks]
    jmp sys_return

; BX is a session index times two. Returns SS:DI and preserves BX and AX.
command_address:
    imul di, bx, (COMMAND_CHARS+1)/2
    add di, SESSION_COMMAND_OFFSET
    ret

proc_activity:
    cmp bx, 2*TTY_COUNT
    jae syscall.invalid
    mov si, [bp+F_DX]
    cmp si, USER_BYTES-COMMAND_CHARS
    ja syscall.invalid
    mov es, [user_alias+bx]
    call command_address
    mov cx, COMMAND_CHARS
.copy:
    es lodsb
    mov [ss:di], al
    inc di
    test al, al
    jz .done
    loop .copy
    mov byte [ss:di], 0
.done:
    jmp vfs_empty

count_users:
    xor ax, ax
    xor di, di
.next:
    cmp word [session_user+di], 0
    je .skip
    inc ax
.skip:
    add di, 2
    cmp di, 2*TTY_COUNT
    jb .next
    ret

proc_users:
    call get_tty
    xor di, di
.next:
    mov si, [session_user+di]
    test si, si
    jz .skip
    shl si, 1
    mov si, [login_names+si]
    call tty_puts
    mov al, ' '
    call tty_putchar
.skip:
    add di, 2
    cmp di, 2*TTY_COUNT
    jb .next
    mov si, kernel_newline
    call tty_puts
    jmp vfs_empty

proc_w:
%ifdef CF_COMMAND_OVERLAYS
    cmp word [bp+F_BX], W_SUMMARY
    je status_sample
    call get_tty
    cmp word [bp+F_BX], 0
    jne .begin_rows
%else
    call get_tty
    cmp word [bp+F_BX], 2
    je .uptime
    cmp word [bp+F_BX], 0
    jne .rows
    call status_uptime
.rows:
%endif
    mov si, w_header
    call tty_puts
.begin_rows:
    xor di, di
.next:
    mov si, [session_user+di]
    test si, si
    jz .skip
%ifdef CF_COMMAND_OVERLAYS
    mov ax, [bp+F_CX]
    test ax, ax
    jz .user
    cmp si, ax
    jne .skip
.user:
%endif
    shl si, 1
    mov si, [login_names+si]
    call tty_puts
    mov si, who_space
    call tty_puts
%ifdef CF_COMMAND_OVERLAYS
    mov si, di
    call tty_name
%else
    mov si, [tty_names+di]
%endif
    call tty_puts
    mov si, who_space
    call tty_puts
%ifdef CF_COMMAND_OVERLAYS
%ifndef NO_NIC
    test di, di
    jz .local
    push bp
    push dx
    mov dx, di
    shr dx, 1
    call net_session
    lea si, [bp+peer_ip]
    pop dx
    pop bp
    call kpeer_address
    jmp short .from_end
.local:
%endif
    mov al, '-'
    call tty_putchar
.from_end:
    mov si, who_space
    call tty_puts
    call w_login_clock
%else
    mov ax, [session_login+di]
    call kdecimal
%endif
    mov si, who_space
    call tty_puts
    mov ax, [uptime_seconds]
    sub ax, [session_input+di]
%ifdef CF_COMMAND_OVERLAYS
    mov cx, [uptime_high]
    sbb cx, [session_input_high+di]
    mov [w_idle_seconds], ax
    mov [w_idle_seconds+2], cx
    mov si, w_idle_seconds
    call kdecimal32
%else
    call kdecimal
%endif
    mov si, who_space
    call tty_puts
    push bx
    push di
    mov bx, di
    call command_address
    mov si, di
    cmp byte [ss:si], 0
    jne .command
    mov si, w_idle
    call tty_puts
    jmp .command_end
.command:
    call tty_puts_stack
.command_end:
    pop di
    pop bx
    mov si, kernel_newline
    call tty_puts
.skip:
    add di, 2
    cmp di, 2*TTY_COUNT
    jb .next
.done:
    jmp vfs_empty

%ifndef CF_COMMAND_OVERLAYS
.uptime:
    call status_uptime
    jmp .done
%endif

tty_puts_stack:
    push ax
.next:
    ss lodsb
    test al, al
    jz .done
    call tty_putchar
    jnc .next
.done:
    pop ax
    ret

%ifdef CF_COMMAND_OVERLAYS
; Keep the executable basename visible even if its user arena is swapped.
; BX is the worker index times two, ES its initialized arena.
record_worker_command:
    pusha
    mov si, worker_args
    mov cx, EXEC_ARG_BYTES
    mov di, si
.basename:
    es lodsb
    test al, al
    jz .copy
    cmp al, '/'
    jne .next
    mov di, si
.next:
    loop .basename
.copy:
    mov si, di
    imul di, bx, WORKER_COMMAND_BYTES/2
    add di, WORKER_COMMAND_OFFSET-TTY_COUNT*WORKER_COMMAND_BYTES
    mov cx, WORKER_COMMAND_BYTES-1
.byte:
    es lodsb
    test al, al
    jz .end
    cmp al, ' '
    jb .replace
    cmp al, '~'
    jbe .store
.replace:
    mov al, '?'
.store:
    mov [ss:di], al
    inc di
    loop .byte
.end:
    mov byte [ss:di], 0
    popa
    ret
%endif

%ifdef CF_COMMAND_OVERLAYS
; The DOS-style login stamp contains binary hours and minutes.
w_login_clock:
    cmp word [session_stamp_date+di], 0
    jne .clock
    mov al, '?'
    jmp tty_putchar
.clock:
    mov ax, [session_stamp_time+di]
    push ax
    shr ax, 11
    call ktime_pair
    mov al, ':'
    call tty_putchar
    pop ax
    shr ax, 5
    and al, 63
ktime_pair:
    aam
    add ax, 0x3030
    xchg al, ah
    call tty_putchar
    mov al, ah
    jmp tty_putchar

; Return the login count and copy elapsed seconds and three load averages.
status_sample:
    mov cx, W_SUMMARY_BYTES
    call vfs_user_span
    jc syscall.invalid
    mov si, uptime_seconds
    movsw
    movsw
    mov si, load_averages
    mov cx, 3
    rep movsw
    call count_users
    jmp sys_return
%else
status_uptime:
    mov si, up_prefix
    call tty_puts
    mov ax, [uptime_seconds]
    call kdecimal
    mov si, up_suffix
    call tty_puts
    call count_users
    call kdecimal
    mov si, up_users
    jmp tty_puts
%endif

proc_top:
    call get_tty
%ifndef CF_COMMAND_OVERLAYS
    call status_uptime
%endif
%ifdef CF_COMMAND_OVERLAYS
    mov di, TOP_STATES_OFFSET
    mov cx, PROC_VT_PARKED
.clear:
    mov word [ss:di], 0
    add di, 2
    loop .clear
    xor bx, bx
    xor di, di
.count:
    mov si, [active+di]
    test si, si
    jz .skip
    shl si, 1
    inc word [ss:TOP_STATES_OFFSET+si-2]
    inc cx
    call top_resident
%ifdef CF_SPLIT_EXEC
    jc .resident
    push ax
    push di
    mov al, [ss:LDT_STORAGE+12+si]
    call worker_code_first
    pop di
    pop ax
    cmp si, di
    je .resident
    xor ax, ax
    mov al, [user_sizes+di+1]
.resident:
%endif
    add bx, ax
.skip:
    mov word [ss:TOP_SEEN_OFFSET+di], 0
    add di, 2
    cmp di, 2*PROC_COUNT
    jb .count
    mov ax, cx
    call kdecimal
    mov si, top_total
    call tty_puts
    mov ax, [ss:TOP_STATES_OFFSET+(PROC_RUN-1)*2]
    call kdecimal
    mov si, top_running
    call tty_puts
    mov di, (PROC_STOP-1)*2
.summary:
    mov ax, [ss:TOP_STATES_OFFSET+di]
    test ax, ax
    jz .next_state
    mov si, top_comma
    call tty_puts
    call kdecimal
    mov si, [top_state_counts+di-2]
    call tty_puts
.next_state:
    add di, 2
    cmp di, 2*PROC_VT_PARKED
    jb .summary
    call top_cpu_summary
    call top_memory_summary
%else
    mov si, top_processes
    call tty_puts
    xor ax, ax
    xor bx, bx
    mov cx, PROC_COUNT
    xor di, di
.count:
    cmp word [active+di], PROC_RUN
    jne .removed
    inc ax
.removed:
    cmp word [active+di], 0
    je .skip
    inc bx
.skip:
    mov word [ss:TOP_SEEN_OFFSET+di], 0
    add di, 2
    loop .count
    push ax
    mov ax, bx
    call kdecimal
    mov si, top_total
    call tty_puts
    pop ax
    call kdecimal
    mov si, top_running
    call tty_puts
%endif
    mov si, top_header
    call tty_puts
%ifdef CF_COMMAND_OVERLAYS
    push word [bp+F_CX]
%endif
.pick:
%ifdef CF_COMMAND_OVERLAYS
    pop ax
    dec ax
    jz .return
    push ax
%endif
    xor di, di
    mov bx, -1
    xor dx, dx
    call get_current_tty
    xor ax, ax
.best:
    cmp word [active+di], 0
    je .next
    cmp word [ss:TOP_SEEN_OFFSET+di], 0
    jne .next
%ifdef CF_COMMAND_OVERLAYS
    test word [bp+F_BX], TOP_HIDE_IDLE
    jz .eligible
    cmp word [active+di], PROC_RUN
    je .eligible
    cmp word [ss:PROCESS_PERCENT_OFFSET+di], 0
    je .next
.eligible:
%endif
    cmp bx, -1
    je .choose
    cmp ax, [ss:PROCESS_PERCENT_OFFSET+di]
    jae .next
.choose:
    mov bx, di
    mov ax, [ss:PROCESS_PERCENT_OFFSET+di]
.next:
    add di, 2
    cmp di, 2*PROC_COUNT
    jb .best
    cmp bx, -1
    je .done
    mov di, bx
    mov word [ss:TOP_SEEN_OFFSET+di], 1
    call show_top_proc
    jmp .pick
.done:
%ifdef CF_COMMAND_OVERLAYS
    add sp, 2
.return:
%endif
    jmp vfs_empty

get_current_tty:
    push bx
    mov bx, [current]
    call get_tty
    pop bx
    ret

proc_user_name:
    tty_slot_from si, di
    mov si, [session_user+si]
    test si, si
    jz .unknown
    shl si, 1
    mov si, [login_names+si]
    ret
.unknown:
    mov si, top_unknown
    ret

%ifdef CF_COMMAND_OVERLAYS
top_cpu_summary:
    pusha
    mov si, top_cpu
    call tty_puts
    mov ax, [uptime_seconds]
    or ax, [uptime_high]
    jz .sampling
    xor ah, ah
    mov al, [cpu_user_percent]
    call kdecimal
    mov si, top_cpu_user
    call tty_puts
    mov al, [cpu_system_percent]
    call kdecimal
    mov si, top_cpu_system
    call tty_puts
    mov al, [cpu_idle_percent]
    call kdecimal
    mov si, top_cpu_idle
    jmp .print
.sampling:
    mov si, top_cpu_sampling
.print:
    call tty_puts
    popa
    ret

top_memory_summary:
    pusha
    push dx
    call memory_accounting
    mov si, sp
    xchg dx, [ss:si]             ; Restore the terminal, save unmanaged KiB.
    push bp                     ; Reserved
    push cx                     ; Kernel
    push di                     ; Free worker banks
    push bx                     ; Resident
    push ax                     ; Total
    mov si, top_mem
    call tty_puts
    mov di, top_memory_labels
.field:
    pop ax
    call kdecimal
    mov si, [di]
    call tty_puts
    add di, 2
    cmp di, top_memory_labels_end
    jb .field
    popa
    ret

; BX starts with resident user memory in 256-byte units. Return total,
; resident, free banks, kernel, reserved, and unmanaged KiB in AX, BX,
; DI, CX, BP, and DX respectively.
memory_accounting:
    shr bx, 2
    call free_worker_kib
    mov cx, TOP_CORE_KIB
    cmp word [boot_high], 0
    je .snapshot
    cmp word [boot_extended], BOOT_ASM_RAM_KIB
    jb .snapshot
    add cx, 136                 ; BUILD_LABELS, BUILD_DST, and BUILD_SRC
%ifdef CF_AS_STORAGE
    cmp word [boot_extended], SPOOL_WORK_RAM_REQUIRED
    jb .dos_stage
    add cx, SPOOL_WORK_RAM_KIB
%endif
    jmp .dos_stage
.snapshot:
    cmp byte [disk_stage_ready], 0
    je .dos_stage
    add cx, disk_stage_kib
.dos_stage:
%ifndef CF_ROOT
    cmp word [dos_stage_length], 0
    je .tree
    add cx, 64
.tree:
    cmp word [dos_tree_length], 0
    je .tree_end
    add cx, 64
.tree_end:
    cmp word [dos_tree2_length], 0
    je .arenas
    add cx, 64

%endif
.arenas:
%ifdef CF_OVERLAY_CACHE
    cmp byte [overlay_cache_ready], 0
    je .overlay_reported
    add cx, OVERLAY_CACHE_KIB
.overlay_reported:
%endif
%ifdef CF_RAM_CACHE
    cmp byte [ram_cache_available], 0
    je .ram_reported
    add cx, RAM_CACHE_KIB
.ram_reported:
%elifdef CF_SRC_CACHE
    cmp word [src_index_limit], byte 0
    je .ram_reported
    add cx, 64
.ram_reported:
%endif
    mov bp, (PROCESS_LOW_PARAS+63)/64
    cmp word [boot_high], 0
    je .reserved
%if TTY_COUNT > CONVENTIONAL_TTYS
    mov bp, (PROCESS_PARAS+63)/64
%endif
    mov ax, [boot_worker_heap_limit]
    cmp ax, WORKER_BYTES
    je .reserved
    shr ax, 10
    imul ax, PROC_COUNT-TTY_COUNT
    add bp, ax
    xor ah, ah
    mov al, [boot_shell_var_count]
    mov dx, SHELL_VAR_SLOT_KIB
    cmp byte [boot_shell_var_bank], SHELL_VAR_WIDE_BANK
    jne .var_bytes
    mov dx, SHELL_VAR_WIDE_BANK_BYTES/1024
.var_bytes:
    mul dx
    add bp, ax
%ifdef CF_SPLIT_EXEC
    cmp word [boot_extended], SPLIT_EXEC_MIN_KIB
    jb .reserved
    add bp, (PROC_COUNT-TTY_COUNT)*64
%endif
.reserved:
    sub bp, bx
    sub bp, di

    mov ax, [boot_kib]
    add ax, [boot_extended]
    mov dx, ax
    mov si, bx
    add si, di
    add si, cx
    add si, bp
    sub dx, si
    jae .ready
    xor dx, dx
.ready:
    ret

free_worker_kib:
    xor di, di
    mov si, swap_owner
    mov cx, WORKER_BANKS
.bank:
    lodsb
    cmp al, 0xff
    jne .next
    inc di
.next:
    loop .bank
    imul di, di, byte WORKER_BYTES/256
    shr di, 2
    ret

proc_user_column:
    call proc_user_name
    mov cx, si
    call tty_puts
    sub cx, si
    add cx, 10                  ; eight-character username and one blank
    mov al, ' '
.pad:
    call tty_putchar
    loop .pad
    ret
%endif

show_top_proc:
    mov ax, di
    shr ax, 1
    inc ax
%ifdef CF_COMMAND_OVERLAYS
    mov cx, 5
    call kdecimal_width
    mov al, ' '
    call tty_putchar
%else
    call kdecimal
    mov si, who_space
    call tty_puts
%endif
%ifdef CF_COMMAND_OVERLAYS
    call proc_user_column
    mov si, [active+di]
    shl si, 1
    mov si, [top_state_names+si-2]
    call tty_puts
    call top_size_units
    shr ax, 2
    mov cx, 5
    call kdecimal_width
    mov si, top_kib
    call tty_puts
    call top_resident
    shr ax, 2
    mov cx, 5
    call kdecimal_width
    mov si, top_kib
    call tty_puts
    call top_cpu_time
    mov ax, [ss:PROCESS_PERCENT_OFFSET+di]
    mov cx, 4
    call kdecimal_width
    mov si, top_percent
    call tty_puts
    jmp proc_command_name

; Count resident user arena bytes in 256-byte units. Carry indicates no
; private text. Otherwise SI points at the private code descriptor offset.
top_resident:
    mov al, [active+di]
    dec al
    cmp al, PROC_STOP-1
    jbe top_size_units
    cmp al, PROC_SLEEP_WAIT-1
    je top_size_units
    xor ax, ax
    stc
    ret

top_size_units:
    xor ax, ax
    mov al, [user_sizes+di+1]
%ifdef CF_SPLIT_EXEC
    ; Private instruction banks also count toward per-process residency.
    imul si, di, PROCESS_LDT_BYTES/2
    cmp byte [ss:LDT_STORAGE+12+si], SPLIT_EXEC_MIN_BANK
    jb .done
    push si
    mov si, [ss:LDT_STORAGE+8+si]
    inc si
    shr si, 8
    add ax, si
    pop si
%endif
.done:
    ret

; Seven-character CPU time. Divide the 32-bit count one word at a time.
top_cpu_time:
    push dx
    mov bx, 6000
    xor dx, dx
    mov ax, [ss:PROCESS_TICKS_HIGH+di]
    div bx
    mov si, ax
    mov ax, [ss:PROCESS_TICKS_OFFSET+di]
    div bx                     ; SI:AX minutes, DX ticks within minute
    test si, si
    jnz .hours
    cmp ax, 1000
    jae .hours
    mov bx, ax
    mov ax, dx
    xor dx, dx
    mov cx, 100
    div cx
    mov si, ax
    pop dx
    mov ax, bx
    mov cx, 4
    call kdecimal_width
    mov al, ':'
    call tty_putchar
    mov ax, si
    jmp ktime_pair
.hours:
    mov dx, si
    mov bx, 60
    div bx
    pop dx
    mov cx, 6
    call kdecimal_width
    mov al, 'H'
    jmp tty_putchar
%else
    call proc_user_name
    call tty_puts
    mov si, who_space
    call tty_puts
    mov ax, 'R'
    cmp word [active+di], PROC_RUN
    je .state
    mov al, 'T'
    cmp word [active+di], PROC_STOP
    je .state
    mov al, 'W'
    cmp word [active+di], PROC_SWAPPED
    je .state
    cmp word [active+di], PROC_SLEEP_SWAPPED
    je .state
%ifdef CF_VT_SWAP
    cmp word [active+di], PROC_VT_PARKED
    je .state
%endif
    mov al, 'S'
    cmp word [active+di], PROC_SLEEP_WAIT
    je .state
    mov al, 'Z'
.state:
    call tty_putchar
    mov si, who_space
    call tty_puts
    mov ax, [ss:PROCESS_TICKS_OFFSET+di]
    call kdecimal
    mov si, who_space
    call tty_puts
    mov ax, [ss:PROCESS_PERCENT_OFFSET+di]
    call kdecimal
    mov si, who_space
    call tty_puts
    jmp proc_command_name
%endif

%ifdef CF_COMMAND_OVERLAYS
w_header db "USER",9,"TTY",9,"FROM",9,"LOGIN@",9,"IDLE(s)",9,"WHAT",13,10,0
w_idle db "idle",0
%else
w_header db "USER",9,"TTY",9,"LOGIN(s)",9,"IDLE(s)",9,"WHAT",13,10,0
w_idle db "/bin/sh",0
%endif
%ifdef CF_COMMAND_OVERLAYS
top_total db " processes: ",0
top_running db " running",0
top_comma db ", ",0
top_state_counts dw top_stopped,top_zombies,top_swapped,top_sleeping,top_sleep_swap,top_parked
top_stopped db " stopped",0
top_zombies db " zombie",0
top_swapped db " swapped",0
top_sleeping db " sleeping",0
top_sleep_swap db " sleeping on swap",0
top_parked db " parked",0
top_cpu db 13,10,"CPU: ",0
top_cpu_user db "% user, ",0
top_cpu_system db "% system, ",0
top_cpu_idle db "% idle",13,10,0
top_cpu_sampling db "sampling",13,10,0
top_mem db "Mem: ",0
top_memory_labels dw top_mem_total,top_res,top_mem_free,top_mem_kernel,top_mem_reserved,top_mem_unmanaged
top_memory_labels_end:
top_mem_total db "K total, ",0
top_res db "K resident, ",0
top_mem_free db "K free in arenas",13,10,"     ",0
top_mem_kernel db "K kernel, ",0
top_mem_reserved db "K reserved, ",0
top_mem_unmanaged db "K unmanaged",13,10,13,10,0
top_header db "  PID USERNAME STATE  SIZE    RES    TIME  CPU COMMAND",13,10,0
top_state_names dw top_run,top_stop,top_zomb,top_swap,top_sleep,top_sleep_disk,top_park
top_run db "RUN  ",0
top_stop db "STOP ",0
top_zomb db "ZOMB ",0
top_swap db "SWAP ",0
top_sleep db "SLEEP",0
top_sleep_disk db "SLPSW",0
top_park db "PARK ",0
top_kib db "K ",0
top_percent db "% ",0
%else
up_prefix db "up ",0
up_suffix db " seconds, ",0
up_users db " users",13,10,0
top_processes db "Processes: ",0
top_total db " total, ",0
top_running db " runnable",13,10,0
top_header db "PID",9,"USER",9,"STAT",9,"TICKS",9,"CPU%",9,"COMMAND",13,10,0
%endif
top_unknown db "-",0

proc_vmstat:
%ifdef CF_COMMAND_OVERLAYS
    mov cx, VMSTAT_DISK_BYTES
    mov si, ata_sectors_read
    mov ax, [bp+F_BX]
    cmp ax, VMSTAT_DISK_SAMPLE
    je .sample
    mov cx, VMSTAT_ACTIVITY_BYTES
    mov si, ticks
    cmp ax, VMSTAT_ACTIVITY_SAMPLE
    je .sample
%endif
    call get_tty
%ifdef CF_COMMAND_OVERLAYS
    cmp al, 1
    je .interrupts
    cmp al, 2
    je .summary
%endif
    mov si, vmstat_header
    call tty_puts
    mov ax, [boot_kib]
    call kdecimal
    mov si, who_space
    call tty_puts
    call process_arena_kib
    call kdecimal
%ifdef CF_COMMAND_OVERLAYS
    mov di, vmstat_totals
    mov cx, 3
.legacy_count:
    mov si, who_space
    call tty_puts
    mov si, [di]
    call kdecimal32
    add di, 4
    loop .legacy_count
%else
    mov si, who_space
    call tty_puts
    mov ax, [ticks]
    call kdecimal
    mov si, who_space
    call tty_puts
    mov ax, [switch_count]
    call kdecimal
    mov si, who_space
    call tty_puts
    mov ax, [syscall_count]
    call kdecimal
%endif
    mov si, kernel_newline
    call tty_puts
    jmp vfs_empty
%ifdef CF_COMMAND_OVERLAYS
.interrupts:
    mov si, vmstat_interrupt_header
    call tty_puts
    mov si, ticks
    call kdecimal32
    mov si, vmstat_clock_rate
    call tty_puts
    jmp vfs_empty
.summary:
    mov di, vmstat_totals
.counter:
    mov si, [di]
    test si, si
    jz vfs_empty
    call kdecimal32
    mov si, [di+2]
    call tty_puts
    add di, 4
    jmp .counter
.sample:
    call vfs_user_span
    jc syscall.invalid
    push si
    mov si, uptime_seconds
    movsw
    movsw
    pop si
    mov cx, (VMSTAT_ACTIVITY_CPU-4)/2
    rep movsw
    cmp si, ticks+VMSTAT_ACTIVITY_CPU-4
    jne .done
    mov si, cpu_user_percent
    mov cl, 3
    rep movsb
    push di
    call free_worker_kib
    mov ax, di
    pop di
    stosw
.done:
    jmp vfs_empty
%endif

proc_clear:
    call get_tty
    test dl, dl
    jnz .remote
    push es
    mov ax, VIDEO
    mov es, ax
    xor di, di
    mov ax, 0x0720
    mov cx, 80*25
    rep stosw
    pop es
    mov word [vga_pos], 0
    mov al, 13
    call console_putchar
    jmp .done
.remote:
    mov si, clear_escape
    call tty_puts
.done:
    jmp vfs_empty

vmstat_header db "bios(K)",9,"proc(K)",9,"ticks",9,"switch",9,"syscall",13,10,0
%ifdef CF_COMMAND_OVERLAYS
vmstat_interrupt_header db "interrupt",9,"vector",9,"total",9,"rate",13,10
                        db "irq0: attimer0",9,"0x20",9,0
vmstat_clock_rate db 9,"100",13,10,0
vmstat_totals:
    dw ticks, vmstat_clocks
    dw switch_count, vmstat_switches
    dw syscall_count, vmstat_calls
    dw pic_strays, vmstat_pic_strays
%ifdef CF_NATIVE_SOCKETS
    dw nic_rx_overruns, vmstat_ne_overruns
%endif
    dw ata_sectors_read, vmstat_reads
    dw ata_sectors_written, vmstat_writes
    dw ata_errors, vmstat_errors
    dw 0
vmstat_clocks db " clock interrupts",13,10,0
vmstat_switches db " context switches",13,10,0
vmstat_calls db " system calls",13,10,0
vmstat_pic_strays db " PIC strays",13,10,0
%ifdef CF_NATIVE_SOCKETS
vmstat_ne_overruns db " ne0 overruns",13,10,0
%endif
vmstat_reads db " ATA sectors read",13,10,0
vmstat_writes db " ATA sectors written",13,10,0
vmstat_errors db " ATA transfer errors",13,10,0
%endif
clear_escape db 27,"[H",27,"[J",0

; Entries are UID index, tty index, and login/logout seconds since boot.
; A tty's active-entry pointer is cleared if the ring overwrites its entry.
login_history_open:
    pusha
    mov di, [login_head]
%ifdef CF_COMMAND_OVERLAYS
    call login_history_stamp
    mov [session_stamp_date+bx], dx
    mov [session_stamp_time+bx], ax
    mov [ss:LOGIN_STAMP_OFFSET+di], dx
    mov [ss:LOGIN_STAMP_OFFSET+di+2], ax
    xor ax, ax
    mov [ss:LOGIN_STAMP_OFFSET+di+4], ax
    mov [ss:LOGIN_STAMP_OFFSET+di+6], ax
%endif
    mov si, [ss:LOGIN_HISTORY_OFFSET+di+2]
    mov ax, di
    inc ax
    cmp [login_current+si], ax
    jne .store
    mov word [login_current+si], 0
.store:
    mov [login_current+bx], ax
    mov ax, [session_user+bx]
    mov [ss:LOGIN_HISTORY_OFFSET+di], ax
    mov [ss:LOGIN_HISTORY_OFFSET+di+2], bx
    mov ax, [uptime_seconds]
    mov [ss:LOGIN_HISTORY_OFFSET+di+4], ax
    mov word [ss:LOGIN_HISTORY_OFFSET+di+6], -1
    add di, LOGIN_HISTORY_BYTES
    cmp di, LOGIN_HISTORY_BYTES*LOGIN_HISTORY_COUNT
    jb .next
    xor di, di
.next:
    mov [login_head], di
%ifdef CF_COMMAND_OVERLAYS
    mov byte [disk_log_dirty], 1
%endif
    cmp word [login_used], LOGIN_HISTORY_COUNT
    jae .done
    inc word [login_used]
.done:
    popa
    ret

login_history_close:
    pusha
    mov di, [login_current+bx]
    test di, di
    jz .done
    dec di
    mov ax, [uptime_seconds]
%ifdef CF_COMMAND_OVERLAYS
    cmp ax, -1                  ; Preserve the open-record marker at rollover.
    jne .elapsed
    dec ax
.elapsed:
%endif
    mov [ss:LOGIN_HISTORY_OFFSET+di+6], ax
    mov word [login_current+bx], 0
%ifdef CF_COMMAND_OVERLAYS
    call login_history_stamp
    mov [ss:LOGIN_STAMP_OFFSET+di+4], dx
    mov [ss:LOGIN_STAMP_OFFSET+di+6], ax
    mov byte [disk_log_dirty], 1
%endif
.done:
    popa
    ret

%ifdef CF_COMMAND_OVERLAYS
login_history_stamp:
    call spool_clock_stamp
    jnc .done
    xor ax, ax
    xor dx, dx
.done:
    ret
%endif

proc_last:
%ifdef CF_COMMAND_OVERLAYS
    mov si, [bp+F_BX]           ; Zero is the newest row.
    xor ax, ax
    cmp si, [login_used]
    jae .return
    mov di, [bp+F_DX]
    cmp di, USER_BYTES-LOGIN_HISTORY_BYTES-LOGIN_STAMP_BYTES
    ja syscall.invalid
    mov es, [user_alias+bx]
    inc si
    shl si, 3
    neg si
    add si, [login_head]
    jns .slot
    add si, LOGIN_HISTORY_BYTES*LOGIN_HISTORY_COUNT
.slot:
    mov ax, LOGIN_HISTORY_CLOSED
    cmp word [ss:LOGIN_HISTORY_OFFSET+si+6], -1
    jne .copy
    dec ax
    mov bx, [ss:LOGIN_HISTORY_OFFSET+si+2]
    lea cx, [si+1]
    cmp cx, [login_current+bx]
    jne .copy
    dec ax
.copy:
    add si, LOGIN_HISTORY_OFFSET
    mov cx, LOGIN_HISTORY_BYTES/2
    ss rep movsw
    add si, LOGIN_STAMP_OFFSET-LOGIN_HISTORY_OFFSET-LOGIN_HISTORY_BYTES
    mov cx, LOGIN_STAMP_BYTES/2
    ss rep movsw
.return:
    jmp sys_return
%else
    call get_tty
    mov si, last_header
    call tty_puts
    mov cx, [login_used]
    mov di, [login_head]
.next:
    jcxz .done
    test di, di
    jnz .prior
    mov di, LOGIN_HISTORY_BYTES*LOGIN_HISTORY_COUNT
.prior:
    sub di, LOGIN_HISTORY_BYTES
    mov si, [ss:LOGIN_HISTORY_OFFSET+di]
    shl si, 1
    mov si, [login_names+si]
    call tty_puts
    mov si, who_space
    call tty_puts
    mov si, [ss:LOGIN_HISTORY_OFFSET+di+2]
    mov si, [tty_names+si]
    call tty_puts
    mov si, who_space
    call tty_puts
    mov ax, [ss:LOGIN_HISTORY_OFFSET+di+4]
    call kdecimal
    mov si, last_separator
    call tty_puts
    mov ax, [ss:LOGIN_HISTORY_OFFSET+di+6]
    cmp ax, -1
    je .online
    call kdecimal
    mov si, kernel_newline
    jmp .print
.online:
    mov si, last_online
.print:
    call tty_puts
    loop .next
.done:
    jmp vfs_empty

last_header db "USER    TTY     LOGIN - LOGOUT (seconds since boot)",13,10,0
last_separator db " - ",0
last_online db "still logged in",13,10,0
%endif
