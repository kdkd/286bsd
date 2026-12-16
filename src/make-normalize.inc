%define MAKE_SOURCE_DIR 2
%define MAKE_SOURCE_DATA (MAKE_SOURCE_DIR+FILE_NAME)
%define MAKE_INCLUDE_COUNT 8
%define MAKE_JOIN_BYTES (2*FILE_NAME)
%define MAKE_PATH_SHIFT 3
%define MAKE_PATH_BYTES (1 << MAKE_PATH_SHIFT)
%define MAKE_SOURCE_TRAILER (LINE_MAX+1+MAKE_JOIN_BYTES+2*MAKE_PATH_BYTES)
%define MAKE_LINE_TEXT 1
%define MAKE_LINE_COMMENT 2
%assign MAKE_LINE_ESCAPE 3
%assign MAKE_LINE_VERBATIM 4

make_include_line equ cc_source+CC_SOURCE_MAX+1-MAKE_SOURCE_TRAILER
make_include_path equ make_include_line+LINE_MAX+1
make_search_paths equ make_include_path+MAKE_JOIN_BYTES
make_system_paths equ make_search_paths+MAKE_PATH_BYTES
%if CC_SOURCE_MAX+1-MAKE_SOURCE_TRAILER <= (MAKE_SOURCE_DATA+1)*(MAKE_INCLUDE_COUNT+1)
    %error Make include frames exceed the compiler workspace
%endif

; SI is an explicit filename or zero for the default lookup.
; DI points to command-line assignments and the requested target.
overlay_make_load_manifest:
    mov byte [U(make_manifest_full)], 0
    mov word [U(make_cli_start)], 0
    push si
    mov si, di
    mov di, U(world_queue)
    call make_cli_assignments
    pop ax
    jc make_rule_error
    sub di, U(world_queue)
    mov [U(make_cli_size)], di
    push si
    mov si, ax
    test si, si
    jnz .explicit
    mov si, U(make_bsd_path)
    call make_find_main
    jnc .local
    mov si, U(make_local_path)
    call make_find_main
    jnc .local
    mov si, U(make_manifest_path)
    jmp .load
.explicit:
    call make_find_main
    jc .read_error
.local:
    mov byte [U(make_local)], 1
.load:
    mov bp, U(cc_source)
    mov word [U(make_rule_name)], U(empty_string)
    mov byte [U(make_rule_text)], 0
    call make_clear_outdated
    mov ax, [U(make_define_size)]
    add ax, U(make_manifest_buffer)
    mov [U(make_output_end)], ax
    mov byte [U(make_includes)], 0
    call make_read_manifest
    jc .read_error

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
    call make_expand_rule_names
    jc .read_error
    mov cx, [U(make_cli_size)]
    mov ax, di
    add ax, cx
    cmp ax, U(make_manifest_buffer)+MAKE_MANIFEST_MAX
    ja .full
    mov [U(make_cli_start)], di
    mov si, U(world_queue)
    rep movsb
    mov word [U(make_cli_size)], 0
    mov byte [di], 0
    sub di, U(make_manifest_buffer)
    mov [U(make_manifest_size)], di
    inc di
    mov [U(make_saved_manifest_bytes)], di
    pop si
    mov bp, U(make_query_names)
    cmp bp, [U(make_query_end)]
    jne .query
    cmp byte [si], 0
    jne .selected
    cmp byte [U(make_local)], 0
    je .selected
    mov si, U(make_main_target)
    call make_rule
    jc .first
    jcxz .first
    cmp byte [si], '='
    je .first
    cmp cx, LINE_MAX
    ja make_rule_error
    mov di, U(build_args)
    mov dx, MAKE_REFERENCE_DEPTH
    call make_recipe_text
    jc overlay_make_recipe.invalid
    mov byte [di], 0
    mov si, U(build_args)
    call skip_spaces
    cmp byte [si], 0
    je .first
    or byte [U(make_mode)], MAKE_MAIN_TARGETS
    jmp .selected
.first:
    call make_first_target
    jc make_rule_error
.selected:
    mov dx, U(make_select_target)
    jmp ok
