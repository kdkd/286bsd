; Expand one bounded recipe line into the resident command buffer.
%define MAKE_REFERENCE_DEPTH 8

overlay_make_recipe:
    sys SYS_TTY_BREAK
    cmp al, 3
    je .interrupt
    mov di, U(build_args)
    mov ah, [U(make_mode)]
.prefix:
    jcxz .empty
    mov al, [si]
    cmp al, ' '
    jbe .consume
    cmp al, '#'
    je .empty
    cmp al, '@'
    je .silent
    cmp al, '-'
    jne .expand
    or ah, MAKE_RECIPE_IGNORE
    jmp .consume
.silent:
    or ah, MAKE_RECIPE_SILENT
.consume:
    inc si
    dec cx
    jmp .prefix
.expand:
    mov [U(make_recipe_flags)], ah
    mov dx, MAKE_REFERENCE_DEPTH
    call make_recipe_text
    jc .invalid
.empty:
    mov byte [di], 0
    jmp ok
.invalid:
    say make_expansion_error
    mov ax, 2
    ret
.interrupt:
    mov byte [U(script_stop)], 1
    mov ax, 130
    ret

; BP is a byte offset in the expanded dependency list, or -1 to save the
; full list for automatic variables and timestamps. Return the next offset
; plus one, leaving AX=1 available for a failed overlay load.
overlay_make_next_dependency:
    mov di, U(build_args)
    mov dx, MAKE_REFERENCE_DEPTH
    call make_recipe_text
    jc .invalid
    mov byte [di], 0
    mov si, U(build_args)
    cmp bp, -1
    je .store
    add si, bp
    cmp si, di
    jae .end
    call skip_spaces
    cmp byte [si], 0
    je .end
    mov di, U(world_queue)
.word:
    cmp di, U(world_queue)+FILE_NAME-1
    jae .invalid
    movsb
    cmp byte [si], ' '
    ja .word
    mov byte [di], 0
    mov ax, si
    sub ax, U(build_args)
    inc ax
    ret
.store:
    call skip_spaces
    cmp di, si
    jbe .ready
.trim:
    cmp byte [di-1], ' '
    ja .ready
    dec di
    cmp di, si
    ja .trim
.ready:
    mov byte [di], 0
    mov di, U(make_rule_text)
    call copy_string
.end:
    xor ax, ax
    ret
.invalid:
    cmp bp, -1
    je overlay_make_recipe.invalid
    say make_expansion_error
    mov ax, -1
    ret

; SI:CX is an input span, DI is the moving output pointer and DX is the
; remaining nesting limit. Recursive expansion handles variable aliases.
make_recipe_text:
    test cx, cx
    jz .done
.next:
    lodsb
    dec cx
    cmp al, '$'
    jne .literal
    test cx, cx
    jz .literal
    mov ah, [si]
    cmp ah, '$'
    je .dollar
    cmp ah, '@'
    je .automatic
    cmp ah, '<'
    je .automatic
    cmp ah, '>'
    je .automatic
    cmp ah, '?'
    je .automatic
    cmp ah, '+'
    je .automatic
    cmp ah, '^'
    je .automatic
    cmp ah, '('
    je .paren
    cmp ah, '{'
    jne .literal
    mov ah, '}'
    jmp .name
.paren:
    mov ah, ')'
.name:
    inc si
    dec cx
    mov bx, si
    call make_reference_end
    jc .bad
    push si
    push cx
    push bp
    lea bp, [si-1]
    mov cx, si
    sub cx, bx
    dec cx
    mov si, bx
    call make_reference_value
    jc .reference_restore
    push bx
    push di
    push ax
    dec dx
    jz .reference_depth
    call make_recipe_text
    jmp .reference_done
.reference_depth:
    stc
.reference_done:
    inc dx
    pop ax
    pop bx
    pop si
    jc .reference_restore
    test al, al
    jz .reference_restore
    cmp al, 'M'
    je .filter
    cmp al, 'N'
    je .filter
    cmp al, '='
    je .suffix
    cmp al, 'S'
    je .substitute
    cmp al, 'Q'
    je .quote
    call make_path_words
.reference_restore:
    pop bp
    jmp .rest
.filter:
    call make_filter_words
    jmp .reference_restore
.suffix:
    call make_suffix_words
    jmp .reference_restore
