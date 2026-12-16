; Recursion saves the active manifest, requested targets, and recipe line.
; The kernel keeps these blocks private to the current terminal.
MAKE_FRAME_BYTES equ FILE_CAPACITY+1
%if MAKE_MANIFEST_MAX+1+make_state_bytes+3*(LINE_MAX+1) > ROOT_BUFFER_BYTES
    %error Make recursion state exceeds its scratch buffer
%endif

overlay_make_save_state:
    push si
    mov di, U(root_buffer_a)
    mov si, U(make_program_target)
    mov cx, make_state_bytes
    rep movsb
    mov si, U(make_manifest_buffer)
    mov cx, [U(make_saved_manifest_bytes)]
    rep movsb
    mov si, U(world_queue)
    mov cx, 2*(LINE_MAX+1)
    rep movsb
    mov si, U(build_args)
    mov cx, LINE_MAX+1
    rep movsb
    mov dx, U(root_buffer_a)
    mov si, di
    sub si, dx
.save:
    mov cx, si
    cmp cx, MAKE_FRAME_BYTES
    jbe .block
    mov cx, MAKE_FRAME_BYTES
.block:
    mov bx, SCRIPT_FRAME_SAVE
    sys SYS_SCRIPT_FRAME
    test ax, ax
    js .rollback
    add dx, cx
    sub si, cx
    jnz .save
    mov ax, di
    sub ax, U(root_buffer_a)
    mov byte [U(make_recipe_active)], 0
    mov byte [U(make_build_depth)], 0
    pop si
    ret
.rollback:
    sub dx, U(root_buffer_a)
    mov cx, dx
    jcxz .full
    call make_read_frames
.full:
    pop si
    say make_frames_full
    mov ax, 1
    ret

overlay_make_restore_state:
    call make_read_frames
    mov si, U(root_buffer_a)
    mov di, U(make_program_target)
    mov cx, make_state_bytes
    rep movsb
    mov di, U(make_manifest_buffer)
    mov cx, [U(make_saved_manifest_bytes)]
    rep movsb
    mov di, U(world_queue)
    mov cx, 2*(LINE_MAX+1)
    rep movsb
    mov di, U(build_args)
    mov cx, LINE_MAX+1
    rep movsb
    jmp ok

make_read_frames:
    mov ax, cx
    dec ax
    and ax, -MAKE_FRAME_BYTES
    mov dx, U(root_buffer_a)
    add dx, ax
    sub cx, ax
    push ax
    mov bx, SCRIPT_FRAME_RESTORE
    sys SYS_SCRIPT_FRAME
    pop cx
    test ax, ax
    js .corrupt
    jcxz .done
    jmp make_read_frames
.done:
    ret
.corrupt:
    sys SYS_FAULT

make_frames_full db "make: no space for a recursive invocation",13,10,0

overlay_make_world_report:
    say built_world
    jmp ok
built_world db "Built userland targets",13,10,0

overlay_make_rule_error:
    say make_manifest_error
    mov ax, 1
    test byte [U(make_dry_run)], MAKE_DRY_QUERY
    jz .done
    inc ax
.done:
    ret
make_manifest_error db "make: bad or missing rule",13,10,0
