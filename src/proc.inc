; The first row of process slots holds session leaders. Worker slots can
; belong to any terminal in the split-shell kernel.
drop_session:
    test bx, bx
    jz .done
    cmp bx, [tftpc_owner]
    jne .dns
    mov byte [tftpc_state], 0
.dns:
    cmp bx, [dns_owner]
    jne .ping
    mov byte [dns_status], 0
.ping:
    cmp bx, [ping_owner]
    jne .clear
    mov byte [ping_state], 0
.clear:
    call login_history_close
    mov word [session_user+bx], 0
    call command_address
    mov byte [ss:di], 0
%ifdef CF_EXTENDED_IO
    call spool_capture_release
%endif
%ifdef CF_COMMAND_OVERLAYS
    call spool_pipe_drop_input
    call spool_stage_release
    call script_frames_release
    call vfs_close_handles
    call capture_group_reset
%ifdef CF_AS_STORAGE
    call spool_work_release
%endif
%endif
    mov word [capture_on+bx], 0
    mov di, bx
    shr di, 1
    mov byte [linked_ready+di], 0
%ifdef CF_COMMAND_OVERLAYS
    mov di, 2*TTY_COUNT-2
.children:
    call next_tty_worker
    jc .closed
    pusha
    mov bx, di
    call vfs_close_worker
    call swap_release
    popa
    mov word [active+di], 0
    jmp .children
.closed:
    mov word [active+bx], 0
%else
    push bx
    add bx, 2*TTY_COUNT
    call vfs_close_worker
    call swap_release
    add bx, 2*TTY_COUNT
    call vfs_close_worker
    call swap_release
    pop bx
    mov word [active+bx], 0
    mov word [active+bx+2*TTY_COUNT], 0
    mov word [active+bx+4*TTY_COUNT], 0
%endif
.done:
    ret

%ifdef CF_COMMAND_OVERLAYS
; BX is the terminal slot. Start DI just before the first slot to inspect.
next_tty_worker:
    add di, 2
    cmp di, 2*PROC_COUNT
    jae .end
    cmp [process_ttys+di], bx
    jne next_tty_worker
    cmp word [active+di], 0
    je next_tty_worker
    clc
    ret
.end:
    stc
    ret
%endif

alloc_child:
    cmp bx, 2*TTY_COUNT
    jae .full
%ifdef CF_COMMAND_OVERLAYS
    mov si, bx
%endif
    add bx, 2*TTY_COUNT
    cmp word [active+bx], 0
    je .free
    add bx, 2*TTY_COUNT
%if PROC_COUNT < 3*TTY_COUNT
    cmp bx, 2*PROC_COUNT
    jae .pool
%endif
    cmp word [active+bx], 0
    je .free
%ifdef CF_COMMAND_OVERLAYS
.pool:
    mov bx, 2*TTY_COUNT
.borrow:
    cmp word [active+bx], 0
    je .free
    add bx, 2
    cmp bx, 2*PROC_COUNT
    jb .borrow
%endif
.full:
    stc
    ret
.free:
%ifdef CF_COMMAND_OVERLAYS
    mov [process_ttys+bx], si
%endif
    clc
    ret

proc_spin:
    call alloc_child
    jc syscall.invalid
    call swap_claim
    jc syscall.invalid
    mov word [ss:WORKER_KIND_OFFSET+bx], 1
    mov dx, spin_entry
    call init_process
    jmp return_child

proc_exec:
    mov dx, [bp+F_BX]
    cmp dx, USER_BYTES-EXEC_LAUNCH_BYTES
    ja .invalid
    mov ax, [user_alias+bx]
    call alloc_child
    jc .invalid
    mov es, ax
%ifdef CF_COMMAND_OVERLAYS
    mov di, dx
    xor cx, cx
    mov cl, [es:di+EXEC_LAUNCH_ARGC]
    dec cx
    cmp cx, EXEC_ARG_COUNT-1
    ja .invalid
    mov word [execl_large_break], 0
    test byte [es:di+EXEC_LAUNCH_FLAGS], EXEC_LAUNCH_PATH
    jz .embedded
    push bx
    push ax
    mov bx, [current]
    mov si, [bp+F_DX]
    call exec_stage_path
    pop ax
    pop bx
    jc .invalid
    cmp word [execl_large_break], 0
    je .invalid
    jmp .create
.embedded:
%endif
    mov si, [bp+F_DX]
    test si, si
    jne .validate_file
    cmp byte [es:executable_ready], 0
    je .invalid
    jmp .create
.invalid:
    jmp syscall.invalid
.validate_file:
    mov cx, [bp+F_CX]
    cmp cx, EXEC_HEADER
    jb .invalid
%ifdef CF_EXTENDED_IO
    cmp cx, EXEC_IMAGE_MAX
%else
    cmp cx, FILE_CAPACITY
%endif
    ja .invalid
    mov di, si
    add di, cx
    jc .invalid
    cmp di, USER_BYTES
    ja .invalid
%ifdef CF_COMMAND_OVERLAYS
    call exec_validate
    jc .invalid
%else
    cmp word [es:si], EXEC_MAGIC
    jne .invalid
    mov dx, [es:si+2]
    test dx, dx
    jz .invalid
    cmp dx, EXEC_TEXT_BYTES
    ja .invalid
    cmp word [es:si+6], EXEC_TAG
    je .text_valid
%ifdef CF_EXTENDED_IO
    cmp word [es:si+6], EXEC_PREVIOUS_TAG
    jne .legacy
    cmp dx, EXEC_PREVIOUS_TEXT_BYTES
    jbe .text_valid
    jmp .invalid
.legacy:
%endif
    cmp word [es:si+6], EXEC_LEGACY_TAG
    jne .invalid
%ifdef CF_EXTENDED_IO
    cmp dx, EXEC_LEGACY_TEXT_BYTES
    ja .invalid
%endif
.text_valid:
    mov di, [es:si+4]
    cmp di, executable_end-literal_buffer
    ja .invalid
    add dx, di
    add dx, EXEC_HEADER
    cmp dx, cx
    jne .invalid
%endif
.create:
%ifdef CF_COMMAND_OVERLAYS
    cmp word [execl_large_break], 0
    je .bank
    push ax
    push ds
    pop es
    mov dx, WORKER_BYTES
    call worker_map_limit
    pop ax
    jmp .init
.bank:
%endif
    call swap_claim
    jc .invalid
.init:
    mov dx, run_entry
    call init_process
%ifdef CF_COMMAND_OVERLAYS
    mov es, ax
    mov di, [bp+F_BX]
    test byte [es:di+EXEC_LAUNCH_FLAGS], EXEC_LAUNCH_BACKGROUND
    jnz .copy
    mov byte [ss:VGA_WORKER_ALLOWED+bx], 1
.copy:
    mov dx, [execl_large_break]
    test dx, dx
    jz .cached
    mov [ss:WORKER_BREAKS+bx-2*TTY_COUNT], dx
    push ds
    pop es
    call worker_data_limit
.cached:
%endif
    mov dx, [user_alias+bx]
    push ds
    mov ds, ax
    mov es, dx
%ifdef CF_COMMAND_OVERLAYS
    mov dx, [cs:execl_large_break]
    test dx, dx
    jz .ordinary
    push ds
    call exec_copy_large
    pop ds
    mov dx, 3
    jmp .args
.ordinary:
%endif
    test si, si
    jnz .copy_file
    mov si, executable
    mov di, worker_text
    mov cx, literal_buffer-executable
    rep movsb
    mov di, worker_literals
    mov cx, executable_end-literal_buffer
    rep movsb
    mov dx, 2
    jmp .args
.copy_file:
%ifdef CF_COMMAND_OVERLAYS
    call exec_copy_image
%else
    mov cx, [si+2]
    mov dx, [si+4]
    mov di, worker_literals
%ifdef CF_EXTENDED_IO
    cmp word [si+6], EXEC_TAG
    je .literal_dest
    mov di, worker_text+EXEC_PREVIOUS_TEXT_BYTES
%endif
    cmp word [si+6], EXEC_LEGACY_TAG
    jne .literal_dest
    sub di, EXEC_PREVIOUS_TEXT_BYTES-EXEC_LEGACY_TEXT_BYTES
.literal_dest:
    push di
    add si, EXEC_HEADER
    mov di, worker_text
    rep movsb
    pop di
    mov cx, dx
    rep movsb
%endif
    mov dx, 3
.args:
    mov si, [bp+F_BX]
    push dx
    lodsw
%ifdef CF_COMMAND_OVERLAYS
    cmp word [si+EXEC_LAUNCH_INPUT-2], 0
    je .input_buffer
    mov ax, WORKER_INPUT_STREAM
    jmp .input_length