.substitute:
    call make_substitute_words
    jmp .reference_restore
.quote:
    call make_quote_shell
    jmp .reference_restore
.depth:
    stc
.rest:
    pop cx
    pop si
    jc .bad
    jmp .advance
.dollar:
    inc si
    dec cx
.literal:
    cmp di, U(build_args)+LINE_MAX
    jae .bad
    stosb
.advance:
    jcxz .done
    jmp .next
.done:
    clc
    ret
.bad:
    stc
    ret
.automatic:
    inc si
    dec cx
    push si
    push cx
    cmp ah, '^'
    je .unique
    cmp ah, '?'
    jne .select
    mov ax, MAKE_REFERENCE_DEPTH
    sub ax, dx
    call make_recipe_outdated
    jmp .emit
.select:
    call make_recipe_automatic_value
.emit:
    mov ax, di
    add ax, cx
    cmp ax, U(build_args)+LINE_MAX
    ja .depth
    rep movsb
    clc
    jmp .rest
.unique:
    call make_recipe_unique_sources
    jmp .rest

; Skip nested references when looking for the closing byte in AH.
make_reference_end:
    jcxz .bad
    lodsb
    dec cx
    cmp al, ah
    je .done
    cmp al, '$'
    jne make_reference_end
    jcxz .bad
    mov al, [si]
    cmp al, '$'
    je .skip_dollar
    cmp al, '('
    je .paren
    cmp al, '{'
    jne make_reference_end
    mov al, '}'
    jmp .nested
.paren:
    mov al, ')'
.nested:
    dec dx
    jz .depth
    push ax
    mov ah, al
    inc si
    dec cx
    call make_reference_end
    pop ax
    inc dx
    jnc make_reference_end
    ret
.skip_dollar:
    inc si
    dec cx
    jmp make_reference_end
.depth:
    inc dx
.bad:
    stc
    ret
.done:
    clc
    ret

; Resolve one modifier. AL selects a transformation after expansion,
; or zero when the chosen text only needs recursive expansion.
make_reference_value:
    mov bx, si
    mov ax, cx
.name:
    jcxz .plain
    cmp byte [bx], ':'
    je .modifier
    inc bx
    dec cx
    jmp .name
.plain:
    mov cx, ax
    call make_recipe_reference
    jc .bad
    xor al, al
    ret
.modifier:
    sub cx, 2
    jc .bad
    mov al, [bx+1]
    cmp al, 'U'
    je .lookup
    cmp al, 'D'
    jne .path
.lookup:
    push dx
    mov dh, al
    push cx
    lea ax, [bx+2]
    push ax
    mov cx, bx
    sub cx, si
    call make_recipe_reference
    pop bx
    pop ax
    jc .lookup_error
    test si, si
    jz .undefined
    cmp dh, 'U'
    je .ready
    jmp .alternate
.undefined:
    cmp dh, 'D'
    je .ready
.alternate:
    mov si, bx
    mov cx, ax
.ready:
    pop dx
    xor al, al
    ret
.lookup_error:
    pop dx
    ret
.path:
    cmp al, 'M'
    je .filter
    cmp al, 'N'
    je .filter
    cmp al, 'S'
    je .path_value
    jcxz .path_flag
    jmp .suffix
.path_flag:
    cmp al, 'H'
    je .path_value
    cmp al, 'T'
    je .path_value
    cmp al, 'R'
    je .path_value
    cmp al, 'E'
    je .path_value
    cmp al, 'Q'
    je .path_value
.suffix:
    mov al, '='
.path_value:
.filter:
    cmp al, '='
    push ax
    lea ax, [bx+2]
    jne .pattern
    dec ax
.pattern:
    push ax
    mov cx, bx
    sub cx, si
    call make_recipe_reference
    pop bx
    pop ax
    ret
.bad:
    stc
    ret

; Quote the expanded value as one shell word, within the recipe buffer.
make_quote_shell:
    push dx
    mov si, bx
    mov cx, di
    sub cx, si
    mov di, U(root_buffer_a)
    rep movsb
    mov dx, di
    mov si, U(root_buffer_a)
    mov di, bx
.byte:
    cmp si, dx
    jae .done
    lodsb
    cmp al, ' '
    jbe .escape
    mov bx, U(make_quote_chars)
