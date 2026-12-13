; Run a prepared pair while command overlays remain free to change.
try_native_pipeline:
    call load_pipeline_overlay
    jc .decline
    call overlay_pipe_prepare
    call overlay_execute.clear
    test ax, ax
    jz .open
.decline:
    mov ax, -1
    ret
.open:
    mov al, [U(native_pipe_fds)+2]
    shl al, REDIRECT_FD_SHIFT
    mov [U(stdout_descriptor)], al
    mov word [U(native_pipe_pid)], -1
    mov si, [U(pipeline_origin)]
    call execute_line
    mov byte [U(stdout_descriptor)], 0
    push ax
    mov bx, [U(native_pipe_fds)+2]
    sys SYS_FD_CLOSE
    pop ax
    cmp word [U(native_pipe_pid)], 0
    jle .close
    mov bx, [U(native_pipe_fds)]
    mov [U(input_redirect_path)], bx
    mov word [U(input_disk_path)], U(descriptor_input_name)
    mov si, [U(pipe_stages)]
    call run_pipeline.last
.close:
    push ax
    mov bx, [U(native_pipe_fds)]
    sys SYS_FD_CLOSE
    xor bx, bx
    xchg bx, [U(native_pipe_pid)]
    test bx, bx
    jle .status
    call foreground
    test byte [U(script_options)], SCRIPT_PIPEFAIL
    jz .status
    pop dx
    test dx, dx
    jz .done
    mov ax, dx
    ret
.status:
    pop ax
.done:
    ret

native_pipe_fds dw 0,0
native_pipe_pid dw 0
