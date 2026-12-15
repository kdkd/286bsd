%define cmd_uname overlay_uname
%define cmd_sysctl overlay_sysctl
%define cmd_find overlay_find
%define cmd_stty overlay_stty
%define cmd_swapctl overlay_swapctl
%define cmd_hostname overlay_hostname
%include "cpp-output.inc"
%include "completion.inc"

%include "script-option-table.inc"
script_option_table script_report_table

; SI holds the report format and active flags.
overlay_script_opts:
    mov dx, si
    push bp
    mov bp, U(script_report_table)
.next:
    cmp word [ds:bp], 0
    je .done
    push dx
    cmp dh, '+'
    jne .name
    mov si, U(script_option_disable)
    test dl, [ds:bp+2]
    jz .prefix
    mov si, U(script_option_enable)
.prefix:
    call print
.name:
    mov si, [ds:bp]
    call print
    pop dx
    push dx
    mov si, U(newline)
    cmp dh, '+'
    je .suffix
    mov si, U(script_option_off)
    test dl, [ds:bp+2]
    jz .suffix
    mov si, U(script_option_on)
.suffix:
    call print
    pop dx
    add bp, 4
    jmp .next
.done:
    pop bp
    jmp ok

script_option_on db " on",13,10,0
script_option_off db " off",13,10,0
script_option_enable db "set -o ",0
script_option_disable db "set +o ",0

overlay_make_usage:
    say make_usage
    mov ax, 1
    ret

make_usage db "usage: make [-einqs] [-C DIR] [-D NAME] [-f FILE] [-V VAR | -v VAR] "
           db "[-I DIR] [-m DIR] [NAME=VALUE ...] [TARGET ...]",13,10,0

overlay_substitute_report:
    say substitution_error
    mov ax, 2
    ret

substitution_error db "sh: invalid command substitution or long output",13,10,0

overlay_script_conditional_error:
    mov byte [U(script_stop)], 1
    say script_conditional_msg
    mov ax, 2
    ret

script_conditional_msg db "sh: invalid or incomplete if block, case or for",13,10,0

overlay_native_arguments_error:
    say exec_usage
    mov ax, 1
    ret

exec_usage db "sh: malformed or oversized native arguments",13,10,0

overlay_worker_error:
    say worker_msg
    mov ax, 1
    ret

worker_msg db "sh: no such job or no free process slot",13,10,0

overlay_console_logout_error:
    say console_msg
    mov ax, 1
    ret

console_msg db "console login is always available",13,10,0

%include "md5.inc"
%include "uname.inc"
%include "sysctl-user.inc"
%include "meminfo-user.inc"
%include "find.inc"
%ifndef CF_NATIVE_SOCKETS
%include "chmod.inc"
%endif
%include "stty.inc"
%include "wait-user.inc"
%define cmd_sleep overlay_sleep
%include "sleep-user.inc"
sleep_data
%undef cmd_sleep
%include "subshell-state.inc"
%include "eval.inc"
%include "redirect-open.inc"
%include "shell-fd.inc"
%define cmd_kill overlay_kill
%include "kill-user.inc"
%undef cmd_kill
%define cmd_srcmount overlay_srcmount
srcmount_code
%undef cmd_srcmount
%include "set-variables.inc"
%include "shell-var-bank.inc"
%define cmd_mount_msdos overlay_mount_msdos
%include "fat-mount.inc"
%undef cmd_mount_msdos
overlay_mount:
    cmp byte [si], 0
    jne .option
    mov bx, 4
    sys SYS_DISKCTL
    ret
.option:
    mov di, U(mount_all_option)
    call same
    jne .usage
    mov dx, U(mount_local_table)
    call .open
    jns .script
    mov dx, U(mount_system_table)
    call .open
    js file_error
.script:
    push ax
    mov si, U(mount_table_script)
    mov di, U(path_buf)
    call copy_string
    mov si, U(path_buf)
    pop bx
    mov al, bl
    add al, '0'
    mov [di-3], al             ; Replace the digit before the quote and NUL.
    jmp mount_run_script
.open:
    mov bx, VFS_FD_AUTO
    xor cx, cx
    sys SYS_FD_OPEN
    test ax, ax
    ret
.usage:
    say mount_usage
    mov ax, 1
    ret

mount_all_option db "-a",0
mount_local_table db "/root/fstab",0
mount_system_table db "/etc/fstab",0
mount_table_script db "-c 'sh /etc/rc.mount 0'",0
mount_usage db "usage: mount [-a]",13,10,0
%define cmd_basename overlay_basename
%define cmd_dirname overlay_dirname
%include "pathname-tools.inc"
%undef cmd_basename
%undef cmd_dirname
%define cmd_pwd overlay_pwd
%define cmd_cd overlay_cd
%define cd_path overlay_cd_path
cwd_command_code
%undef cmd_pwd
%undef cmd_cd
%undef cd_path
swapctl_user_code
%define cmd_top overlay_top
%include "top-user.inc"
%undef cmd_top
uname_data
%undef cmd_uname
%undef cmd_sysctl
%undef cmd_find
%undef cmd_stty
%undef cmd_swapctl
%undef cmd_hostname
net_client_overlay
%include "netstat-user.inc"
%define shutdown_failure overlay_shutdown_failure
%include "shutdown-error.inc"
%undef shutdown_failure
%ifdef CF_NATIVE_SOCKETS
%include "traceroute.inc"
%include "inetd-user.inc"
%endif

overlay_shell_line_too_long:
    say shell_line_limit_message
    mov ax, 2
    ret

shell_line_limit_message db "sh: command exceeds 159 bytes",13,10,0

overlay_native_exec_denied:
    say native_exec_denied_text
    mov ax, 126
    ret

native_exec_denied_text db "sh: permission denied",13,10,0
overlay_getopts_usage:
    mov dx, U(getopts_usage)
    mov cx, getopts_usage_end-getopts_usage
    call write_stderr_span
    mov ax, 2
    ret
getopts_usage db "usage: getopts OPTSTRING NAME [ARG ...]",13,10
getopts_usage_end:
