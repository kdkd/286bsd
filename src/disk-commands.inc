%macro disk_sync_code 0
cmd_sync:
    mov bx, 2
    sys SYS_DISKCTL
diskctl_result:
    test ax, ax
    jz .done
    say diskctl_error
    mov ax, 1
.done:
    ret

diskctl_error db "diskctl: check console privileges, disk label or snapshot",13,10,0
%endmacro

%macro diskctl_user_code 0
cmd_diskctl:
    xor bx, bx
    cmp byte [si], 0
    je .run
    mov di, U(disk_mount_arg)
    call same
    jne .off
    mov bx, 1
    jmp .run
.off:
    mov di, U(disk_off_arg)
    call same
%ifdef CF_COMMAND_OVERLAYS
    je .unmount
    mov di, U(disk_cache_arg)
    call same
    jne .check_io
    mov bx, 6
    jmp .run
.check_io:
    mov di, U(disk_io_arg)
    call same
    jne .usage
    mov bx, DISKCTL_ATA_STATS
    jmp .run
.unmount:
%else
    jne .usage
%endif
    mov bx, 3
.run:
    sys SYS_DISKCTL
    jmp diskctl_result
.usage:
    say disk_usage
    mov ax, 1
    ret

disk_mount_arg db "mount",0
disk_off_arg db "off",0
%ifdef CF_COMMAND_OVERLAYS
disk_cache_arg db "cache",0
disk_io_arg db "io",0
disk_usage db "usage: diskctl [mount | off | cache | io]",13,10,0
%else
disk_usage db "usage: diskctl [mount | off]",13,10,0
%endif
%endmacro
