%define ASM_NAME_BYTES 16
%define ASM_SYMBOL_BYTES (ASM_NAME_BYTES+2)
%ifdef CF_COMMAND_OVERLAYS
%define ASM_SYMBOL_COUNT 64
%else
%define ASM_SYMBOL_COUNT 8
%endif

cmd_make:
    cmp byte [U(make_recipe_active)], 0
    jne make_rule_error
%ifdef CF_COMMAND_OVERLAYS
    mov byte [U(make_dry_run)], 0
    call make_read_preview
%endif
    mov di, U(make_bootstrap)
    call same
    je .bootstrap
    mov bx, U(make_bootstrap_space)
    call asm_prefix
    jnc .bootstrap_argument
    mov di, U(make_manifest_path)
    mov byte [U(make_local)], 0
    mov bx, U(make_file_option)
    call asm_prefix
    jc .find_local
    call skip_spaces
    cmp byte [si], 0
    je .usage
    mov byte [U(make_local)], 1
    mov di, si
    call split_argument
    jnc .target_arg
    mov si, U(empty_string)
    jmp .load
.target_arg:
    mov si, bx
    call skip_spaces
%ifdef CF_COMMAND_OVERLAYS
    call make_read_preview
%endif
    jmp .load
.find_local:
%ifdef CF_COMMAND_OVERLAYS
    push si
    xor si, si
    jmp .load_cf
.load:
    push si
    mov si, di
.load_cf:
    call make_load_manifest
    pop si
    test ax, ax
    jnz .done
%else
    push si
    mov si, U(make_local_path)
    call open_file
    jc .global
    mov byte [U(make_local)], 1
    jmp .copy
.global:
    pop si
    mov di, U(make_manifest_path)
.load:
    push si
    mov si, di
    mov di, U(make_manifest_buffer)
    mov cx, MAKE_MANIFEST_MAX
    call read_small_file
    jc .bad_manifest
    jmp .loaded
.copy:
    cmp cx, MAKE_MANIFEST_MAX
    ja .bad_manifest
    push cx
    mov di, U(make_manifest_buffer)
    rep movsb
    pop cx
.loaded:
    mov [U(make_manifest_size)], cx
    mov byte [di], 0
    pop si
%endif
    cmp byte [si], 0
    jne .dispatch
    cmp byte [U(make_local)], 0
    je .world
    call make_first_target
    jc make_rule_error
.dispatch:
    mov di, U(make_world)
    call same
    je .world
    mov di, U(make_buildworld)
    call same
    je build_world
    mov di, U(make_buildkernel)
    call same
    je .default_kernel
    mov di, U(make_kernel)
    call same
    je .default_kernel
    mov bx, U(make_kernel_space)
    call asm_prefix
    jnc .kernel
    jmp make_program_rule
.usage:
    say make_usage
    mov ax, 1
    ret
%ifndef CF_COMMAND_OVERLAYS
.bad_manifest:
    pop si
    jmp make_rule_error
%endif
.bootstrap:
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [U(make_dry_run)], 0
    jne make_print_line
%endif
    jmp cmd_bootstrap
.bootstrap_argument:
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [U(make_dry_run)], 0
    je .run_bootstrap
    sub si, make_bootstrap_space_end-make_bootstrap_space-1
    jmp make_print_line
.run_bootstrap:
%endif
    jmp cmd_bootstrap_argument
.world:
    call build_world
    test ax, ax
    jnz .done
.default_kernel:
    mov si, U(make_buildkernel)
    call make_rule
    jc make_rule_error
.kernel:
    call skip_spaces
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [U(make_dry_run)], 0
    jne .kernel_preview
%endif
    call assemble_clock
    jc .failed
    mov cx, [U(asm_cursor)]
    sub cx, U(asm_output)
    mov dx, U(asm_output)
    sys SYS_KERNEL_LINK
    test ax, ax
    jnz .failed
    say linked_msg
    xor ax, ax
.done:
    ret
.failed:
    mov ax, 1
    ret
%ifdef CF_COMMAND_OVERLAYS
.kernel_preview:
    push si
    say make_preview_kernel
    pop si
    jmp make_print_line

make_read_preview:
    cmp word [si], '-n'
    jne .done
    cmp byte [si+2], ' '
    ja .done
    mov byte [U(make_dry_run)], 1
    add si, 2
    call skip_spaces
    jmp make_read_preview
.done:
    ret

