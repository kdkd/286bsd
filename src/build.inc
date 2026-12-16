%define ASM_NAME_BYTES 16
%ifdef CF_COMMAND_OVERLAYS
%define MAKE_RECIPE_SILENT 1
%define MAKE_RECIPE_IGNORE 2
%define MAKE_ENV_OVERRIDE 4
%define MAKE_QUERY_EXPAND 8
%define MAKE_MAIN_TARGETS 16
%define MAKE_DRY_QUERY 2
%define MAKE_READ_ENV 0x80
%define ASM_NATIVE_SYMBOL_SPACE 2048
%define ASM_RAW_SYMBOL_SPACE 4608
%define ASM_SYMBOL_NAME_BYTES 48
%define ASM_SYMBOL_VALUE 0
%define ASM_SYMBOL_TAG 2
%define ASM_SYMBOL_NAME 3
%define ASM_SYMBOL_ABSOLUTE 0x80
%else
%define ASM_SYMBOL_BYTES (ASM_NAME_BYTES+2)
%define ASM_SYMBOL_VALUE ASM_NAME_BYTES
%define ASM_SYMBOL_COUNT 8
%endif

cmd_make:
    cmp byte [U(make_recipe_active)], 0
%ifdef CF_COMMAND_OVERLAYS
    je .new
    call make_save_state
    ; A saved frame includes all three line buffers and the make state.
    test ah, ah
    jnz .saved
    ret
.saved:
    push ax
    mov ah, [U(make_mode)]
    and ah, MAKE_RECIPE_SILENT | MAKE_RECIPE_IGNORE | MAKE_ENV_OVERRIDE
    call .invoke
    pop cx
    push ax
    call make_restore_state
    test ax, ax
    jz .restored
    sys SYS_FAULT
.restored:
    pop ax
    ret
.new:
    xor ah, ah
.invoke:
    mov word [U(make_query_end)], U(make_query_names)
    mov al, MAKE_READ_ENV
    mov [U(make_dry_run)], ax
    xor ax, ax
    mov [U(make_search_count)], ax
    mov [U(make_define_size)], ax
    call make_read_options
    jc .usage
    cmp word [si], '-C'
    jne .body
    add si, 2
    call skip_spaces
    call shell_path_word
    jnc short .directory_path
    jmp near .usage
.directory_path:
    push si
    sub sp, FILE_NAME
    mov di, sp
    mov si, U(cwd_path)
    call copy_string
    mov si, dx
    call cd_path
    test ax, ax
    jnz .restore_cwd
    mov bx, sp
    mov si, [ss:bx+FILE_NAME]
    call make_read_options
    jnc .run_in_directory
    call .usage
    jmp .restore_cwd
.run_in_directory:
    call .body
.restore_cwd:
    mov si, sp
    push ax
    mov di, U(cwd_path)
    call copy_string
    pop ax
    add sp, FILE_NAME+2
    ret
.body:
    cmp word [U(make_query_end)], U(make_query_names)
    jne .manifest
%else
    jne make_rule_error
%endif
    mov di, U(make_bootstrap)
    call same
    je .bootstrap
    mov bx, U(make_bootstrap_space)
    call asm_prefix
    jnc .bootstrap_argument
.manifest:
    mov byte [U(make_local)], 0
%ifdef CF_COMMAND_OVERLAYS
    cmp word [si], '-f'
    jne .find_local
    add si, 2
    call skip_spaces
    call shell_path_word
    jc .usage
    mov di, dx
    call make_read_options
    jc .usage
    jmp .load
.find_local:
    xor di, di
.load:
    xchg si, di
    call make_load_manifest
    test ax, ax
    jnz .done
    jmp dx
%else
    mov di, U(make_manifest_path)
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
    jmp .load
.find_local:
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
%endif
.usage:
%ifdef CF_COMMAND_OVERLAYS
    jmp make_usage_error
%else
    say make_usage
    mov ax, 1
    ret
%endif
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
    sub si, byte make_bootstrap_space_end-make_bootstrap_space-1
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
    call assemble_clock_from_disk
    test ax, ax
    jnz .failed
