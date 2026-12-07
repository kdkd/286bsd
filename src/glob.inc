; Compare the whole string in SI with the * and ? pattern in DI.
shell_glob_match:
    xor bx, bx
.next:
    mov al, [di]
    cmp al, '*'
    jne .check
    inc di
    mov bx, di
    mov dx, si
    jmp .next
.check:
    cmp al, [si]
    jne .question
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