make_print_line:
    call print
    say newline
    jmp ok
%endif

; A leaf names a source file or a shell recipe.
make_program_rule:
    mov [U(make_program_target)], si
    call make_rule
%ifdef CF_COMMAND_OVERLAYS
    jc .existing_file
%else
    jc make_rule_error
%endif
    mov bx, [U(make_recipe_next)]
    cmp word [U(make_recipe_left)], 0
    je .dependency
    cmp byte [bx], 9
    jne .dependency
%ifdef CF_COMMAND_OVERLAYS
    jcxz .check_recipe
    ; A child can overwrite the shared rule buffers. Save the parent's
    ; name in the manifest and restore its recipe after building the list.
    push word [U(make_rule_name)]
    mov si, [U(make_dependencies)]
    call make_build_targets
    pop si
    test ax, ax
    jnz .result
    mov di, U(world_queue)
.parent_name:
    lodsb
    cmp al, ':'
    je .parent_ready
    cmp al, ' '
    jbe .parent_ready
    stosb
    jmp .parent_name
.parent_ready:
    mov byte [di], 0
    mov si, U(world_queue)
    mov [U(make_program_target)], si
    call make_rule
    jc make_rule_error
    mov bx, [U(make_recipe_next)]
.check_recipe:
    call make_skip_current
    jc ok
%endif
    jmp make_run_recipe
%ifdef CF_COMMAND_OVERLAYS
.existing_file:
    mov si, [U(make_program_target)]
    call file_kind
    jnc ok
    mov si, [U(make_program_target)]
    call resolve_path
    jc .check_phony
    call stream_open
    jnc ok
.check_phony:
    call make_declared_phony
    test ax, ax
    jnz make_rule_error
    jmp ok
.result:
    ret
%endif
.dependency:
    test cx, cx
%ifdef CF_COMMAND_OVERLAYS
    jz ok
    mov bx, si
.scan:
    mov al, [bx]
    test al, al
    jz .single
    cmp al, ' '
    jbe .group
    inc bx
    jmp .scan
.single:
    ; A single prerequisite may be another target or a bare source name.
    push word [U(make_dependencies)]
    push cx
    call make_rule
    pop cx
    pop di
    jnc .group_at
    mov si, U(make_rule_text)
    jmp .source
.group:
    mov di, [U(make_dependencies)]
.group_at:
    mov si, di
    jmp make_build_targets
.source:
    call make_skip_current
    jc ok
%else
    jz make_rule_error
%endif
    mov [U(make_program_source)], si
    mov di, [U(make_program_target)]
    xor ax, ax
.target:
    cmp byte [di], 0
    je .size
    cmp byte [di], ' '
    je make_rule_error
    inc di
    inc ax
    cmp ax, FILE_NAME
    jb .target
    jmp make_rule_error
.size:
    add ax, cx
    cmp ax, LINE_MAX-4
    ja make_rule_error
    mov di, U(build_args)
    mov ax, '-o'
    stosw
    mov al, ' '
    stosb
    mov si, [U(make_program_target)]
    call copy_string
    dec di
    mov al, ' '
    stosb
    mov si, [U(make_program_source)]
    call copy_string
    mov si, U(build_args)
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [U(make_dry_run)], 0
    jne .preview
%endif
    cmp word [di-3], '.s'
    je cmd_as
    jmp cmd_cc
%ifdef CF_COMMAND_OVERLAYS
.preview:
    push si
    mov si, U(make_preview_cc)
    cmp word [di-3], '.s'
    jne .print
    mov si, U(make_preview_as)
.print:
    call print
    pop si
    jmp make_print_line
%endif

make_program_target dw 0
make_program_source dw 0
make_local db 0
make_local_path db "Makefile",0
make_default_name equ man_path
make_recipe_next dw 0
make_recipe_left dw 0
make_recipe_active db 0
%ifdef CF_COMMAND_OVERLAYS
make_recipe_echo db 0
make_dry_run db 0
make_rule_name dw 0
make_dependencies dw 0
make_build_depth db 0
%endif

make_run_recipe:
%ifdef CF_COMMAND_OVERLAYS
    mov al, 1
    mov dx, [U(pipe_stage)]
    or dx, [U(redirect_path)]
    or dx, [U(input_redirect_path)]
    jnz .mode
    inc ax
.mode:
    mov [U(make_recipe_active)], al
%else
    mov byte [U(make_recipe_active)], 1