%else
    call assemble_clock
    jc .failed
%endif
    mov cx, [U(asm_cursor)]
    sub cx, U(asm_output)
    mov dx, U(asm_output)
    sys SYS_KERNEL_LINK
    test ax, ax
    jnz .failed
    say linked_msg
    say newline
    xor ax, ax
.done:
    ret
.failed:
    mov ax, 1
    ret
%ifdef CF_COMMAND_OVERLAYS
.kernel_preview:
    test byte [U(make_dry_run)], MAKE_DRY_QUERY
    jnz make_query_outdated
    push si
    say make_preview_kernel
    pop si
    jmp make_print_line

make_cli_targets:
    mov cx, bx
    jmp make_build_targets

make_query_outdated:
    mov ax, 1
    ret

make_print_line:
    test byte [U(make_dry_run)], MAKE_DRY_QUERY
    jnz make_query_outdated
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
    cmp cx, LINE_MAX
    ja .bad_rule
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
    jc .bad_rule
    mov bx, [U(make_recipe_next)]
.check_recipe:
    call make_resolve_dependencies
    test ax, ax
    jnz .result
    call make_skip_current
    jc .success
%endif
    jmp make_run_recipe
%ifdef CF_COMMAND_OVERLAYS
.existing_file:
    mov si, [U(make_program_target)]
    call file_kind
    jnc .success
    mov si, [U(make_program_target)]
    call resolve_path
    jc .check_phony
    call stream_open
    jnc .success
.check_phony:
    call make_declared_phony
    test ax, ax
    jz .success
.bad_rule:
    jmp make_rule_error
.success:
    jmp ok
.result:
    ret
%endif
.dependency:
    test cx, cx
%ifdef CF_COMMAND_OVERLAYS
    jz .success
    cmp cx, LINE_MAX
    ja .group
    push cx
    call make_resolve_dependencies
    pop cx
    test ax, ax
    jnz .result
    mov si, U(make_rule_text)
    call skip_spaces
    cmp byte [si], 0
    je .success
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
    push word [U(make_rule_name)]
    push word [U(make_dependencies)]
    push cx
    push si
    push bx
    call make_rule
    pop bx
    pop si
    pop cx
    pop di
    pop word [U(make_rule_name)]
    jnc .group_at
    mov cx, bx
    sub cx, si
    call make_skip_current
    jc .success
    jmp .source
.group:
    mov di, [U(make_dependencies)]
.group_at:
    mov si, di
    jmp make_build_targets
.source:
%else
    jz make_rule_error
%endif
    mov di, [U(make_program_target)]
    xor ax, ax
.target:
    cmp byte [di], 0
    je .size
    cmp byte [di], ' '
%ifdef CF_COMMAND_OVERLAYS
    je .bad_rule
%else
    je make_rule_error
%endif
    inc di
    inc ax
    cmp ax, FILE_NAME
    jb .target
%ifdef CF_COMMAND_OVERLAYS
    jmp .bad_rule
%else
    jmp make_rule_error
%endif
.size:
    add ax, cx
    cmp ax, LINE_MAX-4
%ifdef CF_COMMAND_OVERLAYS
    ja .bad_rule
%else
    ja make_rule_error
%endif
    push si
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
    pop si
    call copy_string
    mov si, U(build_args)
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [U(make_dry_run)], 0
    jne .preview
    mov bx, U(cmd_cc)
    cmp word [di-3], '.s'
    jne .implicit
    mov bx, U(cmd_as)
.implicit:
    test byte [U(make_mode)], MAKE_RECIPE_IGNORE
    jnz .implicit_ignore
    jmp bx
.implicit_ignore:
    call bx
    jmp make_ignore_status
%else
    cmp word [di-3], '.s'
    je cmd_as
    jmp cmd_cc
