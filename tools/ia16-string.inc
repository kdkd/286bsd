; C-locale string functions for the GCC IA-16 startup object.
section .text.strnlen progbits alloc exec nowrite align=1
global strnlen
strnlen:
    push bp
    mov bp, sp
    push bx
    mov bx, [bp+4]
    mov cx, [bp+6]
    jcxz .done
.scan:
    cmp byte [bx], 0
    je .done
    inc bx
    loop .scan
.done:
    mov ax, bx
    sub ax, [bp+4]
    pop bx
    pop bp
    ret

section .text.memrchr progbits alloc exec nowrite align=1
global memrchr
memrchr:
    push bp
    mov bp, sp
    push bx
    mov cx, [bp+8]
    jcxz .missing
    mov bx, [bp+4]
    add bx, cx
    mov dl, [bp+6]
.scan:
    dec bx
    cmp [bx], dl
    je .found
    loop .scan
.missing:
    xor bx, bx
.found:
    mov ax, bx
    pop bx
    pop bp
    ret

section .text.memmem progbits alloc exec nowrite align=1
global memmem
memmem:
    push bp
    mov bp, sp
    push bx
    push si
    push di
    push es
    mov bx, [bp+4]
    mov cx, [bp+10]
    jcxz .found
    mov dx, [bp+6]
    sub dx, cx
    jb .missing
    inc dx                     ; Number of starting offsets to test.
    push ds
    pop es
    cld
.scan:
    mov si, bx
    mov di, [bp+8]
    mov cx, [bp+10]
    repe cmpsb
    je .found
    inc bx
    dec dx
    jnz .scan
.missing:
    xor bx, bx
.found:
    mov ax, bx
    pop es
    pop di
    pop si
    pop bx
    pop bp
    ret

section .text.strnstr progbits alloc exec nowrite align=1
global strnstr
strnstr:
    push bp
    mov bp, sp
    push word [bp+6]
    call strlen
    pop cx
    test ax, ax
    jz .empty                  ; An empty needle does not read the haystack.
    push ax                    ; Fourth argument to memmem.
    push word [bp+8]
    push word [bp+4]
    call strnlen
    add sp, 4
    push word [bp+6]
    push ax
    push word [bp+4]
    call memmem
    jmp short .done
.empty:
    mov ax, [bp+4]
.done:
    leave
    ret

section .text.strcasestr progbits alloc exec nowrite align=1
global strcasestr
strcasestr:
    push bp
    mov bp, sp
    push bx
    push si
    mov si, [bp+4]
    push word [bp+6]
    call strlen
    add sp, 2
    mov bx, ax
    test bx, bx
    jz .found
.search:
    cmp byte [si], 0
    je .missing
    push bx
    push word [bp+6]
    push si
    call strncasecmp
    add sp, 6
    test ax, ax
    jz .found
    inc si
    jmp .search
.found:
    mov ax, si
    jmp short .done
.missing:
    xor ax, ax
.done:
    pop si
    pop bx
    pop bp
    ret

section .text.strspan progbits alloc exec nowrite align=1
global strspn, strcspn
strspn:
    mov dl, 1                  ; Stop at the first byte outside the set.
    jmp short ia16_strspan
strcspn:
    xor dl, dl                 ; Stop at the first byte inside the set.
ia16_strspan:
    push bp
    mov bp, sp
    push bx
    push si
    push di
    mov si, [bp+4]
    mov bx, [bp+6]
.next:
    lodsb
    test al, al
    jz .done
    mov di, bx
.find:
    mov ah, [di]
    inc di
    test ah, ah
    jz .outside
    cmp al, ah
    jne .find
    test dl, dl
    jnz .next
    jmp short .done
.outside:
    test dl, dl
    jz .next
.done:
    lea ax, [si-1]
    sub ax, [bp+4]
    pop di
    pop si
    pop bx
    pop bp
    ret

section .text.strpbrk progbits alloc exec nowrite align=1
global strpbrk
strpbrk:
    push bp
    mov bp, sp
    push word [bp+6]
    push word [bp+4]
    call strcspn
    add ax, [bp+4]
    push bx
    mov bx, ax
    cmp byte [bx], 0
    pop bx
    jne .return
    xor ax, ax
.return:
    leave
    ret