%endif
    mov si, bx
    mov cx, [U(make_recipe_left)]
.next:
    call next_text_line
    jc .done
    test bx, bx
    jz .done
    cmp byte [di], 9
    jne .done
    cmp bx, LINE_MAX
    ja .bad
%ifdef CF_COMMAND_OVERLAYS
    push si
    push cx
    lea si, [di+1]
    lea cx, [bx-1]
.trim:
    jcxz .skip
    cmp byte [si], ' '
    ja .prefix
    inc si
    dec cx
    jmp .trim
.prefix:
    cmp byte [si], '#'
    je .skip
    mov byte [U(make_recipe_echo)], 1
    cmp byte [si], '@'
    jne .expand
    mov byte [U(make_recipe_echo)], 0
    inc si
    dec cx
.expand:
    call make_prepare_recipe
    test ax, ax
    jnz .result
    mov si, U(build_args)
    cmp byte [U(make_dry_run)], 0
    jne .show
    cmp byte [U(make_recipe_echo)], 0
    je .run
.show:
    push si
    call print
    say newline
    pop si
    cmp byte [U(make_dry_run)], 0
    jne .skip
%else
    mov byte [di+bx], 0
    push si
    push cx
    lea si, [di+1]
    call skip_spaces
    cmp byte [si], '#'
    je .skip
    cmp byte [si], 0
    je .skip
    cmp byte [si], '@'
    je .silent
    push si
    call print
    say newline
    pop si
    jmp .run
.silent:
    inc si
%endif
.run:
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [U(make_recipe_active)], 2
    jne .inherited_io
    call run_line_from
    jmp .result
.inherited_io:
%endif
    call execute_line
    jmp .result
.skip:
    xor ax, ax
.result:
    pop cx
    pop si
    test ax, ax
    jz .next
    jmp .return
.bad:
    call make_rule_error
    jmp .return
.done:
    xor ax, ax
.return:
    mov byte [U(make_recipe_active)], 0
    ret

%ifdef CF_COMMAND_OVERLAYS
make_skip_current:
    push bx
    push cx
    push si
    call make_check_current
    pop si
    pop cx
    pop bx
    cmp ax, 2
    jne .build
    stc
    ret
.build:
    clc
    ret

; Keep recipes in the manifest intact, including a bare LF terminator.
make_prepare_recipe:
    mov di, si
    mov bx, cx
    mov al, '$'
    repne scasb
    mov cx, bx
    jcxz .literal
    je make_expand_recipe
.literal:
    mov di, U(build_args)
    rep movsb
    mov byte [di], 0
    jmp ok
%endif

make_first_target:
    mov si, U(make_manifest_buffer)
    mov cx, [U(make_manifest_size)]
.line:
    call next_text_line
    jc .error
    test bx, bx
    jz .line
    cmp byte [di], '#'
    je .line
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [di], 9
    je .line
    call make_phony_rule
    jnc .line
    push si
    push cx
    mov si, di
    mov cx, bx
.scan:
    lodsb
    cmp al, '='
    je .assignment
    cmp al, ':'
    je .possible_rule
    loop .scan
    jmp .assignment
.possible_rule:
    cmp cx, 1
    jbe .rule
    cmp byte [si], '='
    je .assignment
.rule:
    pop cx
    pop si
    jmp .select
.assignment:
    pop cx
    pop si
    jmp .line
.select:
%endif
    mov si, di
    xor cx, cx
.name:
    cmp byte [di], ':'
    je .copy
    cmp byte [di], ' '
%ifdef CF_COMMAND_OVERLAYS
    jbe .after_name
%else
    jbe .error
%endif
    inc di
    inc cx
    cmp cx, FILE_NAME
    jae .error
    dec bx
    jnz .name
%ifdef CF_COMMAND_OVERLAYS
    jmp .error
.after_name:
    cmp byte [di], ' '
    je .skip_blank
    cmp byte [di], 9
    jne .separator
.skip_blank:
    inc di
    dec bx
    jnz .after_name
    jmp .error
.separator:
    cmp byte [di], ':'
    je .copy
%endif
.error:
    stc
    ret
.copy:
    test cx, cx
    jz .error
    mov di, U(make_default_name)
    rep movsb
    mov byte [di], 0
    mov si, U(make_default_name)
    clc
    ret