.query:
    mov si, [bp]
    mov cx, [bp+2]
    call make_recipe_variable
    jc overlay_make_recipe.invalid
    test byte [U(make_mode)], MAKE_QUERY_EXPAND
    jz .print_query
    mov di, U(build_args)
    mov dx, MAKE_REFERENCE_DEPTH
    call make_recipe_text
    jc overlay_make_recipe.invalid
    mov si, U(build_args)
    mov cx, di
    sub cx, si
.print_query:
    mov dx, si
    mov bx, cx
    call write_bytes
    say newline
    add bp, 4
    cmp bp, [U(make_query_end)]
    jb .query
    mov dx, U(ok)
    jmp ok
.full:
    inc byte [U(make_manifest_full)]
.read_error:
    pop di
    cmp byte [U(make_manifest_full)], 0
    je make_rule_error
    say make_manifest_limit
    mov ax, 1
    ret

make_manifest_full db 0
make_manifest_limit db "make: manifest too large",13,10,0
make_main_target db ".MAIN",0

%include "make-first.inc"

; Resolve rule names against preceding assignments and the command line.
; The folded manifest in compiler scratch is the input for the second pass.
make_expand_rule_names:
    mov si, U(make_manifest_buffer)
    mov cx, di
    sub cx, si
    push cx
    mov di, U(cc_source)
    rep movsb
    pop cx
    mov si, U(cc_source)
    mov bp, U(make_manifest_buffer)
.line:
    call next_text_line
    jc .done
    mov ax, bp
    sub ax, U(make_manifest_buffer)
    mov [U(make_manifest_size)], ax
    push si
    push cx
    call make_expand_rule_line
    pop cx
    pop si
    jnc .line
    ret
.done:
    mov di, bp
    clc
    ret

make_expand_rule_line:
    push si                    ; Physical end, including the line ending.
    mov si, di
    mov cx, bx
    call make_rule_separator
    jc .literal
    call make_phony_rule
    mov ah, 0
    adc ah, 0
    jz .phony
    lea bx, [si-1]             ; Only expand the name before the colon.
    jmp .span
.phony:
    add bx, di                 ; Expand the entire .PHONY declaration.
.span:
    mov si, di
    mov cx, bx
    sub cx, si
    jcxz .literal
    push cx
    mov al, '$'
    repne scasb
    pop cx
    mov di, si
    jne .literal
    push ax
    push bx
    mov di, U(build_args)
    mov dx, MAKE_REFERENCE_DEPTH
    call make_recipe_text
    pop bx
    pop ax
    jc .invalid
    mov si, U(build_args)
    mov cx, di
    sub cx, si
    test ah, ah
    jz .copy_name
    call make_rule_names
    jc .invalid
.copy_name:
    call make_write_rule_span
    jc .invalid
    mov di, bx
.literal:
    pop cx
    mov si, di
    sub cx, si
    jmp make_write_rule_span
.invalid:
    pop si
    stc
    ret

; Find the top-level colon while skipping recipes, assignments and the
; delimiters inside make references. SI ends just past a rule separator.
make_rule_separator:
    cmp byte [si], 9
    je .missing
.scan:
    jcxz .missing
    lodsb
    dec cx
    cmp al, '='
    je .missing
    cmp al, ':'
    je .colon
    cmp al, '$'
    jne .scan
    jcxz .missing
    mov al, [si]
    cmp al, '$'
    je .literal
    cmp al, '('
    je .paren
    cmp al, '{'
    jne .scan
    mov ah, '}'
    jmp .reference
.paren:
    mov ah, ')'
.reference:
    inc si
    dec cx
    mov dx, MAKE_REFERENCE_DEPTH
    call make_reference_end
    jnc .scan
    ret
.literal:
    inc si
    dec cx
    jmp .scan
.colon:
    jcxz .found
    cmp byte [si], '='
    je .missing
.found:
    clc
    ret
.missing:
    stc
    ret

make_rule_names:
.leading:
    jcxz .bad
    cmp byte [si], ' '
    ja .end
    inc si
    dec cx
    jmp .leading
.end:
    mov di, si
    add di, cx
.trim:
    cmp byte [di-1], ' '
    ja .names
    dec di
    dec cx
    jmp .trim
.names:
    mov di, si
    mov dx, cx
    xor ah, ah
.name:
    mov al, [di]
    cmp al, ':'
    je .bad
    cmp al, ' '
    je .blank
    cmp al, 9
    je .blank
    cmp al, ' '
    jb .bad
    inc ah
    cmp ah, FILE_NAME
    jae .bad
    jmp .next
