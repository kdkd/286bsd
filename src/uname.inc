cmd_uname:
    xor dx, dx
.argument:
    call skip_spaces
    cmp byte [si], 0
    je .display
    cmp byte [si], '-'
    jne .usage
    inc si
    cmp byte [si], ' '
    jbe .usage
.flag:
    lodsb
    test al, al
    jz .display
    cmp al, ' '
    je .argument
    cmp al, 'a'
    jne .processor
    or dx, 31
    jmp .flag
.processor:
    cmp al, 'p'
    jne .operating_system
    mov al, 'm'
    jmp .lookup
.operating_system:
    cmp al, 'o'
    jne .lookup
    mov al, 's'
.lookup:
    mov di, U(uname_flags)
    mov bx, 1
.option:
    cmp byte [di], 0
    je .usage
    scasb
    je .enable
    shl bx, 1
    jmp .option
.enable:
    or dx, bx
    jmp .flag
.display:
    test dx, dx
    jnz .fields
    inc dx
.fields:
    xor bp, bp
    mov di, U(uname_values)
.field:
    shr dx, 1
    jnc .next
    push dx
    test bp, bp
    jz .value
    call print_space
.value:
    mov si, [di]
    call print
    mov bp, 1
    pop dx
.next:
    add di, 2
    test dx, dx
    jnz .field
    say newline
    jmp ok
.usage:
    say uname_usage
    mov ax, 1
    ret

cmd_hostname:
    say hostname
    say newline
    jmp ok

%macro uname_data 0
uname_release db BSD_RELEASE,0
uname_version db "286BSD ",BSD_RELEASE," #0: AT GENERIC",0
machine db BSD_MACHINE,0
system_name db "286BSD",0
hostname db "at286",0
uname_flags db "snrvmi",0
uname_values dw U(system_name),U(hostname),U(uname_release),U(uname_version),U(machine),U(uname_ident)
uname_ident db "GENERIC",0
uname_usage db "usage: uname [-aimnoprsv]",13,10,0
%endmacro