%ifdef CF_COMMAND_OVERLAYS
; DI points to the manifest line. Leave the caller's span intact.
make_phony_rule:
    push si
    push bx
    mov si, di
    mov bx, U(make_phony_token)
    call asm_prefix
    pop bx
    pop si
    ret

make_phony_token db ".PHONY:",0
%define MAKE_PHONY_BYTES 7
%endif

build_world:
    mov si, U(make_buildworld)
    call make_rule
    jc make_rule_error
    test cx, cx
    jz make_rule_error
%ifdef CF_COMMAND_OVERLAYS
    mov si, [U(make_dependencies)]
    call make_build_targets
    test ax, ax
    jnz .failed
    cmp byte [U(make_dry_run)], 0
    jne .failed
    say built_world
    xor ax, ax
.failed:
    ret

; Keep the list in the manifest. Each call retains only its next word's
; offset and the number of bytes left across a sibling or nested build.
make_build_targets:
    cmp byte [U(make_build_depth)], 6
    jae make_rule_error
    inc byte [U(make_build_depth)]
.next:
    jcxz .done
    cmp byte [si], ' '
    ja .word
    inc si
    dec cx
    jmp .next
.word:
    mov di, U(world_queue)
.letter:
    cmp di, U(world_queue)+FILE_NAME-1
    jae .invalid
    movsb
    dec cx
    jz .build
    cmp byte [si], ' '
    ja .letter
.build:
    mov byte [di], 0
    push si
    push cx
    mov si, U(world_queue)
    call make_program_rule
    pop cx
    pop si
    test ax, ax
    jz .next
    jmp .return
.done:
    xor ax, ax
.return:
    dec byte [U(make_build_depth)]
    ret
.invalid:
    call make_rule_error
    jmp .return
%else
    mov di, U(world_queue)
    call copy_string
    mov si, U(world_queue)
.target:
    call skip_spaces
    cmp byte [si], 0
    je .done
    mov bx, si
.scan:
    mov al, [bx]
    test al, al
    jz .last
    cmp al, ' '
    je .split
    inc bx
    jmp .scan
.split:
    mov byte [bx], 0
    inc bx
.last:
    mov ax, bx
    sub ax, si
    cmp ax, FILE_NAME
    ja make_rule_error
    push bx
    push si
    call make_rule
    jc .invalid
    mov di, U(build_args)+3
    pop bx
    push si
    mov si, bx
    call copy_string
    dec di
    mov al, ' '
    stosb
    pop si
    mov ax, di
    sub ax, U(build_args)
    add ax, cx
    cmp ax, LINE_MAX
    ja .too_long
    call copy_string
    mov si, U(build_args)
    call cmd_cc
    pop si
    test ax, ax
    jnz .failed
    jmp .target
.invalid:
    pop si
.too_long:
    pop si
    jmp make_rule_error
.done:
    say built_world
    xor ax, ax
.failed:
    ret
%endif

; Look up a dependency line in the guest-readable make manifest. DI and BX
; from next_text_line span one line, so matching never crosses a newline.
make_rule:
    mov [U(make_key)], si
    mov si, U(make_manifest_buffer)
    mov cx, [U(make_manifest_size)]
.next:
    call next_text_line
    jc .missing
%ifdef CF_COMMAND_OVERLAYS
    mov [U(make_rule_name)], di
%endif
    push si
    push cx
    mov si, [U(make_key)]
.compare:
    lodsb
    test al, al
    jz .colon
    test bx, bx
    jz .skip
    cmp al, [di]
    jne .skip
    inc di
    dec bx
    jmp .compare
.colon:
%ifdef CF_COMMAND_OVERLAYS
    test bx, bx
    jz .skip
    cmp byte [di], ' '
    je .name_space
    cmp byte [di], 9
    jne .separator
.name_space:
    inc di
    dec bx
    jmp .colon
.separator:
%endif
    test bx, bx
    jz .skip
    cmp byte [di], ':'
    jne .skip
    inc di
    dec bx
    mov si, di
    mov cx, bx
.trim:
    jcxz .copy
    cmp byte [si], ' '
%ifdef CF_COMMAND_OVERLAYS
    je .dependency_space
    cmp byte [si], 9
    jne .copy
.dependency_space:
%else
    jne .copy
%endif
    inc si
    dec cx
    jmp .trim
.copy:
%ifdef CF_COMMAND_OVERLAYS
    mov bx, si
    add bx, cx
.trim_end:
    jcxz .copy_length
    cmp byte [bx-1], ' '
    je .trailing_blank
    cmp byte [bx-1], 9
    jne .copy_length