.input_buffer:
%endif
    cmp ax, -1
    je .input_length
    cmp ax, WORKER_PIPE_BYTES
    ja .empty_input
    mov cx, ax
    lodsw
    mov dx, ax
    add dx, cx
    jc .empty_input
    cmp dx, USER_BYTES
    ja .empty_input
    mov si, ax
    mov di, worker_input
    mov ax, cx
    rep movsb
    jmp .input_length
.empty_input:
    xor ax, ax
.input_length:
    mov [es:worker_input_size], ax
    pop dx
    mov si, [bp+F_BX]
%ifdef CF_COMMAND_OVERLAYS
    xor ax, ax
    mov al, [si+EXEC_LAUNCH_ARGC]
    mov [es:worker_argc], ax
%endif
    add si, EXEC_LAUNCH_HEADER
    mov di, worker_args
    mov cx, EXEC_SHELL_ARG_BYTES
    rep movsb
    mov byte [es:di-1], 0
%ifdef CF_COMMAND_OVERLAYS
    cmp dx, 3
    jne .init_worker
    call record_worker_command
.init_worker:
    call copy_worker_environment
%endif
    call vfs_init_worker
    pop ds
%ifdef CF_COMMAND_OVERLAYS
    push dx
    call vfs_inherit_shell
    call vfs_bind_input
    jc .bound
    call vfs_bind_output
.bound:
    pop dx
    jc .input_error
%endif
    mov [ss:WORKER_KIND_OFFSET+bx], dx
%ifdef CF_EXTENDED_IO
    cmp dx, 3
    jne return_child
    call spool_exec_bind
%endif
%ifdef CF_COMMAND_OVERLAYS
    jmp return_child
.input_error:
    call vfs_close_worker
    call swap_release
    mov word [active+bx], 0
    mov ax, -2
    jmp sys_return
%endif
return_child:
    mov ax, bx
    shr ax, 1
    inc ax
    jmp sys_return

; A shell selects its session's worker, or its first job with PID zero.
; A native worker can select only a child it created.
select_child:
%ifndef CF_COMMAND_OVERLAYS
    cmp bx, 2*TTY_COUNT
    jae .missing
%endif
    mov ax, [bp+F_BX]
    test ax, ax
    jz .first
    dec ax
    cmp ax, TTY_COUNT
    jb .missing
    cmp ax, PROC_COUNT
    jae .missing
    shl ax, 1
    mov si, ax
%ifdef CF_COMMAND_OVERLAYS
    cmp bx, 2*TTY_COUNT
    jb .session
    cmp [ss:WORKER_PARENT_OFFSET+si], bx
    jne .missing
    jmp .owned
.session:
%endif
    tty_slot si
    cmp si, bx
    jne .missing
%ifdef CF_COMMAND_OVERLAYS
.owned:
%endif
    mov bx, ax
    jmp .test
.first:
%ifdef CF_COMMAND_OVERLAYS
    cmp bx, 2*TTY_COUNT
    jae .missing
    mov di, 2*TTY_COUNT-2
.next:
    call next_tty_worker
    jc .missing
    cmp word [ss:WORKER_PARENT_OFFSET+di], 0
    jne .next
    mov bx, di
    jmp .found
%else
    add bx, 2*TTY_COUNT
    cmp word [active+bx], 0
    jne .found
    add bx, 2*TTY_COUNT
%endif
.test:
    cmp word [active+bx], 0
    je .missing
.found:
    clc
    ret
.missing:
    stc
    ret

proc_kill:
    mov word [bp+F_DX], JOB_TERM
proc_jobctl:
    call select_child
    jc syscall.invalid
    mov ax, [bp+F_DX]
    cmp ax, JOB_STOP
    je .stop
    cmp ax, JOB_CONT
    je .continue
    cmp ax, JOB_INT
    je .interrupt
%ifdef CF_COMMAND_OVERLAYS
    cmp ax, JOB_CHECK
    je .ok
    cmp ax, JOB_KILL
    je .kill
    cmp ax, JOB_TTY_INT
    je .interrupt_tree
%endif
    cmp ax, JOB_TERM
    jne syscall.invalid
    mov ax, 143
    jmp .terminate
.interrupt:
    mov ax, 130
%ifdef CF_COMMAND_OVERLAYS
    jmp .terminate
.kill:
    mov ax, 137
    jmp .terminate
.interrupt_tree:
    cmp word [ss:WORKER_PARENT_OFFSET+bx], 0
    jne syscall.invalid
    cmp byte [active+bx], PROC_DONE
    je syscall.invalid
    ; Closing the worker follows the live child slots for this keypress.
    inc byte [tty_interrupt_tree]
    mov ax, 130
    call worker_terminate
    dec byte [tty_interrupt_tree]
    jmp .ok
%endif
.terminate:
    cmp word [active+bx], PROC_DONE
    je syscall.invalid
    call worker_terminate
    jmp .ok
.stop:
%ifdef CF_NATIVE_SOCKETS
    call dns_cancel_worker
%endif
%ifdef CF_COMMAND_OVERLAYS
    call vga_release_worker
%endif
    cmp word [active+bx], PROC_RUN
    je .resident_stop
    cmp word [active+bx], PROC_SLEEP_WAIT
    je .resident_stop
    cmp word [active+bx], PROC_SLEEP_SWAPPED
    jne syscall.invalid
    mov word [active+bx], PROC_SWAPPED
    jmp .ok
.resident_stop:
    mov word [active+bx], PROC_STOP
    jmp .ok
.continue:
    cmp word [active+bx], PROC_SWAPPED
    jne .resident
    call swap_in
    jc syscall.invalid
    jmp .runnable
.resident:
    cmp word [active+bx], PROC_STOP
    jne syscall.invalid
.runnable:
    cmp word [ss:WORKER_SLEEPING_OFFSET+bx], 0
    je .run
    call worker_wait_pending
    jnc .run
    mov word [active+bx], PROC_SLEEP_WAIT
    jmp .ok
.run:
    mov word [ss:WORKER_SLEEPING_OFFSET+bx], 0
    mov word [active+bx], PROC_RUN
.ok:
    jmp vfs_empty

; AX holds the shell status, 128 plus the terminating signal number.
worker_terminate:
    mov [ss:WORKER_STATUS_OFFSET+bx], ax
%ifdef CF_COMMAND_OVERLAYS
    sub ax, 128
    mov [ss:WORKER_TERMSIG_OFFSET+bx], ax
%endif
worker_finish:
    call vfs_close_worker
    call swap_release
%ifdef CF_COMMAND_OVERLAYS
    ; Parent slots have a zero high byte. Orphans have a high byte of 0xff.
    mov al, [ss:WORKER_PARENT_OFFSET+bx+1]
    not al
    and al, PROC_DONE
    mov [active+bx], al
%else
    mov word [active+bx], PROC_DONE
%endif
    ret

proc_wait:
    call select_child
    jc .missing
%ifdef CF_COMMAND_OVERLAYS
    cmp word [ss:WORKER_PARENT_OFFSET+bx], 0
    jne .missing
%endif
    cmp word [active+bx], PROC_RUN
    je .running
    cmp word [active+bx], PROC_SLEEP_WAIT
    je .running
    cmp word [active+bx], PROC_SLEEP_SWAPPED
    je .running
    mov ax, -2
    cmp word [active+bx], PROC_STOP
    je sys_return
    cmp word [active+bx], PROC_SWAPPED
    je sys_return
    mov ax, [ss:WORKER_STATUS_OFFSET+bx]
    mov word [active+bx], 0
    jmp sys_return
.running:
%ifdef CF_COMMAND_OVERLAYS
    cmp word [bp+F_CX], WAIT_BACKGROUND
    je syscall.invalid
    cmp word [bp+F_BX], 0
    je .capture
    mov byte [ss:VGA_WORKER_ALLOWED+bx], 1
.capture:
%endif
    tty_slot_from di, bx
    cmp word [capture_on+di], 0
    je syscall.invalid
    cmp word [capture_on+di], 3
    je .pipe_closed
%ifdef CF_COMMAND_OVERLAYS
    cmp word [capture_on+di], CAPTURE_PIPE_CLOSED
    je .pipe_closed
%endif
    cmp word [capture_size+di], PIPE_CAPACITY
    jbe syscall.invalid
.pipe_closed:
    call worker_finish
    mov word [active+bx], 0
    mov ax, 141
    jmp sys_return
.missing:
    mov ax, -3
    jmp sys_return

proc_exit:
    cmp bx, 2*TTY_COUNT
    jb syscall.invalid
    xor ax, ax
    mov al, [bp+F_BX]
    mov [ss:WORKER_STATUS_OFFSET+bx], ax
    call worker_finish
    jmp schedule

proc_ps:
    call get_tty
    mov si, ps_header
%ifdef CF_COMMAND_OVERLAYS
    test byte [bp+F_CX], PS_USER_VIEW
    jz .header
    mov si, ps_user_header
