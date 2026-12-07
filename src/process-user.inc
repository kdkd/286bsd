cmd_w:
    xor bx, bx
    cmp byte [si], 0
    je .print
    mov di, U(w_no_header)
    call same
    jne .usage
    inc bx
.print:
    sys SYS_W
    ret
.usage:
    say w_usage
    mov ax, 1
    ret

cmd_users:
    sys SYS_USERS
    ret

cmd_last:
    cmp byte [si], 0
    jne .usage
    sys SYS_LAST
    ret
.usage:
    say last_usage
    mov ax, 1
    ret

w_no_header db "-h",0
last_usage db "usage: last",13,10,0
w_usage db "usage: w [-h]",13,10,0
cmd_vmstat:
    cmp byte [si], 0
    jne .usage
    sys SYS_VMSTAT
    ret
.usage:
    say vmstat_usage
    mov ax, 1
    ret

vmstat_usage db "usage: vmstat",13,10,0

cmd_meminfo:
    xor bx, bx
    sys SYS_MEMINFO
    ret

cmd_whoami:
    call identity
    call print
    say newline
    jmp ok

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

uid_label db "uid=",0
gid_label db ") gid=",0
gid_open db "(",0
