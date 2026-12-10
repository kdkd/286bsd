%include "shell-vars.inc"
%include "shell-glob.inc"
%include "redirect-expand.inc"
%include "substitute-parse.inc"
%include "group-parse.inc"
%include "shell-export.inc"
%include "script-control.inc"
%include "script-case.inc"
%include "script-for.inc"
%include "script-here-parse.inc"
%include "script-args.inc"
%include "getopts.inc"
%include "read.inc"
%define cmd_env overlay_env
%include "env.inc"
%undef cmd_env
%include "eval.inc"
make_options_code
%include "completion.inc"
%define cmd_mount_msdos overlay_mount_msdos
%include "fat-mount.inc"
%undef cmd_mount_msdos
%define cmd_kill overlay_kill
%include "kill-user.inc"
%undef cmd_kill
%define cmd_write overlay_write
%define cmd_append overlay_append
line_write_code
%undef cmd_write
%undef cmd_append
%define cmd_srcmount overlay_srcmount
srcmount_code
%undef cmd_srcmount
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
%define cmd_help overlay_help
help_code
%undef cmd_help

overlay_list_error:
    say list_error_text
    ret

list_error_text db "sh: missing command in a list or invalid shell group",13,10,0