.special:
    cmp byte [bx], 0
    je .emit
    cmp al, [bx]
    je .escape
    inc bx
    jmp .special
.escape:
    cmp di, U(build_args)+LINE_MAX
    jae .full
    mov byte [di], 92
    inc di
.emit:
    cmp di, U(build_args)+LINE_MAX
    jae .full
    stosb
    jmp .byte
.done:
    clc
    jmp .return
.full:
    stc
.return:
    pop dx
    ret

make_quote_chars db "!#&()*;<>?[]{}|~$=",34,39,92,96,0

; Edit the expanded span BX:DI in place. All replacements fit within
; their source words except suffix substitutions, which copy input first.
make_path_words:
    push dx
    push bp
    xor ah, ah
    cmp al, 'M'
    je .start
    cmp al, 'N'
    je .start
    cmp al, '='
    je .start
    mov ah, '/'
    cmp al, 'R'
    je .dot
    cmp al, 'E'
    jne .start
.dot:
    mov ah, '.'
.start:
    mov dx, di
    mov si, bx
    mov di, bx
    xor bp, bp
    cmp al, '='
    jne .skip
    mov cx, dx
    sub cx, si
    mov di, U(root_buffer_a)
    rep movsb
    mov dx, di
    mov si, U(root_buffer_a)
    mov di, bx
.skip:
    cmp si, dx
    jae .done
    cmp byte [si], ' '
    ja .word
    inc si
    jmp .skip
.word:
    mov cx, si
    xor bx, bx
.scan:
    cmp si, dx
    jae .found
    cmp byte [si], ' '
    jbe .found
    cmp [si], ah
    jne .advance
    mov bx, si
.advance:
    inc si
    jmp .scan
.found:
    cmp al, '='
    je .prefix
    test ah, ah
    jnz .suffix
    call make_filter_match
    jc .skip
    jmp .prefix
.suffix:
    cmp al, 'E'
    jne .prefix
    test bx, bx
    jz .skip
.prefix:
    test bp, bp
    jz .first
    cmp di, U(build_args)+LINE_MAX
    jae .overflow
    mov byte [di], ' '
    inc di
.first:
    mov bp, 1
    push si
    cmp al, '='
    je .replace_suffix
    cmp al, 'H'
    je .head
    cmp al, 'R'
    je .root
    test bx, bx
    jz .copy
    lea cx, [bx+1]
    jmp .copy
.head:
    test bx, bx
    jnz .root
    mov byte [di], '.'
    inc di
    jmp .next_word
.root:
    test bx, bx
    jz .copy
    mov si, bx
.copy:
    xchg si, cx
    sub cx, si
    rep movsb
.next_word:
    pop si
    jmp .skip
.replace_suffix:
    call make_suffix_copy
    jnc .next_word
    pop si
.overflow:
    stc
    jmp .return
.done:
    clc
.return:
    pop bp
    pop dx
    ret

; The System V form has two literal suffixes divided by the first '='.
make_suffix_words:
    push di
    push bx
    mov di, si
    xor bx, bx
.scan:
    cmp di, bp
    jae .ready
    cmp byte [di], '%'
    je .bad
    cmp byte [di], '='
    jne .advance
    test bx, bx
    jnz .advance
    mov bx, di
.advance:
    inc di
    jmp .scan
.ready:
    test bx, bx
    jz .bad
    mov [U(make_suffix_old)], si
    mov ax, bx
    sub ax, si
    mov [U(make_suffix_old_size)], ax
    inc bx
    mov [U(make_suffix_new)], bx
    sub di, bx
    mov [U(make_suffix_new_size)], di
    pop bx
    pop di
    mov al, '='
    jmp make_path_words
.bad:
    pop bx
    pop di
    stc
    ret

; Copy the word at CX:SI to DI, substituting the last bytes on a match.
make_suffix_copy:
    push ax
    push dx
    push bp
    mov dx, si
    xor bp, bp
    mov bx, si
    sub bx, [U(make_suffix_old_size)]
    cmp bx, cx
    jb .copy
    push cx
    push di
    mov si, bx
    mov di, [U(make_suffix_old)]
    mov cx, [U(make_suffix_old_size)]
    test cx, cx
    jz .compared
    repe cmpsb
.compared:
    pop di
    pop cx
    jne .copy
    mov dx, bx
    mov bp, [U(make_suffix_new_size)]
