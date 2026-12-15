cmd_w:
    xor bx, bx
%ifdef CF_COMMAND_OVERLAYS
    xor cx, cx
.options:
    cmp byte [si], '-'
    jne .user
    inc si
    cmp byte [si], ' '
    jbe .usage
.option:
    lodsb
    cmp al, 'n'
    je .option
    cmp al, 'h'
    je .quiet
    cmp al, ' '
    ja .usage
    dec si
    call skip_spaces
    jmp .options
.quiet:
    mov bx, 1
    jmp .option
.user:
    cmp byte [si], 0
    je .print
    push bx
    call id_account
    pop bx
    jc .usage
    mov cx, di
    sub cx, U(account_table)
    shr cx, 3
    jnz .print
    inc cx                      ; The first two table entries both name root.
%else
    cmp byte [si], 0
    je .print
    mov di, U(w_no_header)
    call same
    jne .usage
    inc bx
%endif
.print:
%ifdef CF_COMMAND_OVERLAYS
    test bx, bx
    jnz .rows
    call uptime_header
.rows:
%endif
    sys SYS_W
    ret
.usage:
    say w_usage
    mov ax, 1
    ret

cmd_users:
    sys SYS_USERS
    ret

%ifndef CF_COMMAND_OVERLAYS
cmd_last:
    cmp byte [si], 0
    jne .usage
    sys SYS_LAST
    ret
.usage:
    say last_usage
    mov ax, 1
    ret

last_usage db "usage: last",13,10,0
%endif
%ifdef CF_COMMAND_OVERLAYS
w_usage db "usage: w [-hn] [USER]",13,10,0
%else
w_no_header db "-h",0
w_usage db "usage: w [-h]",13,10,0
%endif
cmd_vmstat:
%ifdef CF_COMMAND_OVERLAYS
    xor bx, bx
    cmp word [si], '-i'
    je .option
    cmp word [si], '-s'
    jne .empty
    inc bx
.option:
    add si, 2
    call skip_spaces
    inc bx
.empty:
    test bx, bx
    jnz .plain
    cmp byte [si], 0
    jne vmstat_activity
.plain:
%endif
    cmp byte [si], 0
    jne vmstat_bad_option
    sys SYS_VMSTAT
    ret
vmstat_bad_option:
    say vmstat_usage
    mov ax, 1
    ret

%ifdef CF_COMMAND_OVERLAYS
vmstat_usage db "usage: vmstat [-i | -s]",13,10
             db "       vmstat [-w seconds] [-c count] [seconds [count]]",13,10,0
%include "vmstat-activity.inc"
%else
vmstat_usage db "usage: vmstat",13,10,0
%endif

%ifndef CF_COMMAND_OVERLAYS
cmd_meminfo:
    xor bx, bx
    sys SYS_MEMINFO
    ret
%endif

cmd_whoami:
    call identity
    call print
    say newline
    jmp ok

%ifdef CF_COMMAND_OVERLAYS
ID_NAME equ 0x100
ID_REAL equ 0x200
ID_USER equ 4
ID_GROUP equ 6
ID_GROUPS equ 8

cmd_groups:
    mov bp, ID_GROUPS|ID_NAME
    jmp overlay_id.select

cmd_id:
    xor bp, bp
.option:
    cmp byte [si], '-'
    jne .select
    inc si
    cmp byte [si], ' '
    jbe .usage
    cmp byte [si], '-'
    jne .flag
    inc si
    cmp byte [si], ' '
    ja .usage
    call skip_spaces
    jmp .select
.flag:
    lodsb
    cmp al, ' '
    jbe .break
    cmp al, 'n'
    je .name_flag
    cmp al, 'r'
    je .real_flag
    mov dx, ID_USER
    cmp al, 'u'
    je .format
    mov dx, ID_GROUP
    cmp al, 'g'
    je .format
    mov dx, ID_GROUPS
    cmp al, 'G'
    jne .usage
.format:
    test bp, 0xff
    jnz .usage
    or bp, dx
    jmp .flag
.name_flag:
    or bp, ID_NAME
    jmp .flag
.real_flag:
    or bp, ID_REAL
    jmp .flag
.break:
    dec si
    call skip_spaces
    jmp .option
.select:
    mov bx, bp
    xor bh, bh
    test bx, bx
    jnz .specific
    test bp, bp
    jnz .usage
    call id_account
    jc .unknown
    say uid_label
    mov ax, [di+4]
    call print_number
    say gid_open
    mov si, [di]
    call print
    say gid_label
    call id_print_group
    say groups_label
    call id_print_group
    jmp .done
.specific:
    cmp bx, byte ID_GROUPS
    jne .account
    test bp, ID_REAL
    jnz .usage
.account:
    call id_account
    jc .unknown
    mov bx, bp
    xor bh, bh
    cmp bx, byte ID_USER
    je .numeric
    mov bx, ID_GROUP
.numeric:
    test bp, ID_NAME
    jnz .name
    mov ax, [bx+di]
    call print_number
    jmp .done
.name:
    mov si, [di]
    cmp bx, byte ID_USER
    je .show
    call id_group_name
.show:
    call print
.done:
    say newline
    jmp ok
.usage:
    say id_usage
    mov ax, 1
    ret
.unknown:
    say id_unknown
    mov ax, 1
    ret

; The fixed account table is shared with the kernel's session identity.
id_account:
    cmp byte [si], 0
    jne .operand
    call identity
    clc
    ret
.operand:
    call shell_path_word
    jc .missing
    cmp byte [si], 0
    jne .missing
    mov si, dx
    mov di, U(account_table)
.name:
    push di
    mov di, [di]
    call same
    pop di
    je .found
    add di, 8
    cmp di, U(account_table_end)
    jb .name
    call asm_number
    jc .missing
    cmp byte [si], 0
    jne .missing
    mov di, U(account_table)
.uid:
    cmp ax, [di+4]
    je .found
    add di, 8
    cmp di, U(account_table_end)
    jb .uid
.missing:
    stc
    ret
.found:
    clc
    ret

id_group_name:
    mov si, [di]
    cmp word [di+6], 0
    jne .done
    mov si, U(id_wheel)
.done:
    ret

id_print_group:
    mov ax, [di+6]
    call print_number
    say gid_open
    call id_group_name
    call print
    mov al, ')'
    jmp print_char

id_wheel db "wheel",0
id_usage db "usage: id [-G[n] | -g[nr] | -u[nr]] [USER]",13,10,0
id_unknown db "id: unknown user",13,10,0
groups_label db " groups=",0
%else
cmd_id:
    say uid_label
    call identity
    mov ax, [di+4]
    call print_number
    mov al, '('
    call print_char
    mov si, [di]
    call print
    say gid_label
    mov ax, [di+6]
    call print_number
    say gid_open
    mov si, [di]
    call print
    mov al, ')'
    call print_char
    say newline
    jmp ok
%endif

uid_label db "uid=",0
gid_label db ") gid=",0
gid_open db "(",0