.header:
%endif
    call tty_puts
%ifdef CF_COMMAND_OVERLAYS
    mov di, [bp+F_BX]
    test di, di
    jz .next
    dec di
    cmp di, PROC_COUNT
    jae .missing
    shl di, 1
    cmp word [active+di], 0
    je .missing
    call .show
    jmp .done
.missing:
    mov ax, 1
    jmp sys_return
%else
    xor di, di
%endif
.next:
    cmp word [active+di], 0
    je .skip
%ifdef CF_COMMAND_OVERLAYS
    call .show
%else
    mov si, ps_indent
    call tty_puts
    call show_proc
%endif
.skip:
    add di, 2
    cmp di, 2*PROC_COUNT
    jb .next
.done:
    jmp vfs_empty
%ifdef CF_COMMAND_OVERLAYS
.show:
    test byte [bp+F_CX], PS_USER_VIEW
    jnz .user
    mov si, ps_indent
    call tty_puts
    jmp show_proc
.user:
    call proc_user_column
    call show_proc_details
    call top_cpu_time
    mov al, ' '
    call tty_putchar
    jmp proc_command_name
%endif

proc_jobs:
    call get_tty
%ifdef CF_COMMAND_OVERLAYS
    tty_slot bx
    mov di, 2*TTY_COUNT-2
.next:
    call next_tty_worker
    jc .done
    call show_proc
    jmp .next
%else
    tty_slot_from di, bx
    add di, 2*TTY_COUNT
    cmp word [active+di], 0
    je .next
    call show_proc
.next:
    add di, 2*TTY_COUNT
    cmp word [active+di], 0
    je .done
    call show_proc
%endif
.done:
    jmp vfs_empty

show_proc:
%ifdef CF_COMMAND_OVERLAYS
    call show_proc_details
    jmp proc_command_name

show_proc_details:
%endif
    mov ax, di
    shr ax, 1
    inc ax
    call kdecimal
    mov al, ' '
    call tty_putchar
    tty_slot_from si, di
%ifdef CF_COMMAND_OVERLAYS
    call tty_name
%else
    mov si, [tty_names+si]
%endif
    call tty_puts
    mov al, ' '
    call tty_putchar
    jc .state_end
    mov si, [active+di]
    mov al, [ps_states+si-1]
    call tty_putchar
    jc .state_end
    mov si, ps_state_padding
%ifdef CF_COMMAND_OVERLAYS
    jmp tty_puts
.state_end:
    ret
%else
    call tty_puts
.state_end:
%endif
proc_command_name:
    mov si, ps_shell
    cmp di, 2*TTY_COUNT
%ifdef CF_COMMAND_OVERLAYS
    jb .shell
%else
    jb .name
%endif
    mov si, ps_spin
    cmp word [ss:WORKER_KIND_OFFSET+di], 1
    je .name
    mov si, ps_exec
    cmp word [ss:WORKER_KIND_OFFSET+di], 2
    je .name
%ifdef CF_COMMAND_OVERLAYS
    cmp word [ss:WORKER_KIND_OFFSET+di], 3
    jne .sleep
    imul si, di, WORKER_COMMAND_BYTES/2
    add si, WORKER_COMMAND_OFFSET-TTY_COUNT*WORKER_COMMAND_BYTES
    cmp byte [ss:si], 0
    je .unnamed
.command:
    call tty_puts_stack
    mov si, kernel_newline
    jmp .name
.shell:
    cmp byte [tty_status_direct], 0
    je .name
    mov bx, di
    call command_address
    mov si, di
    jmp .command
.unnamed:
    mov si, ps_named
    jmp .name
.sleep:
%else
    mov si, ps_named
    cmp word [ss:WORKER_KIND_OFFSET+di], 3
    je .name
%endif
    mov si, ps_sleep
.name:
    jmp tty_puts

; ttyv0 starts as root. Other terminals accept the named demo users.
proc_login:
    cmp bx, 2
    jb .invalid
    cmp bx, 2*TTY_COUNT
    jae .invalid
    cmp word [session_user+bx], 0
    jne .invalid
    mov di, [bp+F_DX]
    cmp di, USER_BYTES-10
    ja .invalid
    mov es, [user_alias+bx]
    mov ax, 2
    mov si, login_names+4
.try:
    push di
    push si
    mov si, [si]
.compare:
    cmpsb
    jne .miss
    cmp byte [si-1], 0
    jne .compare
    pop si
    pop di
    mov [session_user+bx], ax
    call note_session_input
    mov [session_login+bx], dx
    call login_history_open
    jmp sys_return
.miss:
    pop si
    pop di
    inc ax
    add si, 2
    cmp ax, 5
    jb .try
.invalid:
    jmp syscall.invalid

proc_identity:
    tty_slot_from si, bx
    mov ax, [session_user+si]
    jmp sys_return

; Workers inherit the terminal account and keep their fork parent until
; reparented to the shell.
proc_getid:
    mov ax, [bp+F_BX]
    cmp ax, 2
    jb .process
    cmp ax, 3
    ja syscall.invalid
    tty_slot_from di, bx
    mov di, [session_user+di]
    shl di, 2
    shl ax, 1
    add di, ax
    mov ax, [process_ids+di-4]
    jmp .return
.process:
    test ax, ax
    jz .pid
    xor ax, ax
    cmp bx, 2*TTY_COUNT
    jb .return
%ifdef CF_COMMAND_OVERLAYS
    mov ax, [ss:WORKER_PARENT_OFFSET+bx]
    test ax, ax
    jg .number
%endif
    tty_slot bx
.pid:
    mov ax, bx
.number:
    shr ax, 1
    inc ax
.return:
    jmp sys_return

process_ids dw 0,0, 0,0, GUEST_UID,GUEST_GID, GAMES_UID,GAMES_GID, OPERATOR_UID,OPERATOR_GID

proc_who:
%ifdef CF_COMMAND_OVERLAYS
    mov di, [bp+F_BX]
    cmp di, -1
    jne .slot
    tty_slot_from di, bx
.slot:
    test di, 1                  ; Require an even offset in the terminal table.
    jnz syscall.invalid
    cmp di, 2*TTY_COUNT
    jae syscall.invalid
    mov [bp+F_DI], di
    mov ax, [session_stamp_date+di]
    mov [bp+F_CX], ax
    mov ax, [session_stamp_time+di]
    mov [bp+F_DX], ax
    mov ax, [session_login+di]
    mov [bp+F_SI], ax
    mov ax, [session_user+di]
    jmp sys_return
%else
    call get_tty
    xor di, di
.next:
    mov si, [session_user+di]
    test si, si
    jz .skip
    shl si, 1
    mov si, [login_names+si]
    call tty_puts
    mov si, who_space
    call tty_puts
    mov si, [tty_names+di]
    call tty_puts
    mov si, who_space
    call tty_puts
    mov ax, [session_login+di]
    call kdecimal
    mov si, who_since
    call tty_puts
.skip:
    add di, 2
    cmp di, 2*TTY_COUNT
    jb .next
    jmp vfs_empty

%endif

boot_memory:
    mov ax, [boot_kib]
    mov di, boot_memory_digits+2
    mov cx, 3
    call boot_decimal
    mov si, boot_memory_msg
    jmp boot_log

boot_log:
    mov di, [boot_count]
    cmp di, 2*BOOT_MESSAGE_COUNT
    jae .emit
    mov [ss:BOOT_MESSAGES_OFFSET+di], si
    add word [boot_count], 2
.emit:
%ifdef CF_COMMAND_OVERLAYS
    test si, si
    jnz kputs
    xor dx, dx
    jmp ata_put_log
%else
    jmp kputs
%endif

proc_dmesg:
    call get_tty
    xor di, di
.next:
    cmp di, [boot_count]
    jae .done
    mov si, [ss:BOOT_MESSAGES_OFFSET+di]
%ifdef CF_COMMAND_OVERLAYS
    call boot_print
%else
    call tty_puts
%endif
    add di, 2
    jmp .next
.done:
%ifdef CF_COMMAND_OVERLAYS
    cmp word [fault_words], 0
    je .return
    mov si, fault_record
    call tty_puts
    mov si, fault_words
    mov cx, 8
.fault_word:
    mov al, ' '
    call tty_putchar
    lodsw
    call kdecimal
    loop .fault_word
    mov si, kernel_newline
    call tty_puts
.return:
%endif
    jmp vfs_empty