.copy:
    mov si, cx
    mov cx, dx
    sub cx, si
    mov ax, di
    add ax, cx
    add ax, bp
    cmp ax, U(build_args)+LINE_MAX
    ja .overflow
    rep movsb
    mov cx, bp
    mov si, [U(make_suffix_new)]
    rep movsb
    clc
    jmp .done
.overflow:
    stc
.done:
    pop bp
    pop dx
    pop ax
    ret

make_suffix_old dw 0
make_suffix_old_size dw 0
make_suffix_new dw 0
make_suffix_new_size dw 0

; BP is the closing delimiter and SI the beginning of the pattern text.
make_filter_words:
    mov ah, [bp]
    push ax
    mov [U(make_filter_pattern)], si
    mov byte [bp], 0
    call make_path_words
    pop ax
    mov [bp], ah
    ret

; CX:SI is one nonempty word. The expansion buffer has a spare byte at
; the end, so a separator at SI can be replaced for the match and restored.
make_filter_match:
    push ax
    mov ah, [si]
    mov byte [si], 0
    pusha
    mov di, [U(make_filter_pattern)]
    mov si, cx
    call make_glob_match
    popa
    mov [si], ah
    pop ax
    jc .different
    cmp al, 'M'
    je .keep
    stc
    ret
.different:
    cmp al, 'N'
    jne .discard
.keep:
    clc
    ret
.discard:
    stc
    ret

%include "glob.inc"
shell_glob make_glob_match, 1, 0
%unmacro shell_glob 3
make_filter_pattern dw 0

; AH selects the target, first prerequisite, or entire prerequisite span.
make_recipe_automatic_value:
    mov si, U(make_rule_text)
    mov bx, si
    cmp ah, '@'
    jne .scan
    mov si, [U(make_rule_name)]
    mov bx, si
.scan:
    mov al, [bx]
    test al, al
    jz .done
    cmp ah, '>'
    je .next
    cmp ah, '+'
    je .next
    cmp al, ' '
    jbe .done
    cmp ah, '@'
    jne .next
    cmp al, ':'
    je .done
.next:
    inc bx
    jmp .scan
.done:
    mov cx, bx
    sub cx, si
    ret

; AX is the reference depth. Build the value in that depth's scratch
; buffer so an expansion or modifier can use it as an ordinary span.
make_recipe_outdated:
    push di
    push dx
    imul di, ax, LINE_MAX+1
    add di, U(make_value_buffer)
    mov dx, di
    mov si, U(make_rule_text)
.next:
    call skip_spaces
    cmp byte [si], 0
    je .done
    call make_outdated_mask
    test [U(make_outdated)+bx], al
    mov bx, si
    pushf
.word:
    inc bx
    cmp byte [bx], ' '
    ja .word
    popf
    jz .advance
    cmp di, dx
    je .copy
    mov al, ' '
    stosb
.copy:
    mov cx, bx
    sub cx, si
    rep movsb
.advance:
    mov si, bx
    jmp .next
.done:
    mov cx, di
    sub cx, dx
    mov si, dx
    pop dx
    pop di
    ret

; Emit the first occurrence of each prerequisite in its original order.
make_recipe_unique_sources:
    push dx
    mov dx, di
    mov si, U(make_rule_text)
.next:
    call skip_spaces
    cmp byte [si], 0
    je .done
    mov bx, si
.word:
    inc bx
    cmp byte [bx], ' '
    ja .word
    mov cx, bx
    sub cx, si
    call make_prerequisite_seen
    jc .advance
    mov ax, di
    add ax, cx
    cmp di, dx
    je .check
    inc ax
.check:
    cmp ax, U(build_args)+LINE_MAX
    ja .overflow
    cmp di, dx
    je .copy
    mov al, ' '
    stosb
.copy:
    rep movsb
.advance:
    mov si, bx
    jmp .next
.done:
    clc
    jmp .restore
.overflow:
    stc
.restore:
    pop dx
    ret

; Compare the current word against the preceding words in the source list.
make_prerequisite_seen:
    pusha
    mov bp, si
    mov di, U(make_rule_text)
.next:
    cmp di, bp
    jae .missing
    cmp byte [di], ' '
    jbe .space
    push di
    push cx
    mov si, bp
    repe cmpsb
    jne .different
    cmp byte [di], ' '
    jbe .found