%endif
%ifdef CF_COMMAND_OVERLAYS
.preview:
    test byte [U(make_dry_run)], MAKE_DRY_QUERY
    jnz make_query_outdated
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
make_local db 0
make_default_name equ man_path
make_recipe_next dw 0
make_recipe_left dw 0
make_recipe_active db 0
%ifdef CF_COMMAND_OVERLAYS
make_recipe_flags db 0
make_dry_run db 0
make_mode db 0
make_search_count db 0
make_system_count db 0
make_rule_name dw 0
make_dependencies dw 0
; The define options are read before any dependency list is active.
make_define_size equ make_dependencies
make_build_depth db 0
make_query_end dw 0
make_query_names equ make_rule_text+2
make_cli_start dw 0
make_outdated times (LINE_MAX+1)/16 db 0
make_manifest_size dw 0
make_saved_manifest_bytes dw 0
make_state_bytes equ $-make_program_target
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
    call make_expand_recipe
    test ax, ax
    jnz .result
    mov si, U(build_args)
    cmp byte [si], 0
    je .skip
    cmp byte [U(make_dry_run)], 0
    jne .show
    test byte [U(make_recipe_flags)], MAKE_RECIPE_SILENT
    jnz .run
.show:
    mov ax, 1
    test byte [U(make_dry_run)], MAKE_DRY_QUERY
    jnz .result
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
    jmp .status
.inherited_io:
%endif
    call execute_line
%ifdef CF_COMMAND_OVERLAYS
.status:
    test byte [U(make_recipe_flags)], MAKE_RECIPE_IGNORE
    jz .result
    call make_ignore_status
%endif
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
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [U(make_recipe_active)], 2
    jne .clear_active
    ; Keep the final recipe's redirections out of the next target.
    push ax
    call reset_pipeline
    pop ax
.clear_active:
%endif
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

make_contains_dollar:
    mov di, si
    push cx
    mov al, '$'
    repne scasb
    pop cx
    ret

make_resolve_dependencies:
    jcxz .ready
    call make_contains_dollar
    jne .ready
    push bx
    push bp
    mov bp, -1
    call make_next_dependency
    pop bp
    pop bx
    ret
.ready:
    jmp ok
%endif

%ifndef CF_COMMAND_OVERLAYS
%include "make-first.inc"
%endif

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
%ifdef CF_COMMAND_OVERLAYS
    jc .bad_rule
    jcxz .bad_rule
%else
    jc make_rule_error
    test cx, cx
    jz make_rule_error
%endif
%ifdef CF_COMMAND_OVERLAYS
    mov si, [U(make_dependencies)]
    call make_build_targets
    test ax, ax
    jnz .failed
    cmp byte [U(make_dry_run)], 0
    jne .failed
    jmp make_world_report
.failed:
    ret
.bad_rule:
    jmp make_rule_error

; Keep the list in the manifest. Each call retains only its next word's
; offset and the number of bytes left across a sibling or nested build.
make_build_targets:
    cmp byte [U(make_build_depth)], 6
    jae build_world.bad_rule
    inc byte [U(make_build_depth)]
    jcxz .done
    call make_contains_dollar
    je .expanded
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
.expanded:
    call make_build_expanded
    jmp .return

; Replay each variable-containing list after a child has used the recipe
; buffer. Keep the original span and owning rule on the stack.
make_build_expanded:
    push bp
    push si
    push cx
    push word [U(make_rule_name)]
    xor bp, bp
.next:
    mov bx, sp
    mov ax, [ss:bx]
    mov [U(make_rule_name)], ax
    mov cx, [ss:bx+2]
    mov si, [ss:bx+4]
    call make_next_dependency
    test ax, ax
    jz .done
    js .invalid
    cmp ax, 1
    je .done
    dec ax
    mov bp, ax
    push bp
    mov si, U(world_queue)
    call make_program_rule
    pop bp
    test ax, ax
    jz .next
.done:
    add sp, 6
    pop bp
    ret
.invalid:
    mov ax, 2
    jmp .done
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
    jnc .line
    ret
.line:
    push si
    push cx
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [di], 9
    je .skip
    ; The manifest cursor and count are saved while scanning the names.
    xor cx, cx
.word:
    mov [U(make_rule_name)], di
%endif
    mov si, [U(make_key)]
