; Complete a path with DS:SI input and ES:DI after the current canonical
; prefix. The prefix always starts with a slash. Return its address in SI.
%macro path_components 1
%%component:
    cmp byte [si], '/'
    jne %%start
    inc si
    jmp %%component
%%start:
    cmp byte [si], 0
    je %%done
    mov bx, si
    xor cx, cx
%%measure:
    mov al, [si]
    test al, al
    jz %%measured
    cmp al, '/'
    je %%measured
    inc si
    inc cx
    jmp %%measure
%%measured:
    cmp byte [bx], '.'
    jne %%add
    cmp cx, 1
    je %%component
    cmp cx, 2
    jne %%add
    cmp byte [bx+1], '.'
    jne %%add
    cmp di, %1+1
    jbe %%component
%%back:
    dec di
    cmp byte [es:di], '/'
    jne %%back
    cmp di, %1
    jne %%component
    inc di
    jmp %%component
%%add:
    mov dx, di
    add dx, cx
    cmp dx, %1+FILE_NAME-2
    ja %%long
    push si
    cmp di, %1+1
    je %%copy
    mov al, '/'
    stosb
%%copy:
    mov si, bx
    rep movsb
    pop si
    jmp %%component
%%done:
    mov byte [es:di], 0
    mov si, %1
    clc
    jmp %%return
%%long:
    stc
%%return:
%endmacro