.different:
    pop cx
    pop di
.skip:
    inc di
    cmp byte [di], ' '
    ja .skip
.space:
    inc di
    jmp .next
.found:
    add sp, 4
    stc
    jmp .restore
.missing:
    clc
.restore:
    popa
    ret

; Keep any copied or appended value intact while nested references expand.
make_recipe_reference:
    mov ax, MAKE_REFERENCE_DEPTH
    sub al, dl
    jmp make_recipe_variable.at_depth

; Start with exported variables and defaults, then read assignments in order.
make_recipe_variable:
    xor ax, ax
.at_depth:
    push di
    push dx
    mov [U(make_variable_name)], si
    mov [U(make_variable_size)], cx
    mov word [U(make_value)], 0
    mov word [U(make_value_size)], 0
    test cx, cx
    jz .result
    cmp cx, 7
    je .check_special
.ordinary:
    imul ax, ax, LINE_MAX+1
    add ax, U(make_value_buffer)
    mov [U(make_value_dest)], ax
    call .inherited
    jnc .manifest
    test byte [U(make_mode)], MAKE_ENV_OVERRIDE
    jnz .override
.manifest:
    mov si, U(make_manifest_buffer)
    mov cx, [U(make_manifest_size)]
    call .scan
.cli:
    mov si, U(world_queue)
    mov cx, [U(make_cli_size)]
    call .scan
.result:
    mov si, [U(make_value)]
    mov cx, [U(make_value_size)]
    cmp cx, -1
    cmc
.return:
    pop dx
    pop di
    ret
.override:
    ; Before normalization, command-line assignments live in world_queue.
    mov si, [U(make_cli_start)]
    test si, si
    jz .cli
    mov cx, U(make_manifest_buffer)
    add cx, [U(make_manifest_size)]
    sub cx, si
    call .scan
    jmp .result
.scan:
.line:
    call next_text_line
    jc .scanned
    cmp byte [di], 9
    je .line
    call .spaces
    mov dx, [U(make_variable_size)]
    cmp bx, dx
    jbe .line
    push si
    push cx
    cmp bx, 8
    jb .assignment
    cmp word [di], '.u'
    jne .assignment
    cmp word [di+2], 'nd'
    jne .assignment
    cmp word [di+4], 'ef'
    jne .assignment
    mov al, [di+6]
    cmp al, ' '
    je .undef
    cmp al, 9
    je .undef
.assignment:
    mov si, [U(make_variable_name)]
    mov cx, dx
    repe cmpsb
    jne .restore
    sub bx, dx
    call .spaces
    jz .restore
    cmp word [di], '+='
    je .append
    cmp word [di], '?='
    jne .assign
    cmp word [U(make_value)], 0
    jne .restore
    inc di
    dec bx
.assign:
    cmp byte [di], '='
    jne .restore
    inc di
    dec bx
    call .spaces
.store:
    mov [U(make_value)], di
    mov [U(make_value_size)], bx
.restore:
    pop cx
    pop si
    jmp .line
.append:
    add di, 2
    sub bx, 2
    call .spaces
    mov ax, [U(make_value_size)]
    test ax, ax
    jz .store
    test bx, bx
    jz .restore
    add ax, bx
    jc .full
    cmp ax, LINE_MAX-1
    ja .full
    ; Insert one space between nonempty pieces.
    mov si, [U(make_value)]
    mov cx, [U(make_value_size)]
    push di
    mov di, [U(make_value_dest)]
    rep movsb
    mov al, ' '
    stosb
    pop si
    mov cx, bx
    rep movsb
    mov ax, [U(make_value_dest)]
    sub di, ax
    mov [U(make_value)], ax
    mov [U(make_value_size)], di
    jmp .restore
.undef:
    add di, 7
    sub bx, 7
    call .spaces
    cmp bx, dx
    jb .restore
    mov si, [U(make_variable_name)]
    mov cx, dx
    repe cmpsb
    jne .restore
    sub bx, dx
    call .spaces
    jz .inherited_value
    cmp byte [di], '#'
    jne .restore
.inherited_value:
    mov word [U(make_value)], 0
    mov word [U(make_value_size)], 0
    call .inherited
    jmp .restore
