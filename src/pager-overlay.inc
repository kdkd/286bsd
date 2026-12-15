%define cmd_spin overlay_spin
spin_command_code
%undef cmd_spin
%define cmd_df overlay_df
%include "df-user.inc"
df_data
%undef cmd_df
%define cmd_date overlay_date
%include "date.inc"
%undef cmd_date
%include "pager.inc"
pager_data
%include "shell-test.inc"
%include "ps-user.inc"
%include "history-command.inc"
%include "script-pipe-case.inc"
%include "script-stream-brace.inc"
; DX:AX holds the unsigned value and CX the minimum field width.
pager_dword_field:
    push bp
    mov bp, cx
    jmp print_dword_width

%define cmd_ls overlay_ls
%include "ls.inc"
%undef cmd_ls
%define cmd_w overlay_w
%define cmd_users overlay_users
%define cmd_vmstat overlay_vmstat
%define cmd_id overlay_id
%define cmd_groups overlay_groups
%define cmd_whoami overlay_whoami
%include "process-user.inc"
%undef cmd_w
%undef cmd_users
%undef cmd_vmstat
%undef cmd_id
%undef cmd_groups
%undef cmd_whoami

%include "uptime-user.inc"
%define cmd_top overlay_top
%include "top-user.inc"
%undef cmd_top
