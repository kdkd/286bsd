; Keep the joined line separate from its escaped pattern in cc_source.
%define CASE_JOIN_MAX (SCRIPT_JOIN_SCRATCH_OFFSET/2-1)
case_joined equ cc_source+SCRIPT_JOIN_SCRATCH_OFFSET
long_assignment_text equ case_joined+CASE_JOIN_MAX+1
%include "shell-vars.inc"
%include "shell-glob.inc"
%include "redirect-expand.inc"
%include "substitute-parse.inc"
%include "substitute-words.inc"
%include "group-parse.inc"
%define parse_operators overlay_parse_operators
%include "pipeline-parse.inc"
%undef parse_operators
%include "shell-export.inc"
%include "script-control.inc"
%include "script-case.inc"
%include "script-for.inc"
%include "script-here-parse.inc"
%include "script-args.inc"
%include "script-trap.inc"
%include "getopts.inc"
%include "read.inc"
%define cmd_env overlay_env
%include "env.inc"
%undef cmd_env

overlay_list_error:
    say list_error_text
    ret

list_error_text db "sh: missing command in a list or invalid shell group",13,10,0