section .text.strsep progbits alloc exec nowrite align=1
global strsep
strsep:
    push bp
    mov bp, sp
    push bx
    push si
    mov bx, [bp+4]
    mov ax, [bx]
    test ax, ax
    jz .return
    push word [bp+6]
    push ax
    call strcspn
    add sp, 4
    mov si, [bx]
    add si, ax
    xor dx, dx
    cmp byte [si], 0
    je .finish
    mov [si], dl
    lea dx, [si+1]
.finish:
    mov ax, [bx]
    mov [bx], dx
.return:
    pop si
    pop bx
    pop bp
    ret

section .text.strtok_r progbits alloc exec nowrite align=1
global strtok_r
strtok_r:
    push bp
    mov bp, sp
    push bx
    mov bx, [bp+8]
    mov ax, [bp+4]
    test ax, ax
    jnz .skip
    mov ax, [bx]
    test ax, ax
    jz .return
.skip:
    push word [bp+6]
    push ax
    call strspn
    pop dx                     ; Keep the delimiter argument for strsep.
    add ax, dx
    mov [bx], ax
    push bx
    call strsep
    add sp, 4
    mov dx, ax
    test ax, ax
    jz .return
    mov bx, dx
    cmp byte [bx], 0
    jne .return
    xor ax, ax
.return:
    pop bx
    pop bp
    ret

section .text.strtok progbits alloc exec nowrite align=1
global strtok
strtok:
    push bp
    mov bp, sp
    push word ia16_token_position
    push word [bp+6]
    push word [bp+4]
    call strtok_r
    leave
    ret

section .bss.ia16_token_position nobits alloc noexec write align=2
ia16_token_position resw 1

section .text.strlcpy progbits alloc exec nowrite align=1
global strlcpy
strlcpy:
    push bp
    mov bp, sp
    push si
    push di
    mov di, [bp+4]
    mov si, [bp+6]
    mov cx, [bp+8]
    jcxz .measure
    dec cx                     ; Reserve one byte for the terminator.
    jcxz .terminate
.copy:
    lodsb
    test al, al
    jz .copied
    mov [di], al
    inc di
    loop .copy
.terminate:
    mov byte [di], 0
.measure:
    lodsb
    test al, al
    jnz .measure
    jmp short .length
.copied:
    mov [di], al
.length:
    lea ax, [si-1]
    sub ax, [bp+6]
    pop di
    pop si
    pop bp
    ret

section .text.strlcat progbits alloc exec nowrite align=1
global strlcat
strlcat:
    push bp
    mov bp, sp
    push bx
    mov bx, [bp+4]
    mov cx, [bp+8]
    jcxz .append
.scan:
    cmp byte [bx], 0
    je .append
    inc bx
    loop .scan
.append:
    ; CX is zero if the destination had no terminator within its bound.
    push cx
    push word [bp+6]
    push bx
    call strlcpy
    add sp, 6
    sub bx, [bp+4]
    add ax, bx
    pop bx
    pop bp
    ret

section .text.strcasecmp progbits alloc exec nowrite align=1
global strcasecmp, strncasecmp
strcasecmp:
    push bp
    mov bp, sp
    mov cx, -1
    jmp short ia16_strcasecmp
strncasecmp:
    push bp
    mov bp, sp
    mov cx, [bp+8]
ia16_strcasecmp:
    push si
    push di
    mov si, [bp+4]
    mov di, [bp+6]
    xor ax, ax
    jcxz .done
.next:
    lodsb
    call .fold
    mov dl, al
    mov al, [di]
    inc di
    call .fold
    xor dh, dh
    sub dx, ax
    mov ax, dx
    jnz .done
    cmp byte [di-1], 0
    je .done
    loop .next
.done:
    pop di
    pop si
    pop bp
    ret
.fold:
    xor ah, ah
    cmp al, 'A'
    jb .literal
    cmp al, 'Z'
    ja .literal
    add al, 'a'-'A'
.literal:
    ret

section .text.bcopy progbits alloc exec nowrite align=1
global bcopy
bcopy:
    push bp
    mov bp, sp
    push word [bp+8]
    push word [bp+4]
    push word [bp+6]
    call memmove
    leave
    ret

section .text.bzero progbits alloc exec nowrite align=1
global bzero
bzero:
    push bp
    mov bp, sp
    push word [bp+6]
    push byte 0
    push word [bp+4]
    call memset
    leave
    ret

section .text.bcmp progbits alloc exec nowrite align=1
global bcmp
bcmp:
    jmp memcmp

section .text.index progbits alloc exec nowrite align=1
global index
index:
    jmp strchr

section .text.rindex progbits alloc exec nowrite align=1
global rindex
rindex:
    jmp strrchr
