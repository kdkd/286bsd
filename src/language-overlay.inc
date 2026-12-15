; Keep the joined line separate from its escaped pattern in cc_source.
%define CASE_JOIN_MAX (SCRIPT_JOIN_SCRATCH_OFFSET/2-1)
case_joined equ cc_source+SCRIPT_JOIN_SCRATCH_OFFSET
; Keep a joined assignment above its expanded copy. A here document
; can expand into both areas while the joined line is idle.
%assign ASSIGNMENT_BYTES 1920
%assign ASSIGNMENT_RAW_BYTES 2752
shell_long_text equ cc_source
script_brace_text equ case_joined+ASSIGNMENT_BYTES
%include "script-errors.inc"
%define script_conditional_error language_conditional_error
script_conditional_failure language_conditional_error
%include "script-store-args.inc"
%include "shell-vars.inc"
overlay_function_store:
    ; A successful overlay load returns zero in AX.
    mov [U(var_export)], al
    push cx
    call shell_store_var.with_value
    pop bx
    mov [bx], ax
    jmp script_check_failure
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
%include "script-trap.inc"
%include "getopts.inc"
%include "read.inc"
%define cmd_env overlay_env
%include "env.inc"
%undef cmd_env
%undef script_conditional_error
