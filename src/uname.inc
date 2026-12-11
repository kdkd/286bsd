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
%ifdef CF_COMMAND_OVERLAYS
    test dl, 2
    jz .hostname_ready
    push dx
    call read_hostname
    pop dx
.hostname_ready:
%endif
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
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [si], 0
    je .get
    cmp word [si], '-s'
    je .short
    call shell_path_word
    jc .usage
    jnz .usage
    mov si, dx
    cmp byte [si], '-'
    je .usage
    cmp byte [si], '.'
    je .usage
    mov di, dx
    xor al, al
    mov cx, -1
    repne scasb
    not cx
    dec cx
    mov bx, 1
    sys SYS_HOSTNAME
    test ax, ax
    jns ok
    say hostname_error
    mov ax, 1
    ret
.short:
    add si, 2
    call skip_spaces
    cmp byte [si], 0
    jne .usage
    call read_hostname
    mov di, U(hostname)
    mov al, '.'
    mov cx, HOSTNAME_BYTES
    repne scasb
    jne .output
    mov byte [di-1], 0
    jmp .output
.usage:
    say hostname_usage
    mov ax, 1
    ret
.get:
    call read_hostname
.output:
%endif
    say hostname
    say newline
    jmp ok

%ifdef CF_COMMAND_OVERLAYS
read_hostname:
    mov dx, U(hostname)
    xor bx, bx
    sys SYS_HOSTNAME
    cmp byte [U(hostname)], 0
    jne .done
    push si
    push di
    mov si, U(default_hostname)
    mov di, U(hostname)
    call copy_string
    pop di
    pop si
.done:
    ret
default_hostname db BSD_DEFAULT_HOSTNAME,0
hostname_usage db "usage: hostname [-s | name]",13,10,0
hostname_error db "hostname: invalid name or caller is outside the root console",13,10,0
%endif

%macro uname_data 0
uname_release db BSD_RELEASE,0
uname_version db BSD_SYSNAME," ",BSD_RELEASE,BSD_VERSION_SUFFIX,0
machine db BSD_MACHINE,0
system_name db BSD_SYSNAME,0
%ifdef CF_COMMAND_OVERLAYS
hostname times HOSTNAME_BYTES db 0
%else
hostname db BSD_DEFAULT_HOSTNAME,0
%endif
uname_flags db "snrvmi",0
uname_values dw U(system_name),U(hostname),U(uname_release),U(uname_version),U(machine),U(uname_ident)
uname_ident db "GENERIC",0
uname_usage db "usage: uname [-aimnoprsv]",13,10,0
%endmacro