.trailing_blank:
    dec bx
    dec cx
    jmp .trim_end
.copy_length:
%endif
    cmp cx, LINE_MAX
    ja .skip
%ifdef CF_COMMAND_OVERLAYS
    mov [U(make_dependencies)], si
%endif
    mov bx, cx
    mov di, U(make_rule_text)
    rep movsb
    mov byte [di], 0
    pop cx
    pop si
    mov [U(make_recipe_next)], si
    mov [U(make_recipe_left)], cx
    mov si, U(make_rule_text)
    mov cx, bx
    clc
    ret
.skip:
    pop cx
    pop si
    jmp .next
.missing:
    stc
    ret

make_rule_error:
    say make_manifest_error
    mov ax, 1
    ret

%ifndef CF_COMMAND_OVERLAYS
%include "as-command.inc"
%endif

; Assemble the small NASM-compatible dialect into the guest's module buffer.
assemble_clock:
%ifdef CF_COMMAND_OVERLAYS
    mov bx, U(asm_output)
    mov dx, U(asm_output)+CLOCK_MODULE_BYTES-1
assemble_source:
    mov [U(asm_output_base)], bx
    mov [U(asm_output_last)], dx
%endif
    cmp byte [si], 0
    je .file_error
%ifdef CF_COMMAND_OVERLAYS
    cmp word [U(asm_output_base)], U(asm_program_output)
    jne .load_clock
    call asm_source_begin
    jc .file_error
    jmp .first_pass
.load_clock:
%endif
    mov di, U(cc_source)
    mov cx, FILE_CAPACITY
    call read_small_file
    jc .file_error
    mov si, U(cc_source)
    mov [U(asm_start)], si
    mov [U(asm_end)], di
.first_pass:
    mov word [U(asm_symbol_end)], U(asm_symbols)
    mov byte [U(asm_pass)], 1
.rewind:
%ifdef CF_COMMAND_OVERLAYS
    cmp word [U(asm_output_base)], U(asm_program_output)
    jne .rewind_clock
    call asm_source_rewind
    jc .file_error
    jmp .start_pass
.rewind_clock:
%endif
    mov si, [U(asm_start)]
    mov [U(asm_scan)], si
.start_pass:
%ifdef CF_COMMAND_OVERLAYS
    mov ax, [U(asm_output_base)]
    mov [U(asm_cursor)], ax
%else
    mov word [U(asm_cursor)], U(asm_output)
%endif
    mov word [U(asm_lineno)], 0
.line:
    mov si, [U(asm_scan)]
    cmp si, [U(asm_end)]
%ifdef CF_COMMAND_OVERLAYS
    jb .line_ready
    cmp word [U(asm_output_base)], U(asm_program_output)
    jne .complete
    call asm_source_next_line
    jc .file_error
    jz .complete
.line_ready:
%else
    jae .complete
%endif
    inc word [U(asm_lineno)]
    mov di, U(asm_line)
%ifdef CF_COMMAND_OVERLAYS
    xor dl, dl
%endif
.copy:
    cmp si, [U(asm_end)]
%ifdef CF_COMMAND_OVERLAYS
    jae .copy_boundary
%else
    jae .line_end
%endif
    lodsb
    cmp al, 10
    je .line_end
    cmp al, 13
    je .copy
%ifdef CF_COMMAND_OVERLAYS
    test dl, dl
    jz .unquoted
    cmp al, dl
    jne .line_byte
    xor dl, dl
    jmp .line_byte
.unquoted:
%endif
    cmp al, ';'
    je .comment
%ifdef CF_COMMAND_OVERLAYS
    cmp al, '"'
    je .quote
    cmp al, 39
    jne .line_byte
.quote:
    mov dl, al
.line_byte:
%endif
    cmp di, U(asm_line)+79
    jae .error
    stosb
    jmp .copy
.comment:
    cmp si, [U(asm_end)]
%ifdef CF_COMMAND_OVERLAYS
    jae .comment_boundary
%else
    jae .line_end
%endif
    lodsb
    cmp al, 10
    jne .comment
.line_end:
    mov [U(asm_scan)], si
.trim:
    cmp di, U(asm_line)
    jbe .parse
    cmp byte [di-1], ' '
    ja .parse
    dec di
    jmp .trim
