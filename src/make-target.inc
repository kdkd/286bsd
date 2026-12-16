; Tail-call the selected resident handler. Ordinary target lists stay with
; the manifest because recipes and compiler commands reuse the input line.
overlay_make_select_target:
    test byte [U(make_mode)], MAKE_MAIN_TARGETS
    jnz .main
    mov dx, U(cmd_make.world)
    cmp byte [si], 0
    je .execute
    mov di, U(make_world)
    call same
    je .execute
    mov dx, U(build_world)
    mov di, U(make_buildworld)
    call same
    je .execute
    mov dx, U(cmd_make.default_kernel)
    mov di, U(make_buildkernel)
    call same
    je .execute
    mov di, U(make_kernel)
    call same
    je .execute
    mov dx, U(cmd_make.kernel)
    mov bx, U(make_kernel_space)
    call asm_prefix
    jnc .execute
    mov dx, U(make_program_rule)
    mov bx, si
.scan:
    cmp byte [bx], 0
    je .execute
    cmp byte [bx], ' '
    jbe .list
    inc bx
    jmp .scan
.main:
    and byte [U(make_mode)], ~MAKE_MAIN_TARGETS
.list:
    mov di, U(make_manifest_buffer)+1
    add di, [U(make_manifest_size)]
    mov bx, di
.copy:
    cmp di, U(make_manifest_buffer)+MAKE_MANIFEST_MAX
    jae make_rule_error
    lodsb
    stosb
    test al, al
    jnz .copy
    ; Save the target list with the manifest across recursive recipes.
    mov ax, di
    sub ax, U(make_manifest_buffer)
    mov [U(make_saved_manifest_bytes)], ax
    mov si, bx
    mov bx, di
    sub bx, si
    dec bx
    mov dx, U(make_cli_targets)
.execute:
    jmp dx

overlay_make_ignored:
    mov ax, cx
    ; An interrupted build must unwind even for a recipe marked to ignore errors.
    cmp ax, 130
    je .done
    push ax
    say make_ignored_prefix
    pop ax
    call print_number
    say make_ignored_suffix
    xor ax, ax
.done:
    ret

make_ignored_prefix db "*** Error code ",0
make_ignored_suffix db " (ignored)",13,10,0
