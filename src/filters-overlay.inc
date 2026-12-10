%define cmd_rev overlay_rev
%define cmd_uniq overlay_uniq
%define cmd_sort overlay_sort
%define cmd_sed overlay_sed
%define cmd_tr overlay_tr
%define cmd_cut overlay_cut
%define cmd_head overlay_head
%define cmd_tail overlay_tail
%define cmd_grep overlay_grep
%define cmd_cmp overlay_cmp
%define cmd_strings overlay_strings
%define cmd_uuencode overlay_uuencode
%include "filters.inc"
%define parse_operators overlay_parse_operators
%include "pipeline-parse.inc"
%undef parse_operators
overlay_pipeline_syntax_message:
    say pipeline_usage
    ret
pipeline_usage db "sh: up to eight pipeline commands. Separate file redirects from preceding words.",13,10,0

overlay_group_capture_error:
    mov dx, U(group_capture_usage)
    mov cx, group_capture_usage_end-group_capture_usage
    call write_stderr_span
    mov ax, 2
    ret

group_capture_usage db "sh: use simple commands in the first pipeline group",13,10
group_capture_usage_end:
overlay_disk_input_error:
    say disk_input_message
    mov ax, 1
    ret
disk_input_message db "sh: input needs a stream reader",13,10,0

overlay_pipeline_full:
    say pipeline_full
    mov ax, 1
    ret
pipeline_full db "sh: pipe or output file full",13,10,0
%include "cat-format.inc"
%include "line-tools.inc"
%include "manual.inc"
manual_data
%include "tail-follow.inc"
%include "grep.inc"
%include "regex.inc"
%include "cmp.inc"
%include "strings.inc"
%include "make-current.inc"
%include "script-shebang.inc"
%include "uuencode.inc"
%define cmd_rm overlay_rm
%define cmd_rmdir overlay_rmdir
%include "remove.inc"
%undef cmd_rm
%undef cmd_rmdir
%define cmd_sync overlay_sync
%define cmd_diskctl overlay_diskctl
disk_sync_code
diskctl_user_code
%undef cmd_sync
%undef cmd_diskctl
grep_data
grep_usage_data
search_found db 0
%undef cmd_rev
%undef cmd_uniq
%undef cmd_sort
%undef cmd_sed
%undef cmd_tr
%undef cmd_cut
%undef cmd_head
%undef cmd_tail
%undef cmd_grep
%undef cmd_cmp
%undef cmd_strings
%undef cmd_uuencode