.parse:
    mov byte [di], 0
    mov si, U(asm_line)
    call skip_spaces
    cmp byte [si], 0
    je .line
    cmp byte [di-1], ':'
    jne .instruction
    mov byte [di-1], 0
    call asm_label
    jc .error
    jmp .line
.instruction:
%ifdef CF_COMMAND_OVERLAYS
    cmp word [U(asm_output_base)], U(asm_program_output)
    jne .legacy_instruction
    push si
    call asm_native_instruction
    pop si
    jc .error
    test ax, ax
    jnz .line
.legacy_instruction:
%endif
    mov bx, U(asm_patterns)
.try:
    mov di, [bx]
    test di, di
    jz .error
    push si
    push bx
    mov bx, di
    call asm_prefix
    pop bx
    jc .next
    call [bx+2]
    pop si
    jc .error
    jmp .line
.next:
    pop si
    add bx, 4
    jmp .try
.complete:
%ifdef CF_COMMAND_OVERLAYS
    mov ax, [U(asm_output_base)]
    cmp [U(asm_cursor)], ax
%else
    cmp word [U(asm_cursor)], U(asm_output)
%endif
    je .error
    cmp byte [U(asm_pass)], 2
    je .done
    inc byte [U(asm_pass)]
    jmp .rewind
.done:
    clc
    ret
.file_error:
    say asm_file
    stc
    ret
.error:
    say asm_error
    mov ax, [U(asm_lineno)]
    call print_number
    say newline
    stc
    ret
%ifdef CF_COMMAND_OVERLAYS
.copy_boundary:
    call .refill
    jc .file_error
    jnz .copy
    jmp .line_end
.comment_boundary:
    call .refill
    jc .file_error
    jnz .comment
    jmp .line_end
.refill:
    cmp word [U(asm_output_base)], U(asm_program_output)
    je .stream
    xor ax, ax
    ret
.stream:
    push di
    push dx
    call asm_source_advance
    pop dx
    pop di
    ret
%endif

; Accept a literal prefix in BX and advance SI only on success.
asm_prefix:
    push si
.next:
    mov al, [bx]
    test al, al
    jz .match
    cmp al, [si]
    jne .miss
    inc si
    inc bx
    jmp .next
.match:
    add sp, 2
    clc
    ret
.miss:
    pop si
    stc
    ret

asm_label:
    cmp byte [U(asm_pass)], 2
    je .valid
    mov bx, si
.check:
    mov al, [bx]
    test al, al
    jz .name
    cmp al, '.'
    je .character
    call cc_id_char
    jc asm_invalid
.character:
    inc bx
    mov ax, bx
    sub ax, si
    cmp ax, ASM_NAME_BYTES-1
    jbe .check
    jmp asm_invalid
.name:
    cmp bx, si
    je asm_invalid
    call asm_symbol
    jnc asm_invalid
    cmp di, U(asm_symbols)+ASM_SYMBOL_COUNT*ASM_SYMBOL_BYTES
    jae asm_invalid
    mov ax, [U(asm_cursor)]
    mov [di+ASM_NAME_BYTES], ax
    add word [U(asm_symbol_end)], ASM_SYMBOL_BYTES
    call copy_string
.valid:
    clc
    ret

; Find the full label name, or return the first unused symbol slot.
asm_symbol:
    mov di, U(asm_symbols)
.next:
    cmp di, [U(asm_symbol_end)]
    je asm_invalid
    call same
    je .found
    add di, ASM_SYMBOL_BYTES
    jmp .next
.found:
    clc
    ret

asm_jmp:
    mov dl, 0xe9
    jmp asm_branch
asm_call:
    mov dl, 0xe8
    jmp asm_branch
asm_jz:
    mov dl, 0x74
    jmp asm_branch
asm_jnz:
    mov dl, 0x75
asm_branch:
    call skip_spaces
    xor ax, ax
    cmp byte [U(asm_pass)], 1
    je .emit
    call asm_symbol
    jc asm_invalid
    mov ax, [di+ASM_NAME_BYTES]
    sub ax, [U(asm_cursor)]
    sub ax, 2
.emit:
%ifdef CF_COMMAND_OVERLAYS
    cmp dl, 0xe9
    je .near
    cmp dl, 0xe8
    je .near
%else
    test dl, 0x80
    jnz .near
%endif
%ifdef CF_COMMAND_OVERLAYS
    cmp ax, 127
    jg asm_invalid
    cmp ax, -128
    jl asm_invalid
