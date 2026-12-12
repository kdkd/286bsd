%ifdef NO_NIC
cmd_tftp:
    say tftp_no_nic
    mov ax, 1
    ret
tftp_no_nic db "tftp: no network interface",13,10,0
%else
cmd_tftp:
    call split_argument
    jc .usage
    push bx
    call net_resolve_address
    pop si
    jc net_unknown_host
    mov [U(tftp_request_area)], bx
    mov [U(tftp_request_area)+2], dx
    mov word [U(tftp_request_area)+4], U(cc_source)
    call skip_spaces
    mov bx, U(tftp_get_option)
    call asm_prefix
    jc .usage
    call skip_spaces
    call split_argument
    jc .usage
    mov [U(tftp_local_path)], bx
    mov di, U(tftp_request_area)+TFTPC_META
.name:
    cmp di, U(tftp_request_area)+TFTPC_META+FILE_NAME
    jae .usage
    lodsb
    stosb
    test al, al
    jnz .name
    mov cx, di
    sub cx, U(tftp_request_area)
    mov si, [U(tftp_local_path)]
    call skip_spaces
    cmp byte [si], 0
    je .usage
    call split_argument
    jnc .usage
    mov [U(tftp_local_path)], si
%ifdef CF_SPLIT_SHELL
    mov byte [U(tftp_spool)], 0
    mov word [U(tftp_total)], 0
    xor bx, bx
    cmp word [si], '-'
    je .stream
    push cx
    call spool_target_path
    pop cx
    jc .request
    mov byte [U(tftp_spool)], 1
.stream:
    inc bx
.request:
    mov [U(tftp_streaming)], bl
%endif
    mov dx, U(tftp_request_area)
    sys SYS_TFTP_GET
.status:
    cmp ax, -2
    jne .result
    sys SYS_YIELD
    xor cx, cx
%ifdef CF_SPLIT_SHELL
    xor bx, bx
%endif
    sys SYS_TFTP_GET
    jmp .status
.result:
    test ax, ax
    js .error
%ifdef CF_SPLIT_SHELL
    cmp byte [U(tftp_spool)], 0
    jne .disk
%endif
    mov si, [U(tftp_local_path)]
    cmp word [si], '-'
    je .stdout
    push ax
    call update_file
    pop cx
    jc write_error
    call mark_file_changed
    mov byte [di+FILE_KIND], FS_TEXT
    mov [di+FILE_LENGTH], cx
    add di, FILE_DATA
    mov si, U(cc_source)
    push cx
    rep movsb
    mov byte [di], 0
    pop ax
    call print_number
    say tftp_received
    jmp ok
.stdout:
%ifdef CF_SPLIT_SHELL
    push ax
%endif
    mov cx, ax
    mov dx, U(cc_source)
    call write_span
%ifdef CF_SPLIT_SHELL
    pop ax
    cmp ax, TFTP_BLOCK
    jne .complete
    mov ax, -2
    jmp .status
.complete:
    cmp byte [U(tftp_spool)], 2
    jne ok
    call tftp_close_spool
    test ax, ax
    jnz write_error
    mov ax, [U(tftp_total)]
    call print_number
    say tftp_received
    jmp ok
.disk:
    cmp byte [U(tftp_spool)], 2
    je .count
    push ax
    mov si, [U(tftp_local_path)]
    call spool_target_path
    jc .discard
    xor si, si
    mov cx, SPOOL_REDIRECT
    call spool_write_buffer
    jnz .discard
    mov byte [U(tftp_spool)], 2
    pop ax
.count:
    mov dx, SPOOL_MAX
    sub dx, [U(tftp_total)]
    cmp ax, dx
    ja .oversize
    add [U(tftp_total)], ax
    jmp .stdout
.oversize:
    mov cx, dx
    mov dx, U(cc_source)
    call write_span
    call tftp_cancel
    call tftp_close_spool
    say tftp_spool_limit
    jmp .failed
.discard:
    pop ax
    call tftp_cancel
    jmp write_error
%endif
    jmp ok
.error:
%ifdef CF_SPLIT_SHELL
    call tftp_close_spool
    cmp byte [U(tftp_streaming)], 0
    je .message
    cmp word [U(redirect_path)], 0
    jne .failed
    say tftp_stream_error
    jmp .failed
.message:
%endif
    say tftp_get_error
%ifdef CF_SPLIT_SHELL
.failed:
%endif
    mov ax, 1
    ret
.usage:
    say tftp_get_usage
    mov ax, 1
    ret

%ifdef CF_SPLIT_SHELL
tftp_cancel:
    xor cx, cx
    mov bx, 2
    sys SYS_TFTP_GET
    ret

tftp_close_spool:
    cmp byte [U(tftp_spool)], 2
    jne .closed
    mov byte [U(tftp_spool)], 0
    mov bx, 1
    sys SYS_CAPTURE
    ret
.closed:
    xor ax, ax
    ret
%endif

tftp_get_option db "get ",0
tftp_get_usage db "usage: tftp HOST get REMOTE LOCAL",13,10,0
tftp_get_error db "tftp: transfer failed, busy, or file exceeds 511 bytes",13,10,0
tftp_received db " bytes received",13,10,0
tftp_local_path dw 0
%ifdef CF_SPLIT_SHELL
tftp_stream_error db "tftp: transfer failed or busy",13,10,0
tftp_spool_limit db "tftp: spool limit 65535",13,10,0
tftp_streaming db 0
tftp_spool db 0
tftp_total dw 0
%endif
%endif
