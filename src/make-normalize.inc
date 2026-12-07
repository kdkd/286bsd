%define MAKE_SOURCE_BYTES (MAKE_MANIFEST_MAX+1)
%define MAKE_SOURCE_FRAME (MAKE_SOURCE_BYTES+FILE_NAME)
%define MAKE_INCLUDE_DEPTH 3
%define MAKE_INCLUDE_COUNT 8
%define MAKE_JOIN_BYTES (2*FILE_NAME)

make_include_line equ cc_source+(MAKE_INCLUDE_DEPTH+1)*MAKE_SOURCE_FRAME
make_include_path equ make_include_line+LINE_MAX+1
%if (MAKE_INCLUDE_DEPTH+1)*MAKE_SOURCE_FRAME+LINE_MAX+1+MAKE_JOIN_BYTES > CC_SOURCE_MAX+1
    %error Make include frames exceed the compiler workspace
%endif

; SI is an explicit filename or zero for the default lookup.
overlay_make_load_manifest:
    test si, si
    jnz .local
    mov si, U(make_local_path)
    call file_kind
    mov si, U(make_local_path)
    jnc .local
    mov si, U(make_manifest_path)
    jmp .load
.local:
    mov byte [U(make_local)], 1
.load:
    mov bp, U(cc_source)
    mov word [U(make_output_end)], U(make_manifest_buffer)
    mov byte [U(make_includes)], 0
    call make_read_manifest
    jc make_rule_error

; Fold continued rules and assignments in place after the includes.
; Recipe text stays intact for the shell.
    mov si, U(make_manifest_buffer)
    mov di, si
    mov cx, [U(make_output_end)]
    sub cx, si
.line:
    jcxz .done
    cmp byte [si], 9
    je .recipe
.rule:
    jcxz .done
    lodsb
    dec cx
    cmp al, 10
    je .newline
    cmp al, '#'
    je .comment
    cmp al, 92
    jne .put
    jcxz .put
    cmp byte [si], '#'
    je .escaped
    cmp byte [si], 92
    je .pair
    cmp byte [si], 10
    je .continue
    cmp cx, 2
    jb .put
    cmp word [si], 0x0a0d
    jne .put
    inc si
    dec cx
.continue:
    inc si
    dec cx
    mov al, ' '
.indent:
    jcxz .put
    cmp byte [si], ' '
    je .trim
    cmp byte [si], 9
    jne .put
.trim:
    inc si
    dec cx
    jmp .indent
.pair:
    stosb
.escaped:
    lodsb
    dec cx
.put:
    stosb
    jmp .rule
.comment:
    jcxz .done
    lodsb
    dec cx
    cmp al, 10
    jne .comment
.newline:
    stosb
    jmp .line
.recipe:
    lodsb
    stosb
    dec cx
    cmp al, 10
    je .line
    jcxz .done
    jmp .recipe
.done:
    mov byte [di], 0
    sub di, U(make_manifest_buffer)
    mov [U(make_manifest_size)], di
    ; Select the implicit goal while this overlay is already loaded.
    cmp byte [U(make_local)], 0
    je .ready
    mov byte [U(make_default_name)], 0
    call make_first_target
.ready:
    jmp ok

%include "make-first.inc"

; Each frame stores one file and the directory from which it was read.
make_read_manifest:
    call resolve_path
    jc .bad
    lea di, [bp+MAKE_SOURCE_BYTES]
    mov bx, di
    call copy_string
    mov si, bx
    mov di, bp
    mov cx, MAKE_MANIFEST_MAX
    push bp
    call read_small_file
    pop bp
    jc .bad
    mov byte [di], 0
    lea di, [bp+MAKE_SOURCE_BYTES]
    mov bx, di
.directory:
    mov al, [di]
    test al, al
    jz .ready
    inc di
    cmp al, '/'
    jne .directory
    mov bx, di
    jmp .directory
.ready:
    mov byte [bx], 0
    mov si, bp
.next:
    call next_text_line
    jc .done
    push si
    push cx
    call make_manifest_line
    pop cx
    pop si
    jnc .next
.bad:
    stc
    ret
.done:
    clc
    ret

; Include directives are expanded before any recipe is run.
make_manifest_line:
    mov cx, si
    sub cx, di
    mov si, di
    cmp byte [si], 9
    je .append
.leading:
    cmp byte [si], ' '
    jne .directive
    inc si
    jmp .leading
.directive:
    mov dx, bx
    mov bx, U(make_include_token)
    call asm_prefix
    jc .ordinary
    cmp byte [si], ' '
    ja .ordinary
    sub dx, si
    add dx, di
    cmp dx, LINE_MAX
    ja .bad
    mov cx, dx
    mov di, U(make_include_line)
    rep movsb
    mov byte [di], 0
    mov si, U(make_include_line)
    call skip_spaces
    cmp byte [si], '"'
    jne .bad
    call shell_path_word
    jc .bad
    cmp byte [si], 0
    je .include
    cmp byte [si], '#'
    jne .bad
.include:
    cmp byte [U(make_includes)], MAKE_INCLUDE_COUNT
    jae .bad
    cmp bp, U(cc_source)+MAKE_INCLUDE_DEPTH*MAKE_SOURCE_FRAME
    jae .bad
    inc byte [U(make_includes)]
    mov si, dx
    cmp byte [si], '/'
    je .read
    mov di, U(make_include_path)
    lea si, [bp+MAKE_SOURCE_BYTES]
    call copy_string
    dec di
    mov si, dx
.join:
    cmp di, U(make_include_path)+MAKE_JOIN_BYTES
    jae .bad
    lodsb
    stosb
    test al, al
    jnz .join
    mov si, U(make_include_path)
.read:
    push bp
    add bp, MAKE_SOURCE_FRAME
    call make_read_manifest
    pop bp
    jc .bad
    mov di, [U(make_output_end)]
    cmp di, U(make_manifest_buffer)
    je .done
    cmp byte [di-1], 10
    je .done
    mov si, U(make_include_newline)
    mov cx, 1
    jmp .append
.ordinary:
    mov si, di
.append:
    mov di, [U(make_output_end)]
    mov ax, di
    add ax, cx
    cmp ax, U(make_manifest_buffer)+MAKE_MANIFEST_MAX
    ja .bad
    rep movsb
    mov [U(make_output_end)], di
.done:
    clc
    ret
.bad:
    stc
    ret

make_include_token db ".include",0
make_include_newline db 10
make_output_end dw 0
make_includes db 0