%ifdef CF_COMMAND_OVERLAYS
; Copy one dmesg record to a native buffer, including its terminating NUL.
proc_atinfo:
    mov si, [bp+F_BX]
    cmp si, -1
    je .spool
    cmp si, -2
    je npx_sqrt
    cmp si, ATINFO_MEMORY
    je .memory
    cmp si, BOOT_MESSAGE_COUNT
    jae vfs_empty
    shl si, 1
    cmp si, [boot_count]
    jae vfs_empty
    cmp word [bp+F_DX], 0
    je .short
    call vfs_user_buffer
    jc syscall.invalid
    jcxz .short
    mov si, [ss:BOOT_MESSAGES_OFFSET+si]
    push ds
    test si, si
    jnz .byte
    mov si, ATA_LOG_OFFSET
    push ss
    pop ds
.byte:
    lodsb
    stosb
    test al, al
    jz .done
    loop .byte
    pop ds
.short:
    jmp syscall.invalid
.done:
    pop ds
    lea ax, [di-1]
    sub ax, [bp+F_DX]
    jmp sys_return
.spool:
    mov word [bp+F_BX], DISKCTL_SPOOL_COUNTS
    jmp proc_spool_usage
.memory:
    cmp word [bp+F_CX], ATINFO_MEMORY_BYTES
    jne syscall.invalid
    cmp word [bp+F_DX], 0
    je syscall.invalid
    call vfs_user_buffer
    jc syscall.invalid
    xor bx, bx
    xor di, di
.resident:
    call top_resident
    add bx, ax
    add di, 2
    cmp di, 2*PROC_COUNT
    jb .resident
    push bp
    call memory_accounting
    mov si, bp
    pop bp
    push di
    mov di, [bp+F_DX]
    stosw                      ; total
    mov ax, bx
    stosw                      ; resident
    pop ax
    stosw                      ; free worker banks
    mov ax, cx
    stosw                      ; kernel
    mov ax, si
    stosw                      ; reserved
    mov ax, dx
    stosw                      ; unmanaged
    mov ax, ATINFO_MEMORY_BYTES
    jmp sys_return

; The interrupt gate keeps this short operation exclusive. EM keeps ESC
; instructions in user programs from changing the kernel's x87 state.
npx_sqrt:
    test byte [boot_equipment], 2
    jz .invalid
    cmp byte [npx_state], -1
    je .invalid
    cmp word [bp+F_CX], 2
    jne .invalid
    cmp word [bp+F_DX], 0
    je .invalid
    call vfs_user_buffer
    jc .invalid
    mov cx, [es:di]
    test cx, cx
    jns .valid
.invalid:
    jmp syscall.invalid

.valid:
    smsw ax
    push ax
    mov ax, 3                  ; PE and MP, with EM and TS clear.
    lmsw ax
    cmp byte [npx_state], 1
    je .compute

    ; Use no-wait forms until the status and control registers respond.
    ; The x87 bytes also assemble with the native 286BSD assembler.
    mov word [npx_word], -1
.x87_start:
    db 0xdb, 0xe3              ; fninit
    db 0xdb, 0xe4              ; fsetpm (80287 protected-mode format)
    db 0xdd, 0x3e              ; fnstsw word [npx_word]
    dw npx_word
    test word [npx_word], 0xb8ff
    jnz .unavailable
    db 0xd9, 0x3e              ; fnstcw word [npx_word]
    dw npx_word
    mov ax, [npx_word]
    and ax, 0x103f
    cmp ax, 0x003f
    jne .unavailable
    db 0xd9, 0x2e              ; fldcw word [npx_round_down]
    dw npx_round_down
    mov byte [npx_state], 1
.compute:
    mov [npx_word], cx
    db 0xdf, 0x06              ; fild word [npx_word]
    dw npx_word
    db 0xd9, 0xfa              ; fsqrt
    db 0xdf, 0x1e              ; fistp word [npx_word]
    dw npx_word
    db 0x9b                    ; fwait before reading the result
.x87_end:
    mov ax, [npx_word]
    jmp .restore
.unavailable:
    mov byte [npx_state], -1
    mov ax, -1
.restore:
    pop dx
    lmsw dx
    jmp sys_return

npx_round_down dw 0x077f       ; Round toward minus infinity, exceptions masked.

; A CPU can reject ESC even when the BIOS reports a coprocessor. Recover
; only at this kernel operation. User traps use the ordinary fault path.
npx_exception:
    push bp
    mov bp, sp
    cmp word [bp+4], KC
    jne .other
    cmp word [bp+2], npx_sqrt.x87_start
    jb .other
    cmp word [bp+2], npx_sqrt.x87_end
    jae .other
    mov word [bp+2], npx_sqrt.unavailable
    pop bp
    iret
.other:
    pop bp
    jmp exception

; Zero in the boot message table denotes the ATA string in SS.
boot_print:
    test si, si
    jnz tty_puts
ata_put_log:
    mov si, ATA_LOG_OFFSET
    jmp tty_puts_stack
%endif

proc_ifconfig:
    mov cx, [bp+F_CX]
    test cx, cx
    jz .show
    cmp cx, 3
    je .ne_only
    cmp cx, 4
    je .lo_only
%ifdef CF_COMMAND_OVERLAYS
    cmp cx, IFCONFIG_LIST
    je .list
%endif
%ifdef CF_NETMASK
    cmp cx, IFCONFIG_ROUTE
    je proc_route_get
%endif
    test bx, bx
    jnz syscall.invalid
    cmp byte [nic_present], 0
    je syscall.invalid
    mov ax, [bp+F_BX]
    mov dx, [bp+F_DX]
%ifdef CF_NETMASK
    jmp ipv4_apply_config
%else
    cmp al, 0
    je syscall.invalid
    cmp al, 127
    je syscall.invalid
    cmp al, 224
    jae syscall.invalid
    cmp dh, 0
    je syscall.invalid
    cmp dh, 255
    je syscall.invalid
    cmp cx, 2
    je .gateway
    cmp cx, 1
    jne syscall.invalid
    call network_idle
    jne syscall.invalid
    mov [local_ip], ax
    mov [local_ip+2], dx
    cmp ax, [gateway_ip]
    jne .reset_gateway
    cmp dl, [gateway_ip+2]
    jne .reset_gateway
    cmp dh, [gateway_ip+3]
    jne .reset_arp
.reset_gateway:
    mov word [gateway_ip], 0
    mov word [gateway_ip+2], 0
.reset_arp:
    mov byte [arp_cached], 0
    jmp .show
.gateway:
    cmp ax, [local_ip]
    jne syscall.invalid
    cmp dl, [local_ip+2]
    jne syscall.invalid
    cmp dh, [local_ip+3]
    je syscall.invalid
    mov [gateway_ip], ax
    mov [gateway_ip+2], dx
    jmp .done
%endif
.show:
    call get_tty
    mov si, loopback_info
    call tty_puts
    jmp .ne
.lo_only:
    call get_tty
    mov si, loopback_info
    call tty_puts
    jmp .done
.ne_only:
    call get_tty
.ne:
    cmp byte [nic_present], 0
    je .done
    mov si, ne_info
    call tty_puts
    mov si, local_ip
    call kaddress
    mov si, ne_mask
    call tty_puts
%ifdef CF_NETMASK
    mov si, local_mask
    mov cx, 4
.mask_byte:
    lodsb
    call .hex_byte
    loop .mask_byte
    mov si, ne_ether
    call tty_puts
%endif
    xor di, di
.mac:
    mov al, [mac+di]
%ifdef CF_NETMASK
    call .hex_byte
%else
    push ax
    shr al, 4
    call .hex
    pop ax
    and al, 15
    call .hex
%endif
    inc di
    cmp di, 6
    je .printed
    mov al, ':'
    call tty_putchar
    jmp .mac
.printed:
    mov si, kernel_newline
    call tty_puts
.done:
    jmp vfs_empty
%ifdef CF_COMMAND_OVERLAYS
.list:
    call get_tty
    mov si, lo_names
    cmp byte [nic_present], 0
    je .list_print
    mov si, ne_names
.list_print:
    call tty_puts
    jmp .done
%endif
%ifdef CF_NETMASK
.hex_byte:
    push ax
    shr al, 4
    call .hex
    pop ax
    and al, 15
%endif
.hex:
    add al, '0'
    cmp al, '9'
    jbe .digit
    add al, 'a'-'9'-1
.digit:
    jmp tty_putchar

; A zero CX permits DHCP with idle wildcard UDP listeners. An address
; configuration request passes its nonzero interface operation in CX.
network_idle:
    mov di, tcp_sessions
.check:
    cmp byte [ss:di+tcp_state], TCP_LISTEN
    jne .done
%ifdef CF_NATIVE_SOCKETS
    cmp di, tcp_clients
    jb .next
    cmp word [ss:di+tcp_local_port], 0
    jne .done
.next:
%endif
    add di, TCP_SESSION_SIZE
    cmp di, tcp_sessions+TCP_SLOTS*TCP_SESSION_SIZE
    jb .check
    cmp byte [tftp_active], 0
    jne .done
    cmp byte [tftpc_state], TFTPC_READY
    ja .dns_ready
    cmp byte [tftpc_state], 0
    jne .done
