%include "ascii-classes.inc"

; Compare the whole string in SI with the pattern in DI. Each overlay
; gets its own copy so matching does not need a resident helper.
; A nonzero third argument lets callers request ASCII folding through CL.
%macro shell_glob 3
%1:
    xor bx, bx
.next:
    mov al, [di]
    cmp al, '*'
    jne .other
    inc di
    mov bx, di
    mov dx, si
    jmp .next
.other:
%if %3
    mov ch, [si]
    test cl, cl
    jz .case_ready
    mov ah, ch
    or ah, 0x20
    sub ah, 'a'
    cmp ah, 'z'-'a'
    ja .case_ready
    xor ch, 0x20
.case_ready:
%endif
%if %2
    cmp al, 92
    jne .class_check
    cmp byte [di+1], 0
    je .class_check
    inc di
    mov al, [di]
    cmp al, [si]
%if %3
    je .escaped_match
    cmp al, ch
%endif
    jne .backtrack
.escaped_match:
    jmp .advance
.class_check:
%endif
%ifdef CF_COMMAND_OVERLAYS
    cmp al, '['
    jne .check
    cmp byte [si], 0
    je .backtrack
    call .class
    jc .check
    jz .backtrack
    jmp .advance
%endif
.check:
    cmp al, [si]
%if %3
    je .equal
    cmp al, ch
%endif
    jne .question
.equal:
    test al, al
    jz .match
    jmp .advance
.question:
    cmp al, '?'
    jne .backtrack
    cmp byte [si], 0
    je .backtrack
.advance:
    inc si
    inc di
    jmp .next
.backtrack:
    test bx, bx
    jz .missing
    mov si, dx
    cmp byte [si], 0
    je .missing
    inc si
    mov dx, si
    mov di, bx
    jmp .next
.match:
    clc
    ret
.missing:
    stc
    ret

%ifdef CF_COMMAND_OVERLAYS
; DI starts on '[' and ends on ']'. ZF means the byte failed to match.
; An unclosed set leaves DI unchanged and sets carry to use literal '['.
.class:
    push bx
    push dx
    push di
    mov al, [si]
    xor ah, ah
    xor bx, bx
    inc di
    cmp byte [di], '!'
    jne .first
    inc bl
    inc di
.first:
    cmp byte [di], ']'
    jne .member
    cmp al, ']'
    jne .literal_close
    inc ah
.literal_close:
    inc di
.member:
    cmp word [di], '[:'
    je .named
    mov dl, [di]
    test dl, dl
    jz .unclosed
    cmp dl, ']'
    je .closed
    inc di
%if %2
    cmp dl, 92
    jne .range
    mov dl, [di]
    test dl, dl
    jz .unclosed
    inc di
.range:
%endif
    cmp byte [di], '-'
    jne .literal
    mov dh, [di+1]
    test dh, dh
    jz .literal
    cmp dh, ']'
    je .literal
%if %2
    cmp dh, 92
    jne .range_end
    mov dh, [di+2]
    test dh, dh
    jz .unclosed
    inc di
.range_end:
%endif
    add di, 2
    cmp al, dl
%if %3
    jb .alternate_range
    cmp al, dh
    jbe .hit
.alternate_range:
    cmp ch, dl
    jb .member
    cmp ch, dh
%else
    jb .member
    cmp al, dh
%endif
    ja .member
    jmp .hit
.literal:
    cmp al, dl
%if %3
    je .hit
    cmp ch, dl
%endif
    jne .member
.hit:
    mov ah, 1
    jmp .member
.named:
    call .named_class
    jc .unclosed
    jmp .member
.closed:
    add sp, 2
    xor ah, bl
    pop dx
    pop bx
    ret
.unclosed:
    pop di
    pop dx
    pop bx
    mov al, '['
    stc
    ret

; DI is on '[:'. On success, advance past ':]' and keep any earlier hit.
.named_class:
    push bx
    push si
    mov dx, ax
    lea bx, [di+2]
    mov si, U(.class_names)
.find_name:
    cmp byte [si], 0
    je .bad_name
    mov di, bx
.compare_name:
    lodsb
    test al, al
    jz .end_name
    cmp al, [di]
    jne .skip_name
    inc di
    jmp .compare_name
.skip_name:
    lodsb
    test al, al
    jnz .skip_name
    jmp .skip_ranges
.end_name:
    cmp word [di], ':]'
    jne .skip_ranges
    add di, 2
.range_pair:
    lodsb
    cmp al, 255
    je .named_done
    cmp dl, al
%if %3
    jb .alternate_named_range
    cmp dl, [si]
    jbe .named_hit
.alternate_named_range:
    cmp ch, al
    jb .named_next
    cmp ch, [si]
    ja .named_next
.named_hit:
    mov dh, 1
.named_next:
    inc si
%else
    lodsb
    jb .range_pair
    cmp dl, al
    ja .range_pair
    mov dh, 1
%endif
    jmp .range_pair
.skip_ranges:
    lodsb
    cmp al, 255
    jne .skip_ranges
    jmp .find_name
.named_done:
    mov ax, dx
    pop si
    pop bx
    clc
    ret
.bad_name:
    pop si
    pop bx
    stc
    ret

.class_names:
    ascii_class_ranges
    db 0
%endif
%endmacro