%endif
    mov ah, al
    mov al, dl
    jmp asm_word
.near:
    dec ax
    push ax
    mov al, dl
    call asm_byte
    pop ax
    jc asm_invalid
    jmp asm_word

asm_mov_ah:
    call asm_end_line
    jc asm_invalid
    mov ax, 0xe088
    jmp asm_word

asm_mov_al:
    call asm_number
    jc asm_invalid
    test ah, ah
    jnz asm_invalid
    mov dl, al
    call asm_end_line
    jc asm_invalid
    mov ah, dl
    mov al, 0xb0
    jmp asm_word

asm_mov_ax:
    mov al, 0xb8
    jmp asm_ax_immediate
asm_cmp_ax:
    mov al, 0x3d
    jmp asm_ax_immediate
asm_add_ax:
    mov al, 0x05
    jmp asm_ax_immediate
asm_sub_ax:
    mov al, 0x2d
asm_ax_immediate:
    push ax
    call asm_number
    pop cx
    jc asm_invalid
    mov dx, ax
    call asm_end_line
    jc asm_invalid
    mov al, cl
    call asm_byte
    jc asm_invalid
    mov ax, dx
    jmp asm_word

asm_push:
    mov dl, 0x50
    jmp asm_register
asm_pop:
    mov dl, 0x58
    jmp asm_register
asm_inc:
    mov dl, 0x40
    jmp asm_register
asm_dec:
    mov dl, 0x48
asm_register:
    call skip_spaces
    mov ax, [si]
    mov di, U(asm_register_names)
    mov cx, 8
    repne scasw
    jne asm_invalid
    add si, 2
    call asm_end_line
    jc asm_invalid
    mov al, dl
    add al, 7
    sub al, cl
    jmp asm_byte

asm_out:
    call asm_number
    jc asm_invalid
    test ah, ah
    jnz asm_invalid
    mov dl, al
    call skip_spaces
    mov bx, U(asm_out_suffix)
    call asm_prefix
    jc asm_invalid
    call asm_end_line
    jc asm_invalid
    mov ah, dl
    mov al, 0xe6
    jmp asm_word

asm_ret:
    mov al, 0xc3
    jmp asm_fixed
asm_nop:
    mov al, 0x90
    jmp asm_fixed
asm_cli:
    mov al, 0xfa
    jmp asm_fixed
asm_sti:
    mov al, 0xfb
asm_fixed:
    call asm_end_line
    jc asm_invalid
    jmp asm_byte

asm_db:
%ifdef CF_COMMAND_OVERLAYS
    cmp word [U(asm_output_base)], U(asm_program_output)
    je overlay_asm_db
%endif
    call asm_number
    jc asm_invalid
    test ah, ah
    jnz asm_invalid
    call asm_end_line
    jc asm_invalid
    jmp asm_byte

asm_dw:
%ifdef CF_COMMAND_OVERLAYS
    cmp word [U(asm_output_base)], U(asm_program_output)
    je overlay_asm_dw
%endif
    call asm_number
    jc asm_invalid
    call asm_end_line
    jc asm_invalid
    jmp asm_word

asm_word:
    mov di, [U(asm_cursor)]
%ifdef CF_COMMAND_OVERLAYS
    cmp di, [U(asm_output_last)]
    jae asm_invalid
%else
    cmp di, U(asm_output)+CLOCK_MODULE_BYTES-2
    ja asm_invalid
%endif
    stosw
    jmp asm_advance
asm_byte:
    mov di, [U(asm_cursor)]
%ifdef CF_COMMAND_OVERLAYS
    cmp di, [U(asm_output_last)]
%else
    cmp di, U(asm_output)+CLOCK_MODULE_BYTES-1
%endif
    ja asm_invalid
    stosb
asm_advance:
    mov [U(asm_cursor)], di
    clc
    ret

asm_end_line:
    call skip_spaces
    cmp byte [si], 0
    jne asm_invalid
    clc
    ret

asm_invalid:
    stc
    ret

asm_number:
    call skip_spaces
    mov cx, 10
    cmp word [si], 0x7830
    jne .first
    add si, 2
    mov cx, 16
.first:
    xor ax, ax
    xor di, di
.next:
    mov bl, [si]
    cmp bl, '0'
    jb .end
    cmp bl, '9'
    jbe .decimal
    or bl, 0x20
    sub bl, 'a'
    cmp bl, 5
    ja .end
    add bl, 10
    jmp .check