.dns_ready:
    cmp byte [ping_state], 0
    jne .done
    cmp byte [dns_status], 0
    jne .done
%ifdef CF_DHCP_LEASE
    cmp byte [dhcp_lease_state], LEASE_LOST
%ifdef CF_NATIVE_SOCKETS
    je .udp
%else
    je .done
%endif
%endif
    cmp byte [dhcp_status], 0
%ifdef CF_NATIVE_SOCKETS
    jne .done
.udp:
    mov di, [tcp_listeners]
.listeners:
    test di, di
    jz udp_user_idle
    cmp word [ss:di+LISTENER_PORT], 0
    jne .done
    mov di, [ss:di+LISTENER_NEXT]
    jmp .listeners
%endif
.done:
    ret

proc_netstat:
    call get_tty
    cmp word [bp+F_BX], 1
    je .interfaces
    cmp word [bp+F_BX], 2
    je .routes
%ifdef CF_NATIVE_SOCKETS
    cmp word [bp+F_BX], 3
    je .statistics
%endif
    mov si, netstat_header
    call tty_puts
%ifdef CF_NATIVE_SOCKETS
    call udp_user_netstat
    call tcp_user_listener_netstat
%endif
    cmp byte [nic_present], 0
    je .done
%ifdef CF_NATIVE_SOCKETS
    call inetd_print_ports
%else
    mov ax, 23
    call tcp_print_builtin_listener
%ifdef CF_HTTP
    mov ax, 80
    call tcp_print_builtin_listener
%endif
    mov ax, 21
    call tcp_print_builtin_listener
    mov si, netstat_tftp_listener
    call tty_puts
%endif
    cmp byte [ftp_armed], 0
    je .connections
    mov ax, 2120
    call tcp_print_builtin_listener
.connections:
    mov di, tcp_sessions
.next:
    cmp byte [ss:di+tcp_state], TCP_OPEN
    jne .skip
    mov si, netstat_tcp
    call tty_puts
    mov ax, [ss:di+tcp_local_port]
    xchg al, ah
    call kdecimal
    mov si, netstat_spacing
    call tty_puts
    lea si, [di+peer_ip]
    call kpeer_address
    mov al, '.'
    call tty_putchar
    mov ax, [ss:di+peer_port]
    xchg al, ah
    call kdecimal
    mov si, netstat_established
    call tty_puts
.skip:
    add di, TCP_SESSION_SIZE
    cmp di, tcp_sessions+TCP_SLOTS*TCP_SESSION_SIZE
    jb .next
.done:
    jmp vfs_empty
.interfaces:
    mov si, interface_header
    call tty_puts
%ifdef CF_NATIVE_SOCKETS
    mov si, interface_loop_row
    call tty_puts
    mov si, loop_input_packets
    mov bx, loop_output_packets
    call .packet_counts
%endif
    cmp byte [nic_present], 0
    je .done
    mov si, interface_row
    call tty_puts
%ifdef CF_NATIVE_SOCKETS
    mov si, nic_input_packets
    mov bx, nic_output_packets
    call .packet_counts
    jmp .done
.packet_counts:
    mov cx, 12
    call kdecimal32.field
    mov si, bx
    call kdecimal32.field
    mov si, kernel_newline
    jmp tty_puts
%else
    mov ax, [nic_input_packets]
    call kdecimal
    mov si, interface_space
    call tty_puts
    mov ax, [nic_output_packets]
    call kdecimal
    mov si, kernel_newline
    call tty_puts
    jmp .done
%endif
%ifdef CF_NATIVE_SOCKETS
.statistics:
    mov cx, NETSTAT_COUNTERS*4
    call vfs_user_span
    jc syscall.invalid
    mov si, netstat_stats_table
    mov cx, NETSTAT_COUNTERS
.counter:
    lodsw
    mov bx, ax
    mov ax, [bx]
    stosw
    mov ax, [bx+2]
    stosw
    loop .counter
    jmp vfs_empty
%endif
.routes:
    mov si, routes_header
    call tty_puts
    cmp byte [nic_present], 0
    je .done
%ifdef CF_NETMASK
    mov ax, [local_ip]
    test ax, ax
    jz .done
    call ipv4_print_network
%else
    mov si, local_ip
    mov cx, 3
    call kaddress_octets
%endif
    mov si, routes_row
    call tty_puts
    cmp word [gateway_ip], 0
    je .done
    mov si, routes_default
    call tty_puts
    mov si, gateway_ip
    call kaddress
    mov si, routes_gateway
    call tty_puts
    jmp .done

; The built-in listeners use either two or four digits for their port.
tcp_print_builtin_listener:
    mov si, netstat_tcp
    call tty_puts
    call kdecimal
    mov si, tcp_listener_state
    cmp ax, 100
    jae .state
    mov si, tcp_listener_padding
.state:
    jmp tty_puts

; A peer address lives in SS. Receive scratch is idle inside the syscall.
kpeer_address:
    mov ax, [ss:si]
    mov [rx_packet], ax
    mov ax, [ss:si+2]
    mov [rx_packet+2], ax
    mov si, rx_packet
kaddress:
    mov cx, 4
kaddress_octets:
    lodsb
    xor ah, ah
    call kdecimal
    dec cx
    jz .done
    mov al, '.'
    call tty_putchar
    jmp kaddress_octets
.done:
    ret

kdecimal:
    pusha
%ifdef CF_COMMAND_OVERLAYS
    xor di, di
    jmp kdecimal_digits

; CX is the minimum width, including leading blanks.
kdecimal_width:
    pusha
    mov di, cx
kdecimal_digits:
%endif
    xor cx, cx
    mov bx, 10
.divide:
    push dx
    xor dx, dx
    div bx
    mov si, dx
    pop dx
    push si
    inc cx
    test ax, ax
    jnz .divide
%ifdef CF_COMMAND_OVERLAYS
    mov al, ' '
.pad:
    cmp di, cx
    jbe .digit
    call tty_putchar
    dec di
    jmp .pad
%endif
.digit:
    pop ax
    add al, '0'
    call tty_putchar
    loop .digit
    popa
    ret

%ifdef CF_COMMAND_OVERLAYS
; Print the unsigned doubleword at DS:SI using two 16-bit divisions.
kdecimal32:
    pusha
%ifdef CF_NATIVE_SOCKETS
    xor cx, cx
    jmp short .width
.field:
    pusha
.width:
    mov bp, cx
%endif
    mov di, dx                  ; Keep the tty while DX holds the quotient.
    mov ax, [si]
    mov dx, [si+2]
    xor cx, cx
    mov bx, 10
.divide:
    mov si, ax
    mov ax, dx
    xor dx, dx
    div bx
    xchg ax, si
    div bx
    push dx
    inc cx
    mov dx, si
    or si, ax
    jnz .divide
    mov dx, di
%ifdef CF_NATIVE_SOCKETS
    mov di, bp
    mov al, ' '
    jmp kdecimal_digits.pad
%else
    jmp kdecimal_digits.digit
%endif
%endif

%ifdef CF_COMMAND_OVERLAYS
; Return the name for doubled terminal slot SI. It is consumed in this syscall.
tty_name:
    push ax
    xchg ax, si
    shr ax, 1
    add al, '0'
    mov ah, 'v'
%ifndef NO_NIC
    cmp al, '0'
    je .ready
    dec al
    mov ah, 'p'
.ready:
%endif
    xchg al, ah
    mov si, tty_name_text
    mov [si+3], ax
    pop ax
    ret
tty_device_text db "/dev/"
tty_name_text db "ttyv0",0
%else
tty_names dw tty_v0,tty_p0,tty_p1,tty_p2
%if TTY_COUNT > CONVENTIONAL_TTYS
    dw tty_p3,tty_p4,tty_p5,tty_p6