.blank:
    xor ah, ah
.next:
    inc di
    dec dx
    jnz .name
    clc
    ret
.bad:
    stc
    ret

make_write_rule_span:
    mov di, bp
    mov ax, di
    add ax, cx
    cmp ax, U(make_manifest_buffer)+MAKE_MANIFEST_MAX
    ja .full
    rep movsb
    mov bp, di
    clc
    ret
.full:
    stc
    ret

; Decode command-line assignments once into the idle dependency buffer.
; Lookups read them after file assignments, including inside conditionals.
make_cli_assignments:
.word:
    call make_assignment_name
    jc .done
    push di
    call shell_path_word
    pop di
    jc .full
    mov bx, si
    mov si, dx
    mov al, 10
.append:
    cmp di, U(world_queue)+LINE_MAX
    jae .full
    stosb
    lodsb
    test al, al
    jnz .append
    mov si, bx
    jmp .word
.done:
    call shell_path_quoted
    jnc .ready
    ; The clock-linking operand is a pathname, including any spaces.
    push si
    mov bx, U(make_kernel_space)
    call asm_prefix
    jc .target_names
    call skip_spaces
    push di
    call shell_path_word
    pop di
    pop si
    jc .full
    jnz .full
.ready:
    clc
    ret
.target_names:
    pop si
    jmp make_decode_cli_targets
.full:
    stc
    ret

; Rule names are single words. Decode quoted names into the input span,
; closing the gaps left by quoting before the target walker uses it.
make_decode_cli_targets:
    push di
    push si
    mov di, si
.target:
    push di
    call shell_decode_word
    pop bx
    jc .invalid
    cmp bx, di
    je .invalid
.byte:
    cmp byte [bx], ' '
    jbe .invalid
    inc bx
    cmp bx, di
    jb .byte
    call skip_spaces
    cmp byte [si], 0
    je .finish
    mov al, ' '
    stosb
    jmp .target
.finish:
    mov byte [di], 0
    clc
    jmp .restore
.invalid:
    stc
.restore:
    pop si
    pop di
    ret

; Return the equals sign in BX if the command word begins an assignment.
make_assignment_name:
    call make_name_end
    jc .missing
    cmp byte [bx], '='
    je .ready
.missing:
    stc
    ret
.ready:
    clc
    ret

; Return BX at the end of an ordinary variable name.
make_name_end:
    mov bx, si
    mov al, [bx]
    sub al, '0'
    cmp al, 9
    jbe .missing
.name:
    mov al, [bx]
    call cc_id_char
    jc .equals
    inc bx
    jmp .name
.equals:
    cmp bx, si
    je .missing
    clc
    ret
.missing:
    stc
    ret

; Pack the open files into compiler scratch. Each frame starts with the
; next free offset and the canonical directory of its file.
make_read_manifest:
    mov cx, U(make_include_line)-MAKE_SOURCE_DATA-1
    sub cx, bp
    jbe .full
    call resolve_path
    jc .bad
    lea di, [bp+MAKE_SOURCE_DIR]
    mov bx, di
    call copy_string
    mov si, bx
    lea di, [bp+MAKE_SOURCE_DATA]
    push bp
    push cx
    push si
    push di
    cmp cx, MAKE_MANIFEST_MAX
    jbe .input
    mov cx, MAKE_MANIFEST_MAX
.input:
    call read_small_file
    pop dx
    pop si
    pop cx
    jnc .read
    jz .read
    mov di, dx
    add cx, di
    call make_compact_manifest
.read:
    pop bp
    jc .bad
    mov cx, di
    lea si, [bp+MAKE_SOURCE_DATA]
    sub cx, si
    mov byte [di], 0
    inc di
    mov [bp], di
    lea di, [bp+MAKE_SOURCE_DIR]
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
    push word [U(make_condition_depth)]
    push word [U(make_condition_disabled)]
    push word [U(make_condition_arms)]
    xor ax, ax
    mov [U(make_condition_depth)], ax
    mov [U(make_condition_disabled)], ax
    mov [U(make_condition_arms)], ax
.next:
    call next_text_line
    jc .done
    push si
    push cx
    call make_manifest_line
    pop cx
    pop si
    jnc .next
    jmp .restore_conditions
