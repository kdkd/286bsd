overlay_meminfo:
    cmp byte [si], 0
    je .detail
    cmp word [si], '-s'
    jne .usage
    add si, 2
    call skip_spaces
    cmp byte [si], 0
    jne .usage
    call identity
    call print
    mov al, '@'
    call print_char
    call read_hostname
    say hostname
    say sysinfo_os
    say system_name
    call print_space
    say uname_release
    say sysinfo_host
    call sysctl_print_model
    mov bx, 2
    sys SYS_MEMINFO
    test ax, ax
    jz .memory
    push ax
    say sysinfo_clock
    pop ax
    call print_number
    say sysinfo_mhz
.memory:
    say sysinfo_memory
    mov bx, 1
    sys SYS_MEMINFO
    call print_number
    say sysinfo_storage
    mov bx, DISKCTL_ROOT_BLOCKS
    sys SYS_DISKCTL
    cmp ax, -1
    je .memory_root
    say sysinfo_cfroot
    jmp .dos
.memory_root:
    say sysinfo_memory_root
.dos:
    mov bx, DISKCTL_FAT_GEOMETRY
    sys SYS_DISKCTL
    cmp ax, -1
    je .terminal
    say sysinfo_msdos
.terminal:
    say sysinfo_terminal
    jmp print_session_tty
.detail:
    xor bx, bx
    sys SYS_MEMINFO
    ret
.usage:
    say sysinfo_usage
    mov ax, 1
    ret

sysinfo_os          db 13,10,"OS:       ",0
sysinfo_host        db 13,10,"Host:     ",0
sysinfo_clock       db ", ",0
sysinfo_mhz         db " MHz",0
sysinfo_memory      db 13,10,"Memory:   ",0
sysinfo_storage     db " KiB",13,10,"Storage:  ",0
sysinfo_cfroot      db "cfroot at /",0
sysinfo_memory_root db "in-memory root at /",0
sysinfo_msdos       db ", msdosfs at /mnt/dos",0
sysinfo_terminal    db 13,10,"Shell:    /bin/sh",13,10,"Terminal: ",0
sysinfo_usage       db "usage: meminfo [-s]",13,10,0
