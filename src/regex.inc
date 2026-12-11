%include "ascii-classes.inc"

; Compile an extended grep pattern into a bounded Thompson machine.
; Fragments return the entry in AX and an unresolved edge list in DX.
%define RX_KIND 0
%define RX_BYTE 1
%define RX_NEXT 2
%define RX_ALT 4
%define RX_VISIT 6
%define RX_BYTES 8
%define RX_MAX 64
%define RX_CLASS_MAX 12
%define RX_CHAR 1
%define RX_ANY 2
%define RX_CLASS 3
%define RX_SPLIT 4
%define RX_JUMP 5
%define RX_BOL 6
%define RX_EOL 7
%define RX_ACCEPT 8
%define RX_CAPTURE_OPEN 9
%define RX_CAPTURE_CLOSE 10

; These operators are escaped in basic regular expressions.
rx_extended_operator:
    push di
    mov di, U(rx_extended_operators)
    mov cx, rx_extended_operators_end-rx_extended_operators
    repne scasb
    pop di
    ret

rx_extended_operators db "()|+?{}"
rx_extended_operators_end:

rx_compile:
    xor al, al
rx_compile_captures:
    mov [U(rx_group_limit)], al
    mov byte [U(rx_group_count)], 0
    push si
    mov si, U(rx_pattern)
    mov word [U(rx_free)], U(rx_nodes)
    mov word [U(rx_free_class)], U(rx_classes)
    mov word [U(rx_generation)], 0
    mov byte [U(rx_depth)], 0
    call rx_expression
    jc .discard
    cmp byte [si], 0
    jne .discard
    mov cl, [U(rx_group_count)]
    cmp cl, [U(rx_group_limit)]
    jne .discard
    mov [U(rx_entry)], ax
    push dx
    mov ax, RX_ACCEPT
    call rx_node
    pop dx
    jc .discard
    call rx_patch
    pop si
    clc
    ret
.discard:
    pop si
    stc
    ret

rx_node:
    mov bx, [U(rx_free)]
    cmp bx, U(rx_nodes)+RX_MAX*RX_BYTES
    jae .full
    add word [U(rx_free)], RX_BYTES
    mov [bx], ax
    xor ax, ax
    mov [bx+RX_NEXT], ax
    mov [bx+RX_ALT], ax
    mov [bx+RX_VISIT], ax
    mov ax, bx
    lea dx, [bx+RX_NEXT]
    clc
    ret
.full:
    stc
    ret

; Replace each unresolved edge in DX with the destination in AX.
rx_patch:
    push bx
.edge:
    mov bx, dx
    mov dx, [bx]
    mov [bx], ax
    test dx, dx
    jnz .edge
    pop bx
    ret

; Add the exits in DX to the list headed by BX, returning the combined list.
rx_join:
    push bx
.edge:
    cmp word [bx], 0
    je .append
    mov bx, [bx]
    jmp .edge
.append:
    mov [bx], dx
    pop dx
    ret

rx_expression:
    call rx_sequence
    jc .done
.branch:
    cmp byte [si], '|'
    jne .end
    inc si
    push ax
    push dx
    call rx_sequence
    jc .drop_branch
    pop bx
    call rx_join
    pop cx
    push dx
    push cx
    push ax
    mov ax, RX_SPLIT
    call rx_node
    jc .drop_split
    pop word [bx+RX_NEXT]
    pop word [bx+RX_ALT]
    pop dx
    jmp .branch
.drop_split:
    pop ax
.drop_branch:
    add sp, 4
    stc
.done:
    ret
.end:
    clc
    ret

rx_sequence:
    xor ax, ax
    xor dx, dx
.factor:
    cmp byte [si], 0
    je .finish
    cmp byte [si], ')'
    je .finish
    cmp byte [si], '|'
    je .finish
    push ax
    push dx
    call rx_factor
    jc .drop
    pop bx
    test bx, bx
    jz .first
    push dx
    mov dx, bx
    call rx_patch
    pop dx
    pop ax
    jmp .factor
.first:
    add sp, 2
    jmp .factor
.finish:
    test ax, ax
    jnz .done
    mov ax, RX_JUMP
    jmp rx_node
.done:
    clc
    ret
.drop:
    add sp, 4
    stc
    ret

rx_factor:
    push si
    call rx_atom
    pop di
    jc .done
    mov cl, [si]
    cmp cl, '{'
    je rx_counted
    cmp cl, '*'
    je .repeat
    cmp cl, '+'
    je .repeat
    cmp cl, '?'
    jne .good
