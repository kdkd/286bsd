%ifndef CF_COMMAND_OVERLAYS
%include "date.inc"
%include "top-user.inc"
%endif

cmd_clear:
    sys SYS_CLEAR
    ret

%ifndef CF_COMMAND_OVERLAYS
%include "sysctl-user.inc"
%endif

%ifndef CF_COMMAND_OVERLAYS
%include "storage-user.inc"
%endif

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
%ifndef CF_COMMAND_OVERLAYS
disk_sync_code
%endif

cmd_reboot:
    xor bx, bx
    jmp shutdown_command
cmd_halt:
    mov bx, 1
shutdown_command:
    cmp byte [si], 0
    jne .error
    push bx
    xor ax, ax
    call commit_files
    pop bx
    test ax, ax
    jnz .error
    sys SYS_REBOOT
.error:
    say shutdown_error
    mov ax, 1
    ret

shutdown_error db "halt/reboot: check console, disk or keyboard",13,10,0