%endif
tty_v0 db "ttyv0",0
%ifdef NO_NIC
tty_p0 db "ttyv1",0
tty_p1 db "ttyv2",0
tty_p2 db "ttyv3",0
%else
tty_p0 db "ttyp0",0
tty_p1 db "ttyp1",0
tty_p2 db "ttyp2",0
%if TTY_COUNT > CONVENTIONAL_TTYS
tty_p3 db "ttyp3",0
tty_p4 db "ttyp4",0
tty_p5 db "ttyp5",0
tty_p6 db "ttyp6",0
%endif
%endif
%endif
login_names dw 0,login_root,login_guest,login_games,login_operator
login_root db "root",0
login_guest db "guest",0
login_games db "games",0
login_operator db "operator",0
ps_header db "PID TTY   STAT COMMAND",13,10,0
%ifdef CF_COMMAND_OVERLAYS
ps_user_header db "USER     PID TTY   STAT    TIME COMMAND",13,10,0
%endif
ps_indent db "  ",0
; The letters follow the process state numbers in abi.inc.
ps_states db 'R','T','Z','W','S','W','W'
ps_state_padding db "    ",0
ps_shell db "/bin/sh",13,10,0
ps_spin db "spin",13,10,0
ps_exec db "./a.out",13,10,0
ps_named db "exec",13,10,0
ps_sleep db "sleep",13,10,0
who_space db 9,0
%ifndef CF_COMMAND_OVERLAYS
who_since db "s after boot",13,10,0
%endif
kernel_newline db 13,10,0
loopback_info db "lo0: flags=9<UP,LOOPBACK>",13,10,"        inet 127.0.0.1 netmask 0xff000000",13,10,0
%ifdef CF_COMMAND_OVERLAYS
lo_names db "lo0",13,10,0
ne_names db "lo0 ne0",13,10,0
%endif
ne_info db "ne0: flags=43<UP,BROADCAST,RUNNING>",13,10,"        inet ",0
%ifdef CF_NETMASK
ne_mask db " netmask 0x",0
ne_ether db 13,10,"        ether ",0
%else
ne_mask db " netmask 0xffffff00",13,10,"        ether ",0
%endif
netstat_header db "Proto Local Address       Foreign Address      (state)",13,10,0
%ifdef CF_NATIVE_SOCKETS
netstat_stats_table:
    dw nic_input_packets, nic_output_packets, arp_input_packets
    dw ipv4_input_packets, tcp_input_packets, udp_input_packets, icmp_input_packets
%endif
netstat_tftp_listener db "udp   *.69                *.*",13,10,0
netstat_tcp db "tcp   *.",0
tcp_listener_padding db "  "
tcp_listener_state db "              *.*                  LISTEN",13,10,0
netstat_spacing db "                ",0
netstat_established db "  ESTABLISHED",13,10,0
%ifdef CF_NATIVE_SOCKETS
interface_header db "Name       Ipkts       Opkts",13,10,0
interface_loop_row db "lo0 ",0
interface_row db "ne0 ",0
%else
interface_header db "Name  Ipkts   Opkts",13,10,0
interface_row db "ne0   ",0
interface_space db "       ",0
%endif
routes_header db "Destination       Gateway           Flags   Netif",13,10
              db "127.0.0.0/8       127.0.0.1         U       lo0",13,10,0
%ifdef CF_NETMASK
routes_row db "       link#1            U       ne0",13,10,0
%else
routes_row db ".0/24       link#1            U       ne0",13,10,0
%endif
routes_default db "default           ",0
routes_gateway db "          UG      ne0",13,10,0

; The kernel tags each bounded log message with its session identity and uptime.
proc_logger:
    mov si, [bp+F_DX]
    mov ax, [user_sizes+bx]
    sub ax, LOG_MESSAGE_BYTES
    cmp si, ax
    ja syscall.invalid
    mov ax, [user_alias+bx]
    cmp byte [bp+F_BX], 1
    je proc_wall
    push ax
    mov ax, STORE_SEG
    mov es, ax
    mov di, [log_head]
    add di, LOG_OFFSET
%ifdef CF_COMMAND_OVERLAYS
    push di
    xor ax, ax
    mov cx, LOG_RECORD_BYTES/2
    rep stosw
    pop di
%endif
    mov ax, [uptime_seconds]
    stosw
    tty_slot bx
    mov ax, [session_user+bx]
    stosw
    pop ax
    push ds
    mov ds, ax
    mov cx, LOG_MESSAGE_BYTES
.copy:
    lodsb
    stosb
    test al, al
    jz .commit
    loop .copy
    mov byte [es:di], 0
.commit:
    pop ds
%ifdef CF_COMMAND_OVERLAYS
    mov byte [disk_log_dirty], 1
    inc word [log_sequence]
%endif
    add word [log_head], LOG_RECORD_BYTES
    cmp word [log_head], LOG_BYTES
    jb .count
    mov word [log_head], 0
.count:
    cmp word [log_used], LOG_COUNT
    jae .done
    inc word [log_used]
.done:
    jmp vfs_empty

proc_wall:
    mov es, ax
    mov di, si
    xor bx, bx
.next:
    cmp word [session_user+bx], 0
    je .advance
    call get_tty
    push word [capture_on+bx]
    mov word [capture_on+bx], 0
    mov si, wall_header
    call tty_puts
    mov si, di
    mov cx, 72
.byte:
    es lodsb
    test al, al
    jz .newline
    call tty_putchar
    jc .newline
    loop .byte
.newline:
    mov si, kernel_newline
    call tty_puts
    pop word [capture_on+bx]
.advance:
    add bx, 2
    cmp bx, 2*TTY_COUNT
    jb .next
    jmp vfs_empty

wall_header db 13,10,"Broadcast: ",0

proc_syslog:
    call get_tty
    mov ax, STORE_SEG
    mov es, ax
    mov cx, [log_used]
    inc cx                      ; include the boot record
    xor di, di                  ; logical entries to skip for tail
    mov ax, [bp+F_BX]
    cmp ax, 1
    je .head
%ifdef CF_COMMAND_OVERLAYS
    cmp ax, SYSLOG_FOLLOW_NEXT
    je .follow_next
    cmp ax, SYSLOG_FOLLOW_START
    je .tail
%endif
    cmp ax, 2
    jne .select
.tail:
    mov ax, [bp+F_CX]
    cmp ax, cx
    jae .select
    mov di, cx
    sub di, ax
    mov cx, ax
    jmp .select
%ifdef CF_COMMAND_OVERLAYS
.follow_next:
    mov ax, [log_sequence]
    sub ax, [bp+F_CX]
    jz .done
    mov di, [log_used]
    cmp ax, di
    jbe .follow_count
    mov ax, di
.follow_count:
    mov cx, ax
    jcxz .done
    sub di, cx
    jmp .oldest
%endif
.head:
    mov ax, [bp+F_CX]
    cmp ax, cx
    jae .select
    mov cx, ax
.select:
    jcxz .done
    test di, di
    jnz .skip_boot
    mov si, syslog_boot
    call tty_puts
    dec cx
    jz .done
    jmp .oldest
.skip_boot:
    dec di
.oldest:
    imul di, di, LOG_RECORD_BYTES
    cmp word [log_used], LOG_COUNT
    jb .entry
    add di, [log_head]
    cmp di, LOG_BYTES
    jb .entry
    sub di, LOG_BYTES
.entry:
    mov ax, [es:LOG_OFFSET+di]
    call kdecimal
    mov si, syslog_separator
    call tty_puts
    mov si, [es:LOG_OFFSET+di+2]
    shl si, 1
    mov si, [login_names+si]
    test si, si
    jz .message
    call tty_puts
    mov si, syslog_tag
    call tty_puts
.message:
    lea si, [LOG_OFFSET+di+4]
.message_byte:
    es lodsb
    test al, al
    jz .message_done
    call tty_putchar
    jnc .message_byte
.message_done:
    mov si, kernel_newline
    call tty_puts
    add di, LOG_RECORD_BYTES
    cmp di, LOG_BYTES
    jb .next
    xor di, di
.next:
    loop .entry
.done:
    xor ax, ax
%ifdef CF_COMMAND_OVERLAYS
    cmp word [bp+F_BX], SYSLOG_FOLLOW_START
    jb .return
    cmp word [bp+F_BX], SYSLOG_FOLLOW_NEXT
    ja .return
    mov ax, [log_sequence]
.return:
%endif
    jmp sys_return

syslog_boot db "0 at286 kernel: 286BSD started",13,10,0
syslog_separator db " at286 ",0
syslog_tag db ": ",0

; A command sees a consistent shared /tmp snapshot. Publishing a change
; checks its revision so preemption cannot overwrite another shell's edits.
proc_tmp_read:
    cmp bx, 2*TTY_COUNT
    jae syscall.invalid
    mov es, [user_alias+bx]
    push ds
    mov ax, STORE_SEG
    mov ds, ax
    xor si, si
    mov di, tmp_files
    mov cx, SHARED_SIZE
    rep movsb
    pop ds
    mov ax, [shared_revision]
    jmp sys_return

proc_tmp_commit:
    cmp bx, 2*TTY_COUNT
    jae syscall.invalid
    mov ax, [bp+F_BX]
    cmp ax, [shared_revision]
    jne syscall.invalid
    mov es, [user_alias+bx]
    mov di, tmp_files
    call shared_validate
    jc syscall.invalid
    mov ax, [user_alias+bx]
    push ds
    mov dx, STORE_SEG
    mov es, dx
    mov ds, ax
    mov si, tmp_files
    xor di, di
    mov cx, SHARED_SIZE/2
    call ram_commit
    pop ds
    inc word [shared_revision]