.full:
    inc byte [U(make_manifest_full)]
.bad:
    stc
    ret
.done:
    cmp word [U(make_condition_depth)], 1
    cmc
.restore_conditions:
    pop word [U(make_condition_arms)]
    pop word [U(make_condition_disabled)]
    pop word [U(make_condition_depth)]
    ret

; Retry oversized files without comment text. Keep newlines and preserve
; recipe and directive text for their own parsers.
make_compact_manifest:
    push di
    push cx
    call stream_open
    pop bp
    pop di
    jc .done
    xor bx, bx
    xor dx, dx
.chunk:
    push bp
    push bx
    push dx
    push di
    call [U(stream_read)]
    pop di
    pop dx
    pop bx
    pop bp
    jc .done
    test cx, cx
    jnz .byte
    jmp .end
.byte:
    lodsb
    test al, al
    jz .end
    cmp bl, MAKE_LINE_COMMENT
    je .comment
    cmp bl, MAKE_LINE_TEXT
    je .text
    cmp bl, MAKE_LINE_ESCAPE
    je .escaped
    test bl, bl
    jnz .emit
    cmp al, '#'
    je .begin_comment
    cmp al, ' '
    je .space
    cmp al, 10
    je .emit
    ; Retain indentation for rules and distinguish recipes at column one.
    mov bh, al
    mov ax, bp
    sub ax, di
    cmp dx, ax
    jae .full
    push cx
    mov cx, dx
    mov al, ' '
    rep stosb
    pop cx
    mov al, bh
    xor bh, bh
    mov bl, MAKE_LINE_VERBATIM
    cmp al, 9
    je .emit
    cmp al, '.'
    je .emit
    cmp al, '-'
    je .emit
    mov bl, MAKE_LINE_TEXT
.text:
    cmp al, 92
    je .escape
    test bh, bh
    jz .unquoted
    cmp al, bh
    jne .emit
    xor bh, bh
    jmp .emit
.unquoted:
    cmp al, '#'
    je .begin_comment
    cmp al, '"'
    je .quote
    cmp al, 39
    jne .emit
.quote:
    mov bh, al
    jmp .emit
.escape:
    mov bl, MAKE_LINE_ESCAPE
    jmp .emit
.escaped:
    mov bl, MAKE_LINE_TEXT
.emit:
    cmp di, bp
    jae .full
    stosb
    cmp al, 10
    jne .next
    xor bx, bx
    xor dx, dx
.next:
    dec cx
    jnz .byte
    jmp .chunk
.space:
    cmp dx, CC_SOURCE_MAX
    ja .next
    inc dx
    jmp .next
.begin_comment:
    mov bl, MAKE_LINE_COMMENT
.comment:
    cmp al, 10
    je .emit
    jmp .next
.end:
    clc
.done:
    ret
.full:
    inc byte [U(make_manifest_full)]
    stc
    ret

; Include directives are expanded before any recipe is run.
make_manifest_line:
    mov cx, si
    sub cx, di
    mov si, di
    cmp byte [si], 9
    je .ordinary
.leading:
    cmp byte [si], ' '
    jne .directive
    inc si
    jmp .leading
.directive:
    cmp byte [si], '#'
    je .comment_line
    pusha
    add bx, di
    push word [bx]
    push bx
    mov byte [bx], 0
    call make_condition_line
    pop bx
    pop dx
    mov [bx], dl
    popa
    jc .bad
    jnz .done
    cmp word [U(make_condition_disabled)], 0
    jne .done
    mov dx, bx
    xor ax, ax
    cmp byte [si], '-'
    jne .dot_include
    mov al, 2
    inc si
    jmp .include_word
.dot_include:
    cmp byte [si], '.'
    jne .ordinary
    inc si
    cmp byte [si], 's'
    jne .include_word
    inc ax
    inc si
.include_word:
    mov [U(make_optional_include)], al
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
    mov byte [U(make_include_style)], 0
    cmp byte [si], '<'
    je .angle
    cmp byte [si], '"'
    je .path
    cmp byte [U(make_optional_include)], 2
    jne .bad
.path:
    call shell_path_word
    jc .bad
    jmp .trailing
.angle:
    inc byte [U(make_include_style)]
    inc si
    mov dx, si
