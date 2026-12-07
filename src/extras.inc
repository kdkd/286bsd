%ifndef CF_COMMAND_OVERLAYS
%include "df-user.inc"
%endif

cmd_mount:
%ifdef CF_ROOT
    mov bx, 4
    sys SYS_DISKCTL
    ret
%else
    say mount_table
    jmp ok
%endif

%ifndef CF_COMMAND_OVERLAYS
%include "which.inc"
%endif

cmd_sleep:
    mov byte [U(sleep_bg)], 0
    call split_argument
    jc .seconds
    push si
    mov si, bx
    call skip_spaces
    mov di, U(flag_background)
    call same
    pop si
    jne .usage
    cmp word [U(pipe_stage)], 0
    jne pipeline_syntax
    cmp word [U(redirect_path)], 0
    jne pipeline_syntax
    mov byte [U(sleep_bg)], 1
.seconds:
    call decimal_argument
    jc .usage
    cmp ax, 300
    ja .usage
    mov bx, ax
    sys SYS_SLEEP_SPAWN
    cmp ax, -1
    je worker_error
    mov bx, ax
    cmp byte [U(sleep_bg)], 0
    jne announce_job
    jmp foreground
.usage:
    say sleep_usage
    mov ax, 1
    ret

%ifndef CF_COMMAND_OVERLAYS
df_data
%endif
%ifndef CF_ROOT
mount_table db "rootfs on / (embedded, read-only)",13,10
            db "ramfs on /tmp (shared)",13,10
            db "ramfs on session home (private)",13,10,0
%endif
sleep_usage db "usage: sleep SECONDS [ & ] (0-300 seconds)",13,10,0
sleep_bg db 0