%ifdef CF_ROOT
    mov byte [disk_dirty], 1
%endif
    jmp vfs_empty

shared_validate:
    mov si, shared_prefix
    mov cx, 5
    mov dx, SHARED_COUNT
validate_file_records:
    pusha
    mov bp, cx
    mov bx, si
.record:
    cmp byte [es:di], 0
    je .next
    mov si, bx
    mov cx, bp
    push di
    repe cmpsb
    jne .invalid_prefix
    cmp byte [es:di], 0
    pop di
    je .invalid
    cmp byte [es:di+FILE_NEW], 1
    ja .invalid
    cmp byte [es:di+FILE_KIND], FS_DIR
    je .path
    cmp byte [es:di+FILE_KIND], FS_EXECUTABLE
    je .path
    cmp byte [es:di+FILE_KIND], FS_TEXT
    jne .invalid
.path:
    cmp word [es:di+FILE_LENGTH], FILE_CAPACITY
    ja .invalid
    mov si, di
    mov cx, FILE_NAME
.check:
    cmp byte [es:si], 0
    je .next
    inc si
    loop .check
    jmp .invalid
.next:
    add di, FILE_SIZE
    dec dx
    jnz .record
    popa
    clc
    ret
.invalid:
    popa
    stc
    ret
.invalid_prefix:
    pop di
    jmp .invalid

shared_prefix db "/tmp/"

proc_home_io:
    cmp bx, 2*TTY_COUNT
    jae syscall.invalid
    mov di, [session_user+bx]
    dec di
    cmp di, HOME_ACCOUNTS
    jae syscall.invalid
    imul dx, di, HOME_SIZE
    add dx, SHARED_SIZE
    shl di, 1
    cmp word [bp+F_CX], 0
    je .read
    cmp word [bp+F_CX], 1
    jne syscall.invalid
    mov ax, [bp+F_BX]
    cmp ax, [home_revision+di]
    jne syscall.invalid
    push di
    push dx
    mov si, [home_prefixes+di]
    mov cx, [home_prefix_sizes+di]
    mov dx, FILE_COUNT
    mov es, [user_alias+bx]
    mov di, files
    call validate_file_records
    pop dx
    pop di
    jc syscall.invalid
    push di
    push ds
    mov ax, STORE_SEG
    mov es, ax
    mov ds, [user_alias+bx]
    mov di, dx
    mov si, files
    mov cx, HOME_SIZE/2
    call ram_commit
    pop ds
    pop di
    inc word [home_revision+di]
%ifdef CF_ROOT
    mov byte [disk_dirty], 1
%endif
    jmp vfs_empty
.read:
%ifdef CF_ROOT
    ; Only the first root console refresh may run its startup script.
    test bx, bx
    jnz .copy_home
    cmp byte [startup_seen], 0
    jne .copy_home
    inc byte [startup_seen]
    inc word [bp+F_CX]
.copy_home:
%endif
    push word [home_revision+di]
    mov es, [user_alias+bx]
    push ds
    mov ax, STORE_SEG
    mov ds, ax
    mov si, dx
    mov di, files
    mov cx, HOME_SIZE
    rep movsb
    pop ds
    pop ax
    jmp sys_return

home_prefixes dw home_fs_root,home_fs_guest,home_fs_games,home_fs_operator
home_prefix_sizes dw home_fs_guest-home_fs_root,home_fs_games-home_fs_guest
                  dw home_fs_operator-home_fs_games,home_fs_end-home_fs_operator
home_fs_root db "/root/"
home_fs_guest db "/home/guest/"
home_fs_games db "/home/games/"
home_fs_operator db "/home/operator/"
home_fs_end:
%if home_fs_end-home_fs_operator > HOME_PATH_BYTES
    %error Account home path exceeds the native environment reservation
%endif

; Capture is per terminal so a foreground child and kernel builtins write
; to the same shell buffer. Only the session leader can start or stop it.
proc_capture:
    cmp bx, 2*TTY_COUNT
    jae syscall.invalid
%ifdef CF_COMMAND_OVERLAYS
    mov ax, [bp+F_BX]
    cmp al, CAPTURE_PIPE_DROP
    je .drop_input
    cmp al, CAPTURE_PIPE_NEXT
    je .next_stage
    cmp al, CAPTURE_GROUP_BEGIN
    je capture_group_begin
    cmp al, CAPTURE_GROUP_END
    je capture_group_end
    and ah, 1
    mov [capture_stderr+bx], ah
    test al, al
    jz .start
    cmp al, 2
%else
    cmp word [bp+F_BX], 0
    je .start
    cmp word [bp+F_BX], 2
%endif
    jne .stop
    mov word [capture_on+bx], 2
    jmp .reset
.start:
%ifdef CF_COMMAND_OVERLAYS
    mov ax, [bp+F_BX]
    and ah, (CAPTURE_SPILL_FLAG | CAPTURE_BYTE_FLAG) >> 8
    mov [capture_spill+bx], ah
%endif
    mov word [capture_on+bx], 1
    mov ax, [bp+F_CX]
    cmp ax, -1
%ifdef CF_COMMAND_OVERLAYS
    jne .count
    test byte [capture_spill+bx], CAPTURE_BYTE_FLAG >> 8
    jz .no_limit
.count:
%else
    je .no_limit
%endif
    mov [capture_lines+bx], ax
    test ax, ax
    jnz .reset
    mov word [capture_on+bx], 3
    jmp .reset
.no_limit:
    mov word [capture_lines+bx], 0
.reset:
    mov word [capture_size+bx], 0
    jmp vfs_empty
.stop:
%ifdef CF_EXTENDED_IO
    cmp word [capture_on+bx], CAPTURE_SPOOL
    je spool_capture_end
%endif
    mov word [capture_on+bx], 0
    mov ax, [capture_size+bx]
    cmp ax, PIPE_CAPACITY
    jbe sys_return
    jmp syscall.invalid
%ifdef CF_COMMAND_OVERLAYS
.drop_input:
    call spool_pipe_drop_input
    jmp vfs_empty
.next_stage:
    call spool_pipe_drop_input
    mov word [bp+F_CX], 0
    cmp word [capture_on+bx], CAPTURE_PIPE_SPOOL
    je spool_pipe_end
    cmp word [capture_on+bx], CAPTURE_PIPE_CLOSED
    je spool_pipe_end
    jmp .stop
%endif

; BX is the doubled terminal index; tty_putchar already saved original BX.
capture_byte:
%ifdef CF_EXTENDED_IO
    cmp word [capture_on+bx], CAPTURE_SPOOL
    je spool_capture_byte
%endif
%ifdef CF_COMMAND_OVERLAYS
    cmp word [capture_on+bx], CAPTURE_PIPE_SPOOL
    je spool_capture_byte
%endif
    cmp word [capture_on+bx], 2
    jae .discard
    push di
    push es
    mov di, [capture_size+bx]
    cmp di, PIPE_CAPACITY
    jae .overflow
    mov es, [user_alias+bx]
    mov [es:di+capture_output], al
    inc word [capture_size+bx]
%ifdef CF_COMMAND_OVERLAYS
    call capture_limit_reached
    jnc .done
%else
    cmp al, 10
    jne .done
    cmp word [capture_lines+bx], 0
    je .done
    dec word [capture_lines+bx]
    jnz .done
%endif
    mov word [capture_on+bx], 3
    jmp .done
.overflow:
%ifdef CF_COMMAND_OVERLAYS
    test byte [capture_spill+bx], CAPTURE_SPILL_FLAG >> 8
    jz .full
    call spool_pipe_promote
    jc .full
    pop es
    pop di
    jmp spool_capture_byte
.full:
    and byte [capture_spill+bx], ~(CAPTURE_SPILL_FLAG >> 8)
%endif
    mov word [capture_size+bx], PIPE_CAPACITY+1
.done:
    pop es
    pop di
.discard:
    pop bx
    clc                         ; drain the producer even after overflow
    ret

%ifdef CF_COMMAND_OVERLAYS
; The group writes into a separate terminal buffer while each inner pipe
; continues to use the terminal's ordinary capture and spool state.
capture_group_begin:
    mov cx, [capture_group_base+bx]
    or cx, [capture_on+bx]
    jnz capture_group_invalid
    imul cx, bx, PIPE_CAPACITY/2
    add cx, CAPTURE_GROUP_POOL
    mov [capture_group_base+bx], cx
    mov word [capture_group_size+bx], 0
    and ah, CAPTURE_STDERR_FLAG >> 8
    mov [capture_group_stderr+bx], ah
    jmp vfs_empty

capture_group_end:
    mov si, [capture_group_base+bx]
    test si, si
    jz capture_group_invalid
    call capture_group_reset
    mov cx, [capture_group_size+bx]
    cmp cx, PIPE_CAPACITY
    ja capture_group_invalid
    mov di, capture_output
    mov es, [user_alias+bx]
    push ds
    push ss
    pop ds
    mov ax, cx
    rep movsb
    pop ds
    jmp sys_return