.repeat:
    inc si
    jmp short rx_quantify
.good:
    clc
.done:
    ret

; Apply a repetition operator in CL to an already compiled fragment.
rx_quantify:
    push ax
    push dx
    push cx
    mov ax, RX_SPLIT
    call rx_node
    jc .drop
    pop cx
    pop dx
    pop di
    mov [bx+RX_ALT], di
    cmp cl, '?'
    je .optional
    call rx_patch
    lea dx, [bx+RX_NEXT]
    cmp cl, '+'
    jne .good
    mov ax, di
    jmp .good
.optional:
    mov [bx+RX_NEXT], dx
    lea dx, [bx+RX_NEXT]
.good:
    clc
.done:
    ret
.drop:
    add sp, 6
    stc
    ret

; Reparse the atom to append independent fragments. Keep the frame on
; the stack because a repeated group can contain another counted atom.
%define RX_COUNT_ATOM -2
%define RX_COUNT_ENTRY -4
%define RX_COUNT_FIRST_EXIT -6
%define RX_COUNT_REQUIRED -8
%define RX_COUNT_COPIES -10
%define RX_COUNT_EXIT -12
%define RX_COUNT_OPEN -14

rx_counted:
    push bp
    mov bp, sp
    push di
    push ax
    push dx
    sub sp, 8
    inc si
    call rx_count_bound
    jc .failed
    mov [bp+RX_COUNT_REQUIRED], ax
    mov word [bp+RX_COUNT_OPEN], 0
    cmp byte [si], ','
    jne .bound
    inc si
    cmp byte [si], '}'
    je .unbounded
    call rx_count_bound
    jc .failed
    cmp ax, [bp+RX_COUNT_REQUIRED]
    jb .failed
    jmp short .bound
.unbounded:
    mov word [bp+RX_COUNT_OPEN], 1
    mov ax, [bp+RX_COUNT_REQUIRED]
    test ax, ax
    jnz .bound
    inc ax
.bound:
    cmp byte [si], '}'
    jne .failed
    inc si
    test ax, ax
    jz .empty
    mov [bp+RX_COUNT_COPIES], ax
    mov word [bp+RX_COUNT_EXIT], 0
    mov ax, [bp+RX_COUNT_ENTRY]
    mov dx, [bp+RX_COUNT_FIRST_EXIT]
.copy:
    cmp word [bp+RX_COUNT_COPIES], 1
    jne .minimum
    cmp word [bp+RX_COUNT_OPEN], 0
    je .minimum
    mov cl, '+'
    cmp word [bp+RX_COUNT_REQUIRED], 0
    jne .quantify
    mov cl, '*'
    jmp short .quantify
.minimum:
    mov cl, '?'
    cmp word [bp+RX_COUNT_REQUIRED], 0
    je .quantify
    dec word [bp+RX_COUNT_REQUIRED]
    jmp short .attach
.quantify:
    call rx_quantify
    jc .failed
.attach:
    mov bx, [bp+RX_COUNT_EXIT]
    test bx, bx
    jz .first
    push dx
    mov dx, bx
    call rx_patch
    pop dx
    jmp short .next
.first:
    mov [bp+RX_COUNT_ENTRY], ax
.next:
    mov [bp+RX_COUNT_EXIT], dx
    dec word [bp+RX_COUNT_COPIES]
    jz .complete
    push si
    mov si, [bp+RX_COUNT_ATOM]
    call rx_atom
    pop si
    jnc .copy
    jmp short .failed
.complete:
    mov ax, [bp+RX_COUNT_ENTRY]
    clc
    jmp short .done
.empty:
    mov ax, RX_JUMP
    call rx_node
    jmp short .done
.failed:
    stc
.done:
    mov sp, bp
    pop bp
    ret

rx_count_bound:
    call parse_decimal_count
    jc .bad
    test dx, dx
    jnz .bad
    cmp ax, RX_MAX
    ja .bad
    clc
    ret
.bad:
    stc
    ret

%undef RX_COUNT_ATOM
%undef RX_COUNT_ENTRY
%undef RX_COUNT_FIRST_EXIT
%undef RX_COUNT_REQUIRED
%undef RX_COUNT_COPIES
%undef RX_COUNT_EXIT
%undef RX_COUNT_OPEN