.angle_byte:
    lodsb
    test al, al
    jz .bad
    cmp al, '>'
    jne .angle_byte
    mov byte [si-1], 0
    call skip_spaces
.trailing:
    cmp byte [si], 0
    je .include
    cmp byte [si], '#'
    jne .bad
.include:
    ; Quoted words are decoded first so spaces in an expanded path stay
    ; part of the filename. Only preceding assignments are visible here.
    mov ax, [U(make_output_end)]
    sub ax, U(make_manifest_buffer)
    mov [U(make_manifest_size)], ax
    mov si, dx
    mov di, si
    xor al, al
    mov cx, -1
    repne scasb
    not cx
    dec cx
    mov di, U(build_args)
    mov dx, MAKE_REFERENCE_DEPTH
    call make_recipe_text
    jc .bad
    mov byte [di], 0
    mov si, U(build_args)
    cmp byte [si], 0
    je .bad
    cmp byte [si], '/'
    je .exact
    cmp byte [U(make_include_style)], 0
    jne .system
    lea si, [bp+MAKE_SOURCE_DIR]
    call make_join_include
    jnc .read
    call make_find_search
    jmp .found
.system:
    call make_find_system
    jmp .found
.exact:
    call make_manifest_exists
.found:
    jnc .read
    cmp byte [U(make_optional_include)], 0
    jne .done
    jmp .bad
.read:
    cmp byte [U(make_includes)], MAKE_INCLUDE_COUNT
    jae .bad
    inc byte [U(make_includes)]
    push bp
    mov bp, [bp]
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
.comment_line:
    cmp word [U(make_condition_disabled)], 0
    jne .done
    ; A comment still ends a preceding backslash continuation.
    mov si, U(make_include_newline)
    mov cx, 1
    jmp .append
.ordinary:
    cmp word [U(make_condition_disabled)], 0
    jne .done
    mov si, di
.append:
    mov di, [U(make_output_end)]
    mov ax, di
    add ax, cx
    cmp ax, U(make_manifest_buffer)+MAKE_MANIFEST_MAX
    ja .overflow
    rep movsb
    mov [U(make_output_end)], di
.done:
    clc
    ret
.overflow:
    inc byte [U(make_manifest_full)]
.bad:
    stc
    ret

; Relative -f operands and local Makefile names use the quoted search order.
make_find_main:
    cmp byte [si], '/'
    je make_manifest_exists
    call make_manifest_exists
    jnc .done
    mov di, U(build_args)
    call copy_string
    jmp make_find_search
.done:
    ret

make_find_search:
    mov bx, U(make_search_paths)
    mov al, [U(make_search_count)]
    call make_find_directories
    jc make_find_system
    ret
make_find_system:
    mov al, [U(make_system_count)]
    test al, al
    jnz .custom
    mov si, U(make_system_directory)
    jmp make_join_include
.custom:
    mov bx, U(make_system_paths)
    jmp make_find_directories

make_find_directories:
    xor ah, ah
    mov cx, ax
.next:
    jcxz make_join_include.missing
    push cx
    push bx
    mov si, [bx]
    call make_join_include
    pop bx
    pop cx
    jnc .found
    add bx, 2
    sub cx, 2
    jmp .next
.found:
    ret

make_join_include:
    mov di, U(make_include_path)
    call copy_string
    dec di
    cmp byte [di-1], '/'
    je .name
    mov al, '/'
    stosb
.name:
    mov si, U(build_args)
    cmp byte [si], 0
    je .missing
.copy:
    cmp di, U(make_include_path)+MAKE_JOIN_BYTES
    jae .missing
    lodsb
    stosb
    test al, al
    jnz .copy
    mov si, U(make_include_path)
    jmp make_manifest_exists
.missing:
    stc
    ret

make_manifest_exists:
    push bp
    push si
    call file_kind
    pop si
    jnc .done
    ; Mounted source files are available through the stream reader.
    push si
    call resolve_path
    jc .restore
    call stream_open
.restore:
    pop si
.done:
    pop bp
    ret

make_include_token db "include",0
make_bsd_path db "BSDmakefile",0
make_include_newline db 10
make_output_end dw 0
make_includes db 0
make_optional_include db 0
make_include_style db 0
make_system_directory db "/usr/share/mk",0

%include "make-condition.inc"