capture_group_invalid:
    jmp syscall.invalid

capture_group_byte:
    push di
    mov di, [capture_group_size+bx]
    cmp di, PIPE_CAPACITY
    ja .done
    je .count
    add di, [capture_group_base+bx]
    mov [ss:di], al
.count:
    inc word [capture_group_size+bx]
.done:
    pop di
    pop bx
    clc
    ret

capture_group_reset:
    xor ax, ax
    mov [capture_group_base+bx], ax
    mov [capture_group_stderr+bx], al
    ret

; Carry marks the byte that completes a bounded capture.
capture_limit_reached:
    cmp al, 10
    je .count
    test byte [capture_spill+bx], CAPTURE_BYTE_FLAG >> 8
    jz .remaining
.count:
    cmp word [capture_lines+bx], 0
    je .remaining
    dec word [capture_lines+bx]
    jnz .remaining
    stc
    ret
.remaining:
    clc
    ret
%endif

proc_sleep_spawn:
    mov ax, [bp+F_BX]
%ifdef CF_COMMAND_OVERLAYS
    cmp ax, SLEEP_MAX_TICKS
%else
    cmp ax, SLEEP_MAX_SECONDS
%endif
    ja syscall.invalid
    call alloc_child
    jc syscall.invalid
    call swap_claim
    jc syscall.invalid
%ifndef CF_COMMAND_OVERLAYS
    imul ax, ax, byte 100
%endif
    add ax, [ticks]
    mov [ss:WORKER_DEADLINE_OFFSET+bx], ax
    mov word [ss:WORKER_KIND_OFFSET+bx], 4
    mov dx, sleep_entry
    call init_process
    jmp return_child

proc_sleep_poll:
    cmp word [ss:WORKER_KIND_OFFSET+bx], 4
    jne syscall.invalid
    mov ax, [ticks]
    sub ax, [ss:WORKER_DEADLINE_OFFSET+bx]
    js sleep_suspend
    jmp vfs_empty

proc_sleep_block:
    cmp bx, 2*TTY_COUNT
    jb syscall.invalid
    mov ax, [bp+F_BX]
    cmp ax, SLEEP_MAX_SECONDS
    ja syscall.invalid
    test ax, ax
    jz sys_return
    imul ax, ax, byte 100
    add ax, [ticks]
    mov [ss:WORKER_DEADLINE_OFFSET+bx], ax
sleep_suspend:
    mov word [bp+F_AX], 0
worker_suspend:
    mov word [ss:WORKER_SLEEPING_OFFSET+bx], 1
worker_wait:
    mov word [active+bx], PROC_SLEEP_WAIT
    jmp schedule

%ifdef CF_NATIVE_SOCKETS
; The open descriptor keeps the socket or listener alive during the wait.
worker_wait_socket:
    mov bx, [current]
    mov [ss:WORKER_SLEEPING_OFFSET+bx], di
    sub word [bp+F_IP], 2
    jmp short worker_wait
%endif

%ifdef CF_COMMAND_OVERLAYS
; A polling shell has no input or status change to handle until the next tick.
proc_tty_pause:
    cmp bx, 2*TTY_COUNT
    jae syscall.invalid
    mov word [bp+F_AX], 0
    jmp syscall.sleep_tick
%endif

; Carry reports a wait that still blocks BX. Socket waits use a kernel
; stack offset larger than the timer marker 1.
worker_wait_pending:
%ifdef CF_NATIVE_SOCKETS
    mov si, [ss:WORKER_SLEEPING_OFFSET+bx]
    cmp si, 1
    jbe .timer
    ; A connect wait holds a session pointer, below the descriptors.
    cmp si, VFS_DESC_BASE
    jb .connecting
    ; TCP listeners are VFS descriptors, which precede the UDP objects.
    cmp si, RAM_OBJECTS
    jb .descriptor
    cmp word [ss:si+UDP_PORT], 0
    je .ready
    cmp word [ss:si+UDP_PENDING], -1
    jne .ready
    jmp short .pending
.descriptor:
    mov di, si
    cmp byte [ss:di], VFS_TCP_LISTENER
    jne .stream
    cmp word [ss:di+LISTENER_PORT], 0
    je .ready
    jmp tcp_listener_open
.timer:
%endif
    mov ax, [ticks]
    sub ax, [ss:WORKER_DEADLINE_OFFSET+bx]
    js .pending
%ifdef CF_NATIVE_SOCKETS
    jmp short .ready
.stream:
    mov si, [ss:di+2]
    call tcp_user_readable
    jc .ready
    jz .pending
%endif
.ready:
    clc
    ret
%ifdef CF_NATIVE_SOCKETS
.connecting:
    cmp byte [ss:si+tcp_state], TCP_SYN_SENT
    jb .ready
%endif
.pending:
    stc
    ret

wake_sleepers:
%ifdef CF_COMMAND_OVERLAYS
    xor bx, bx
%else
    mov bx, 2*TTY_COUNT
%endif
.next:
    cmp word [active+bx], PROC_SLEEP_WAIT
    je .deadline
    cmp word [active+bx], PROC_SLEEP_SWAPPED
    jne .advance
.deadline:
    call worker_wait_pending
    jc .advance
    cmp word [active+bx], PROC_SLEEP_WAIT
    je .wake
    call swap_in
    jc .advance
.wake:
    mov word [ss:WORKER_SLEEPING_OFFSET+bx], 0
    mov word [active+bx], PROC_RUN
.advance:
    add bx, 2
    cmp bx, 2*PROC_COUNT
    jb .next
    mov bx, [current]
    ret

; Stdin bytes come from the waiting session leader. Background workers
; cannot take keystrokes away from the shell or foreground child.
proc_tty_feed:
    call select_child
    jc syscall.invalid
%ifdef CF_COMMAND_OVERLAYS
    mov si, [ss:WORKER_WAIT_OFFSET+bx]
    test si, si
    jz .deliver
    cmp [ss:WORKER_PARENT_OFFSET+si], bx
    jne .deliver
    cmp word [active+si], PROC_DONE
    je .deliver
    mov bx, si
.deliver:
%endif
    cmp word [active+bx], PROC_RUN
%ifdef CF_NATIVE_SOCKETS
    je .native
    ; The input queue belongs to the kernel even while the arena is swapped.
    cmp word [active+bx], PROC_SLEEP_WAIT
    je .native
    cmp word [active+bx], PROC_SLEEP_SWAPPED
%endif
    jne syscall.invalid
%ifdef CF_NATIVE_SOCKETS
.native:
%endif
    cmp word [ss:WORKER_KIND_OFFSET+bx], 2
    jb syscall.invalid
    cmp word [ss:WORKER_KIND_OFFSET+bx], 3
    ja syscall.invalid
    mov dl, [bp+F_DX]
    call tty_queue_byte
%ifdef CF_COMMAND_OVERLAYS
    jnc vfs_empty
    ; Try to deliver an interrupt while the foreground queue is full.
    mov bx, [current]
    jmp syscall.tty_break
%else
    jc syscall.invalid
    jmp vfs_empty
%endif

%ifdef CF_COMMAND_OVERLAYS
; Report foreground activity on the terminal during this system call.
; Bypass capture so a status request leaves redirected output untouched.
proc_tty_status:
    mov di, bx
    call get_tty
    inc byte [tty_status_direct]
    call proc_ps.user
    dec byte [tty_status_direct]
    jmp vfs_empty
%endif

; BX selects the slot, DL is the byte. Carry reports a full queue.
tty_queue_byte:
    mov cl, dl
    mov ax, [tty_feed_state+bx]
    xor dh, dh
    mov dl, ah
    inc ah
    and ah, TTY_FEED_BYTES-1
    cmp ah, al
    je .full
    imul di, bx, TTY_FEED_BYTES/2
    add di, dx
    mov [ss:TTY_FEED_OFFSET+di-TTY_FEED_FIRST*TTY_FEED_BYTES], cl
    mov [tty_feed_state+bx], ax
    clc
    ret
.full:
    stc
    ret

proc_tty_read:
    call tty_take_byte
    jc syscall.invalid
    jmp sys_return

tty_take_byte:
    mov ax, [tty_feed_state+bx]
    cmp ah, al
    je .empty
    xor dh, dh
    mov dl, al
    inc al
    and al, TTY_FEED_BYTES-1
    mov [tty_feed_state+bx], ax
    imul di, bx, TTY_FEED_BYTES/2
    add di, dx
    xor ah, ah
    mov al, [ss:TTY_FEED_OFFSET+di-TTY_FEED_FIRST*TTY_FEED_BYTES]
    clc
    ret
.empty:
    stc
    ret