.decimal:
    sub bl, '0'
.check:
    xor bh, bh
    cmp bx, cx
    jae .end
    mul cx
    test dx, dx
    jnz asm_invalid
    add ax, bx
    jc asm_invalid
    inc si
    inc di
    jmp .next
.end:
    test di, di
    jz asm_invalid
    clc
    ret

%ifndef CF_COMMAND_OVERLAYS
%include "bootstrap-command.inc"
%endif

%ifndef CF_COMMAND_OVERLAYS
%include "uuencode.inc"
%endif

asm_patterns:
    dw U(pattern_jmp), U(asm_jmp)
    dw U(pattern_call), U(asm_call)
    dw U(pattern_jz), U(asm_jz)
    dw U(pattern_jnz), U(asm_jnz)
    dw U(pattern_mov_ah), U(asm_mov_ah)
    dw U(pattern_mov_al), U(asm_mov_al)
    dw U(pattern_mov_ax), U(asm_mov_ax)
    dw U(pattern_cmp_ax), U(asm_cmp_ax)
    dw U(pattern_add_ax), U(asm_add_ax)
    dw U(pattern_sub_ax), U(asm_sub_ax)
    dw U(pattern_push), U(asm_push)
    dw U(pattern_pop), U(asm_pop)
    dw U(pattern_inc), U(asm_inc)
    dw U(pattern_dec), U(asm_dec)
    dw U(pattern_out), U(asm_out)
    dw U(pattern_ret), U(asm_ret)
    dw U(pattern_nop), U(asm_nop)
    dw U(pattern_cli), U(asm_cli)
    dw U(pattern_sti), U(asm_sti)
    dw U(pattern_db), U(asm_db)
    dw U(pattern_dw), U(asm_dw)
    dw 0
pattern_jmp db "jmp ",0
pattern_call db "call ",0
pattern_jz db "jz ",0
pattern_jnz db "jnz ",0
pattern_mov_ah db "mov al, ah",0
pattern_mov_al db "mov al,",0
pattern_mov_ax db "mov ax,",0
pattern_cmp_ax db "cmp ax,",0
pattern_add_ax db "add ax,",0
pattern_sub_ax db "sub ax,",0
pattern_push db "push ",0
pattern_pop db "pop ",0
pattern_inc db "inc ",0
pattern_dec db "dec ",0
asm_register_names dw 'ax','cx','dx','bx','sp','bp','si','di'
pattern_out db "out ",0
pattern_ret db "ret",0
pattern_nop db "nop",0
pattern_cli db "cli",0
pattern_sti db "sti",0
pattern_db db "db ",0
pattern_dw db "dw ",0
asm_out_suffix db ", al",0
asm_file db "as: source file required",13,10,0
asm_error db "as: invalid instruction or too much code at line ",0
make_world db "world",0
make_bootstrap db "bootstrap",0
make_bootstrap_space db "bootstrap ",0
make_bootstrap_space_end:
bootstrap_output db "/usr/obj/FULL286.COM",0
make_buildworld db "buildworld",0
make_buildkernel db "buildkernel",0
make_kernel db "kernel",0
make_kernel_space db "kernel ",0
%ifdef CF_COMMAND_OVERLAYS
make_usage db "usage: make [-n] [-f FILE] [TARGET | world | buildkernel | kernel SOURCE]",13,10,0
make_preview_cc db "cc ",0
make_preview_as db "as ",0
make_preview_kernel db "make kernel ",0
%else
make_usage db "usage: make [-f FILE] [TARGET | world | buildkernel | kernel SOURCE]",13,10,0
%endif
make_manifest_error db "make: missing or invalid build rule",13,10,0
make_manifest_path db "/usr/src/Makefile",0
make_file_option db "-f ",0
built_world db "Built userland targets",13,10,0
linked_msg db "Linked /usr/obj/286BSD.COM",13,10,0
kernel_output db "/usr/obj/286BSD.COM",0
asm_lineno dw 0
asm_scan dw 0
asm_start dw 0
asm_symbol_end dw 0
asm_pass db 0
asm_end dw 0
asm_cursor dw 0
%ifdef CF_COMMAND_OVERLAYS
asm_output_base dw 0
asm_output_last dw 0
%endif
%ifndef CF_COMMAND_OVERLAYS
build_args db "-o ",0
    times LINE_MAX-2 db 0
%endif
make_key dw 0
make_manifest_size dw 0
