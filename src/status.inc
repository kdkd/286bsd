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

%include "disk-commands.inc"
%include "storage-user.inc"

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
%ifdef CF_COMMAND_OVERLAYS
    jmp shutdown_failure
%else
%include "shutdown-error.inc"
%endif
