overlay_make_options:
    cmp byte [si], '-'
    jne .done
    cmp word [si], '-V'
    je .query_raw
    cmp word [si], '-v'
    je .query_expanded
    cmp word [si], '-D'
    je .define
    mov bx, U(make_search_count)
    cmp word [si], '-I'
    je .directory
    inc bx
    cmp word [si], '-m'
    je .directory
    lea bx, [si+1]
    xor ax, ax
.flag:
    mov dl, [bx]
    cmp dl, ' '
    jbe .consume
    cmp dl, 'n'
    jne .question
    or al, 1
    jmp .next
.question:
    cmp dl, 'q'
    jne .silent
    or al, MAKE_DRY_QUERY
    jmp .next
.silent:
    cmp dl, 's'
    jne .ignore
    or ah, MAKE_RECIPE_SILENT
    jmp .next
.ignore:
    cmp dl, 'i'
    jne .environment
    or ah, MAKE_RECIPE_IGNORE
    jmp .next
.environment:
    cmp dl, 'e'
    jne .done
    or ah, MAKE_ENV_OVERRIDE
.next:
    inc bx
    jmp .flag
.consume:
    test ax, ax
    jz .done
    or [U(make_dry_run)], ax
    mov si, bx
    call skip_spaces
    jmp overlay_make_options
.query_raw:
    and byte [U(make_mode)], ~MAKE_QUERY_EXPAND
    jmp short .query
.query_expanded:
    or byte [U(make_mode)], MAKE_QUERY_EXPAND
.query:
    add si, 2
    call skip_spaces
    cmp byte [si], '-'
    je .invalid
    call shell_path_word
    jc .invalid
    mov bx, [U(make_query_end)]
    cmp bx, U(make_rule_text)+LINE_MAX-3
    ja .invalid
    mov [bx], dx
    sub di, dx
    mov [bx+2], di
    add bx, 4
    mov [U(make_query_end)], bx
    jmp overlay_make_options
.directory:
    cmp byte [bx], MAKE_PATH_BYTES
    jae .invalid
    add si, 2
    call skip_spaces
    cmp byte [si], '-'
    je .invalid
    push bx
    call shell_path_word
    pop bx
    jc .invalid
    sub di, dx
    jz .invalid
    cmp di, FILE_NAME
    jae .invalid
    xor ax, ax
    mov al, [bx]
    add byte [bx], 2
    sub bx, U(make_search_count)
    shl bx, MAKE_PATH_SHIFT
    add bx, ax
    mov [U(make_search_paths)+bx], dx
    jmp overlay_make_options
.define:
    add si, 2
    call skip_spaces
    call shell_path_word
    jc .invalid
    push si
    mov si, dx
    call make_name_end
    jc .bad_define
    cmp byte [bx], 0
    jne .bad_define
    mov cx, bx
    sub cx, si
    mov di, [U(make_define_size)]
    add di, U(make_manifest_buffer)
    mov ax, di
    add ax, cx
    add ax, 3
    cmp ax, U(make_manifest_buffer)+MAKE_MANIFEST_MAX
    ja .bad_define
    rep movsb
    mov ax, '=1'
    stosw
    mov al, 10
    stosb
    sub di, U(make_manifest_buffer)
    mov [U(make_define_size)], di
    pop si
    jmp overlay_make_options
.bad_define:
    pop si
    jmp .invalid
.done:
    xor ax, ax
    ret
.invalid:
    mov ax, 1
    ret