rx_atom:
    lodsb
    cmp al, '('
    je .group
    cmp al, '['
    je rx_compile_class
    cmp al, '.'
    je .any
    cmp al, '^'
    je .bol
    cmp al, '$'
    je .eol
    cmp al, '*'
    je .bad
    cmp al, '+'
    je .bad
    cmp al, '?'
    je .bad
    cmp al, '{'
    je .bad
    cmp al, 92
    jne .literal
    lodsb
    test al, al
    jz .bad
    cmp al, '1'
    jb .literal
    cmp al, '9'
    jbe .bad
.literal:
    test byte [U(grep_flags)], GREP_INSENSITIVE
    jz .exact
    call grep_lower
.exact:
    mov ah, al
    mov al, RX_CHAR
    jmp rx_node
.any:
    mov ax, RX_ANY
    jmp rx_node
.bol:
    mov ax, RX_BOL
    jmp rx_node
.eol:
    mov ax, RX_EOL
    jmp rx_node
.group:
    inc byte [U(rx_depth)]
    cmp byte [U(rx_depth)], 8
    ja .bad
    call rx_group_number
    push ax
    call rx_expression
    pop cx
    dec byte [U(rx_depth)]
    jc .done
    cmp byte [si], ')'
    jne .bad
    inc si
    test cl, cl
    jnz rx_capture_group
    clc
.done:
    ret
.bad:
    stc
    ret

; Count opening parentheses in source order. A counted repetition
; reparses the same atom and must reuse its original group number.
rx_group_number:
    xor ax, ax
    cmp byte [U(rx_group_limit)], 0
    je .done
    mov cl, [U(rx_group_count)]
    xor ch, ch
    mov di, U(rx_group_source)
    mov ax, si
    jcxz .new
    repne scasw
    je .found
.new:
    mov al, [U(rx_group_count)]
    cmp al, [U(rx_group_limit)]
    je .unused
    mov [di], si
    inc byte [U(rx_group_count)]
.found:
    mov al, [U(rx_group_count)]
    sub al, cl
    ret
.unused:
    xor al, al
.done:
    ret

; Attach epsilon states that save the ends of a captured subexpression.
rx_capture_group:
    push dx
    push ax
    mov ah, cl
    mov al, RX_CAPTURE_OPEN
    call rx_node
    jc .failed
    pop word [bx+RX_NEXT]
    ; Save the last nested group so a new parent match can clear it.
    xor dx, dx
    mov dl, [U(rx_group_count)]
.last_group:
    cmp dl, cl
    je .contained
    mov di, dx
    shl di, 1
    cmp [U(rx_group_source)+di-2], si
    jb .contained
    dec dx
    jmp .last_group
.contained:
    mov [bx+RX_ALT], dl
    pop dx
    push ax
    push dx
    mov ah, cl
    mov al, RX_CAPTURE_CLOSE
    call rx_node
    jc .failed
    pop di
    push dx
    mov dx, di
    call rx_patch
    pop dx
    pop ax
    ret
.failed:
    add sp, 4
    stc
    ret

rx_compile_class:
    mov di, U(root_buffer_a)
    push di
    mov cx, 16
    xor ax, ax
    rep stosw
    pop di
    mov byte [U(rx_inverse)], 0
    cmp byte [si], '^'
    jne .item
    inc si
    mov byte [U(rx_inverse)], 1
.item:
    cmp word [si], '[:'
    jne .byte
    call rx_named_class
    jc .bad
    cmp byte [si], '-'
    jne .more
    cmp byte [si+1], ']'
    jne .bad
    jmp .more
.byte:
    call .class_byte
    jc .bad
    mov dl, al
    mov dh, al
    cmp byte [si], '-'
    jne .range
    cmp byte [si+1], ']'
    je .range
    inc si
    call .class_byte
    jc .bad
    cmp al, dl
    jb .bad
    mov dh, al
.range:
    call rx_set_class_range
.more:
    cmp byte [si], ']'
    jne .item
    inc si
    call rx_class_bitmap
    jc .done
    mov al, RX_CLASS
    mov ah, [U(rx_inverse)]
    call rx_node
    jc .done
    mov [bx+RX_ALT], di
.done:
    ret
.class_byte:
    lodsb
    test al, al
    jz .bad
    cmp al, 92
    je .escaped
    cmp al, '['
    jne .ordinary
    cmp byte [si], ':'
    je .bad
    cmp byte [si], '.'
    je .bad
    cmp byte [si], '='
    je .bad
.ordinary:
    clc
    ret