.compare:
    test bx, bx
    jz .skip
    lodsb
    test al, al
    jz .colon
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [di], ' '
    jbe .seek
%endif
    cmp al, [di]
%ifdef CF_COMMAND_OVERLAYS
    jne .seek
%else
    jne .skip
%endif
    inc di
    dec bx
    jmp .compare
.colon:
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [di], ':'
    je .separator
    cmp byte [di], ' '
    ja .seek
    inc cx                     ; This name ended at a word boundary.
.seek:
    test bx, bx
    jz .skip
    mov al, [di]
    cmp al, '='
    je .skip
    cmp al, ':'
    je .matched
    inc di
    dec bx
    cmp al, ' '
    ja .seek
    jcxz .word
    jmp .seek
.matched:
    jcxz .skip
.separator:
    cmp bx, 1
    jbe .prerequisites
    cmp byte [di+1], '='
    je .skip
.prerequisites:
%else
    cmp byte [di], ':'
    jne .skip
%endif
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
    mov [U(make_dependencies)], si
    mov bx, cx
    cmp cx, LINE_MAX
    jbe .copy_text
    ; A grouping rule can iterate over the manifest without copying it.
    xor cx, cx
.copy_text:
%else
    cmp cx, LINE_MAX
    ja .skip
    mov bx, cx
%endif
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

%ifndef CF_COMMAND_OVERLAYS
make_rule_error:
    say make_manifest_error
    mov ax, 1
    ret

%include "as-command.inc"
%endif

%ifndef CF_COMMAND_OVERLAYS
%include "as-engine.inc"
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

%ifndef CF_COMMAND_OVERLAYS
%include "as-encode.inc"
%endif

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
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [si], '0'
    jne .first
    mov al, [si+1]
    or al, 0x20
    mov bx, U(asm_number_radices)
.prefix:
    cmp byte [bx], 0
    je .first
    cmp al, [bx]
    je .radix
    add bx, 2
    jmp .prefix
.radix:
    mov cl, [bx+1]
    add si, 2
%else
    mov ax, [si]
    or ah, 0x20
    cmp ax, '0x'
    jne .first
    add si, 2
    mov cx, 16
%endif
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

%ifdef CF_COMMAND_OVERLAYS
asm_number_radices db "x",16,"o",8,"q",8,"b",2,"d",10,0
%endif

%ifndef CF_COMMAND_OVERLAYS
%include "bootstrap-command.inc"
%endif

%ifndef CF_COMMAND_OVERLAYS
%include "uuencode.inc"
%endif

%ifndef CF_COMMAND_OVERLAYS
%include "as-patterns.inc"
%endif

make_bootstrap db "bootstrap",0
make_bootstrap_space db "bootstrap ",0
make_bootstrap_space_end:
%ifndef CF_COMMAND_OVERLAYS
bootstrap_output db "/usr/obj/FULL286.COM",0
%endif
make_buildworld db "build"
make_world db "world",0
make_buildkernel db "build"
make_kernel db "kernel",0
%ifdef CF_COMMAND_OVERLAYS
make_preview_cc db "cc ",0
make_preview_as db "as ",0
make_preview_kernel db "make "
make_kernel_space db "kernel ",0
%else
make_kernel_space db "kernel ",0
make_usage db "usage: make [-f FILE] [TARGET | world | buildkernel | kernel SOURCE]",13,10,0
make_manifest_error db "make: bad or missing rule",13,10,0
%endif
make_manifest_path db "/usr/src/"
make_local_path db "Makefile",0
%ifndef CF_COMMAND_OVERLAYS
make_file_option db "-f ",0
%endif
%ifndef CF_COMMAND_OVERLAYS
built_world db "Built userland targets",13,10,0
linked_msg db "Linked "
kernel_output db "/usr/obj/286BSD.COM",0
%endif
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
asm_symbol_table dw 0
asm_symbol_limit dw 0
%endif
%ifndef CF_COMMAND_OVERLAYS
build_args db "-o ",0
    times LINE_MAX-2 db 0
%endif
make_key dw 0
%ifndef CF_COMMAND_OVERLAYS
make_manifest_size dw 0
%endif