.inherited:
    mov si, [U(make_variable_name)]
    mov cx, [U(make_variable_size)]
    call make_default_value
    jmp make_environment_value
.full:
    or word [U(make_value_size)], byte -1
    jmp .restore
.spaces:
    test bx, bx
    jz .nonspace
    cmp byte [di], ' '
    je .skip_space
    cmp byte [di], 9
    jne .nonspace
.skip_space:
    inc di
    dec bx
    jmp .spaces
.nonspace:
    test bx, bx
    ret
.scanned:
    ret
.check_special:
    mov di, U(make_target_var)
    repe cmpsb
    je .target
    mov si, [U(make_variable_name)]
    mov di, U(make_sources_var)
    mov cx, 7
    repe cmpsb
    je .sources
    mov si, [U(make_variable_name)]
    mov di, U(make_implicit_var)
    mov cx, 7
    repe cmpsb
    je .first
    mov si, [U(make_variable_name)]
    mov di, U(make_outdated_var)
    mov cx, 7
    repe cmpsb
    je .outdated
    mov cx, 7
    jmp .ordinary
.target:
    mov ah, '@'
    jmp .special
.sources:
    mov ah, '>'
    jmp .special
.first:
    mov ah, '<'
    jmp .special
.outdated:
    call make_recipe_outdated
    clc
    jmp .return
.special:
    call make_recipe_automatic_value
    clc
    jmp .return

; Defaults contain a counted name followed by a pointer to its value.
make_default_value:
    mov bx, U(make_defaults)
.next:
    xor ax, ax
    mov al, [bx]
    test al, al
    jz .done
    inc bx
    cmp ax, cx
    jne .skip
    push si
    push cx
    mov di, bx
    repe cmpsb
    pop cx
    pop si
    je .found
.skip:
    add bx, ax
    add bx, 2
    jmp .next
.found:
    add bx, ax
    mov di, [bx]
    jmp make_string_value
.done:
    ret

; Shell records hold the length and export bit, NAME and value.
; Carry indicates an exported value, including an empty string.
make_environment_value:
    push es
    mov es, [U(shell_var_segment)]
    mov bx, [U(shell_var_base)]
.record:
    mov ax, [es:bx]
    test ax, ax
    jz .done
    and ah, SHELL_VAR_LENGTH_HIGH
    test byte [es:bx+1], SHELL_VAR_EXPORT_FLAG
    je .skip
    mov cx, [U(make_variable_size)]
    cmp cx, ax
    jae .skip
    mov si, [U(make_variable_name)]
    lea di, [bx+2]
    repe cmpsb
    jne .skip
    cmp byte [es:di], 0
    jne .skip
    add ax, bx
    sub ax, di
    cmp ax, LINE_MAX+2
    ja .too_long
    lea si, [di+1]
    mov di, [U(make_value_dest)]
.value:
    es lodsb
    mov [di], al
    inc di
    test al, al
    jnz .value
    pop es
    mov di, [U(make_value_dest)]
    call make_string_value
    stc
    ret
.done:
    pop es
    clc
    ret
.too_long:
    mov word [U(make_value_size)], -1
    pop es
    stc
    ret
.skip:
    add bx, ax
    jmp .record

make_string_value:
    mov [U(make_value)], di
    mov cx, -1
    xor al, al
    repne scasb
    not cx
    dec cx
    mov [U(make_value_size)], cx
    ret

%macro make_default 2
    %strlen %%length %1
    db %%length, %1
    dw U(%2)
%endmacro

make_defaults:
    make_default "CC", make_default_cc
    make_default "MAKE", make_default_command
    make_default ".MAKE", make_default_command
    make_default ".CURDIR", cwd_path
    make_default ".OBJDIR", cwd_path
    make_default "MACHINE", make_default_machine
    make_default "MACHINE_ARCH", make_default_machine
    db 0
make_default_cc db "cc",0
make_default_command db "make",0
make_default_machine db BSD_MACHINE,0
make_target_var db ".TARGET"
make_sources_var db ".ALLSRC"
make_implicit_var db ".IMPSRC"
make_outdated_var db ".OODATE"
make_expansion_error db "make: invalid or oversized recipe expansion",13,10,0
make_variable_name dw 0
make_variable_size dw 0
make_value dw 0
make_value_size dw 0
make_value_dest dw 0
make_cli_size dw 0