.escaped:
    lodsb
    test al, al
    jnz .ordinary
.bad:
    stc
    ret

; Mark the inclusive byte range DL..DH in the class bitmap at DI.
rx_set_class_range:
    mov al, dl
    mov cl, al
    and cl, 7
    shr al, 3
    xor ah, ah
    mov bx, ax
    mov al, 1
    shl al, cl
    or [bx+di], al
    cmp dl, dh
    je .done
    inc dl
    jmp rx_set_class_range
.done:
    ret

; Temporarily terminate the name for same(). Restore the pattern before
; returning because counted repetition can compile the same atom again.
rx_named_class:
    add si, 2
    mov bx, si
.end_name:
    lodsb
    cmp al, ':'
    je .ending
    test al, al
    jnz .end_name
    jmp .bad
.ending:
    cmp byte [si], ']'
    jne .bad
    mov byte [si-1], 0
    push si
    push bp
    push di
    mov si, bx
    mov di, U(rx_class_names)
.find:
    call same
    pushf
    xor al, al
    mov cx, 7                   ; Six name bytes and the terminator.
    repne scasb
    popf
    je .found
    mov al, 255
    mov cx, 9                   ; Four range pairs and the terminator.
    repne scasb
    cmp di, U(rx_class_names_end)
    jb .find
    pop di
    pop bp
    pop si
    mov byte [si-1], ':'
.bad:
    stc
    ret
.found:
    mov bp, di
    pop di
.range:
    mov dl, [ds:bp]
    cmp dl, 255
    je .complete
    mov dh, [ds:bp+1]
    add bp, 2
    call rx_set_class_range
    jmp .range
.complete:
    pop bp
    pop si
    mov byte [si-1], ':'
    inc si
    clc
    ret

; POSIX names followed by their C-locale inclusive ranges, in pairs.
rx_class_names:
    ascii_class_ranges
rx_class_names_end:

; Counted copies of a character class share its bitmap. The first
; sector of root scratch is free until the matcher opens the input.
rx_class_bitmap:
    push si
    mov bx, U(rx_classes)
.compare:
    cmp bx, [U(rx_free_class)]
    jae .append
    mov si, bx
    mov di, U(root_buffer_a)
    mov cx, 16
    repe cmpsw
    je .found
    add bx, 32
    jmp .compare
.append:
    cmp bx, U(rx_classes)+32*RX_CLASS_MAX
    jae .full
    mov si, U(root_buffer_a)
    mov di, bx
    mov cx, 16
    rep movsw
    add word [U(rx_free_class)], 32
.found:
    mov di, bx
    clc
    jmp short .done
.full:
    stc
.done:
    pop si
    ret

; Run epsilon closure fully before adding transitions for the next byte.
; A generation stamp deduplicates states, including empty-group cycles.
rx_match:
    mov [U(rx_first)], si
    mov [U(rx_pos)], si
    call grep_text_end
    mov [U(rx_last)], bx
    mov word [U(rx_queue)], U(rx_list_a)
    mov word [U(rx_other)], U(rx_list_b)
    mov word [U(rx_tail)], U(rx_list_a)
    call rx_advance_generation
.position:
    test byte [U(grep_boundaries)], GREP_WORD_BOUNDARY
    jz .seed
    mov bx, [U(rx_pos)]
    cmp bx, [U(rx_first)]
    je .seed
    mov al, [bx-1]
    call grep_word_byte
    jc .states
.seed:
    mov ax, [U(rx_entry)]
    call rx_add_state
.states:
    mov si, [U(rx_queue)]
.closure:
    cmp si, [U(rx_tail)]
    je .consume
    lodsw
    mov bx, ax
    mov al, [bx+RX_KIND]
    cmp al, RX_ACCEPT
    je .accept
    cmp al, RX_SPLIT
    je .split
    cmp al, RX_JUMP
    je .follow
    mov dx, [U(rx_pos)]
    cmp al, RX_BOL
    jne .end_anchor
    cmp dx, [U(rx_first)]
    je .follow
    jmp .closure
.end_anchor:
    cmp al, RX_EOL
    jne .closure
    cmp dx, [U(rx_last)]
    jne .closure
    jmp .follow
.split:
    mov ax, [bx+RX_ALT]
    call rx_add_state
.follow:
    mov ax, [bx+RX_NEXT]
    call rx_add_state
    jmp .closure
