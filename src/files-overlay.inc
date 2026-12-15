; The diskctl tail dispatch enters at the beginning of the overlay.
%include "disk-partitions.inc"
%define cmd_file overlay_file
%define cmd_wc overlay_wc
%define cmd_tee overlay_tee
%define cmd_cp overlay_cp
%define cmd_mv overlay_mv
%include "file-type.inc"
%include "wc.inc"
%include "tee.inc"
%include "mkdir-user.inc"
%include "copy-files.inc"
%include "copy-tree.inc"
%include "ar-user.inc"
%define cmd_touch overlay_touch
%include "touch.inc"
%undef cmd_touch
%include "make-target.inc"
%define cmd_size overlay_size
%define cmd_nm overlay_nm
%define cmd_objdump overlay_objdump
%include "binary-tools.inc"
binary_tool_data
%undef cmd_size
%undef cmd_nm
%undef cmd_objdump
%define cmd_od overlay_od
%define dump_bytes overlay_dump_bytes
%include "od.inc"
%undef cmd_od
%undef dump_bytes
%undef cmd_file
%undef cmd_wc
%undef cmd_tee
%undef cmd_cp
%undef cmd_mv
%define cmd_which overlay_which
%include "which.inc"
%undef cmd_which
overlay_command_missing:
    mov si, U(command_missing_text)
    call print_stderr
    mov ax, 127
    ret

command_missing_text db "sh: command not found",13,10,0

%define cmd_logger overlay_logger
%define cmd_wall overlay_wall
%include "log-user.inc"
%undef cmd_logger
%undef cmd_wall
%include "dot.inc"
%include "shell-functions.inc"
%include "echo-overlay.inc"
%include "script-interpreter.inc"
%include "shell-var-init.inc"
%include "tail-follow.inc"
%include "ping-summary.inc"
%define cmd_run overlay_run
%include "run-volatile.inc"
%undef cmd_run
