%ifndef CF_COMMAND_OVERLAYS
%include "df-user.inc"
%endif

%ifndef CF_COMMAND_OVERLAYS
cmd_mount:
%ifdef CF_ROOT
    mov bx, 4
    sys SYS_DISKCTL
    ret
%else
    say mount_table
    jmp ok
%endif
%endif

%ifndef CF_COMMAND_OVERLAYS
%include "which.inc"
%endif

%ifndef CF_COMMAND_OVERLAYS
%include "sleep-user.inc"
%endif

%ifndef CF_COMMAND_OVERLAYS
df_data
%endif
%ifndef CF_ROOT
mount_table db "rootfs on / (embedded, read-only)",13,10
            db "ramfs on /tmp (shared)",13,10
            db "ramfs on session home (private)",13,10,0
%endif
%ifndef CF_COMMAND_OVERLAYS
sleep_data
%endif