.consume:
    mov bx, [U(rx_pos)]
    cmp bx, [U(rx_last)]
    je .reject
    mov al, [bx]
    mov [U(rx_input)], al
    test byte [U(grep_flags)], GREP_INSENSITIVE
    jz .folded
    call grep_lower
.folded:
    mov [U(rx_folded)], al
    call rx_swap_queues
.transition:
    cmp si, [U(rx_scan_end)]
    je .advance
    lodsw
    mov bx, ax
    call rx_byte_match
    jne .transition
    mov ax, [bx+RX_NEXT]
    call rx_add_state
    jmp .transition
.advance:
    inc word [U(rx_pos)]
    test byte [U(grep_boundaries)], GREP_LINE_BOUNDARY
    jnz .states
    jmp .position
.accept:
    test byte [U(grep_boundaries)], GREP_LINE_BOUNDARY
    jz .word_end
    mov bx, [U(rx_pos)]
    cmp bx, [U(rx_last)]
    jne .closure
.word_end:
    test byte [U(grep_boundaries)], GREP_WORD_BOUNDARY
    jz .matched
    mov bx, [U(rx_pos)]
    cmp bx, [U(rx_last)]
    je .matched
    mov al, [bx]
    call grep_word_byte
    jc .closure
.matched:
    clc
    ret
.reject:
    stc
    ret

rx_swap_queues:
    mov si, [U(rx_queue)]
    mov ax, [U(rx_tail)]
    mov [U(rx_scan_end)], ax
    mov ax, [U(rx_other)]
    mov [U(rx_tail)], ax
    xchg ax, [U(rx_queue)]
    mov [U(rx_other)], ax
    jmp rx_advance_generation

; Report whether the current byte takes a transition from BX in ZF.
rx_byte_match:
    mov al, [bx+RX_KIND]
    cmp al, RX_ANY
    je .done
    cmp al, RX_CLASS
    je .class
    cmp al, RX_CHAR
    jne .done
    mov al, [U(rx_folded)]
    cmp al, [bx+RX_BYTE]
.done:
    ret
.class:
    call rx_match_class
    cmp al, 1
    ret

rx_add_state:
    push bx
    mov bx, ax
    mov dx, [U(rx_generation)]
    cmp [bx+RX_VISIT], dx
    je .done
    mov [bx+RX_VISIT], dx
    mov bx, [U(rx_tail)]
    mov [bx], ax
    add word [U(rx_tail)], 2
.done:
    pop bx
    ret

rx_advance_generation:
    inc word [U(rx_generation)]
    jnz .done
    mov bx, U(rx_nodes)
.clear:
    mov word [bx+RX_VISIT], 0
    add bx, RX_BYTES
    cmp bx, [U(rx_free)]
    jb .clear
    inc word [U(rx_generation)]
.done:
    ret

rx_match_class:
    push bx
    mov bx, [bx+RX_ALT]
    mov al, [U(rx_input)]
    call .bit
    test al, al
    jnz .result
    test byte [U(grep_flags)], GREP_INSENSITIVE
    jz .result
    mov al, [U(rx_input)]
    or al, 0x20
    cmp al, 'a'
    jb .no_letter
    cmp al, 'z'
    ja .no_letter
    mov al, [U(rx_input)]
    xor al, 0x20
    call .bit
    jmp .result
.no_letter:
    xor al, al
.result:
    pop bx
    xor al, [bx+RX_BYTE]
    ret
.bit:
    mov cl, al
    and cl, 7
    shr al, 3
    xlatb
    shr al, cl
    and al, 1
    ret

rx_entry dw 0
rx_free dw 0
rx_free_class dw 0
rx_first dw 0
rx_pos dw 0
rx_last dw 0
rx_queue dw 0
rx_other dw 0
rx_tail dw 0
rx_scan_end dw 0
rx_generation dw 0
rx_depth db 0
rx_group_limit db 0
rx_group_count db 0
rx_group_source times 9 dw 0
rx_inverse db 0
rx_input db 0
rx_folded db 0
rx_pattern times LINE_MAX+1 db 0

; The filter readers stream one sector at a time through root_buffer_a.
; Their regex tables use the rest of that scratch buffer.
rx_nodes equ root_buffer_a+512
rx_list_a equ rx_nodes+RX_MAX*RX_BYTES
rx_list_b equ rx_list_a+4*RX_MAX
rx_classes equ rx_list_b+4*RX_MAX
rx_workspace_end equ rx_classes+RX_CLASS_MAX*32

%include "regexp-span.inc"
