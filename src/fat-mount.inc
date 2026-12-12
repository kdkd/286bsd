cmd_mount_msdos:
    cmp byte [si], 0
    jne .failed
    sys SYS_FAT_MOUNT
    test ax, ax
    jnz .failed
    say fat_mount_ok
    jmp ok
.failed:
    say fat_mount_error
    mov ax, 1
    ret

fat_mount_ok db "Mounted primary FAT16 partition on /mnt/dos (read-only)",13,10,0
fat_mount_error db "mount_msdos: requires the CF build, console and one primary FAT16 partition",13,10,0
