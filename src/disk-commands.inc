%macro disk_sync_code 0
cmd_sync:
    xor ax, ax
    call commit_files
    test ax, ax
    jnz diskctl_result.done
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
    jne .check_partitions
    mov bx, DISKCTL_ATA_STATS
    jmp .run
.check_partitions:
    mov di, U(disk_partitions_arg)
    call same
    jne .check_vga
    ; The dispatcher consumes this call's return address. The formatter
    ; begins the files overlay and returns directly to the resident shell.
    call overlay_files_dispatch
    dw U(shell_overlay_base)
.check_vga:
    mov bx, DISKCTL_VGA_ON
    mov di, U(disk_vga_on_arg)
    call same
    je .vga
    mov bx, DISKCTL_VGA_OFF
    mov di, U(disk_vga_off_arg)
    call same
    je .vga
    mov bx, DISKCTL_VGA_256
    mov di, U(disk_vga_256_arg)
    call same
    jne .check_ram
.vga:
    sys SYS_DISKCTL
    test ax, ax
    jz .done
    say disk_vga_error
    mov ax, 1
.done:
    ret
.check_ram:
    mov bx, DISKCTL_RAM_ON
    mov di, U(disk_ram_on_arg)
    call same
    je .run
    mov bx, DISKCTL_RAM_OFF
    mov di, U(disk_ram_off_arg)
    call same
    je .run
    jmp .usage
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
disk_partitions_arg db "partitions",0
disk_vga_on_arg db "vga on",0
disk_vga_off_arg db "vga off",0
disk_vga_256_arg db "vga 256",0
disk_vga_error db "diskctl: VGA cache unavailable from this session",13,10,0
disk_ram_on_arg db "ram on",0
disk_ram_off_arg db "ram off",0
disk_usage db "usage: diskctl [mount | off | cache | io | partitions]",13,10
           db "               [vga on | vga off | vga 256 | ram on | ram off]",13,10,0
%else
disk_usage db "usage: diskctl [mount | off]",13,10,0
%endif
%endmacro
