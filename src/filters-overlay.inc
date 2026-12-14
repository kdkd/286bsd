%define cmd_rev overlay_rev
%define cmd_uniq overlay_uniq
%define cmd_sort overlay_sort
%define cmd_sed overlay_sed
%define cmd_tr overlay_tr
%define cmd_cut overlay_cut
%define cmd_head overlay_head
%define cmd_tail overlay_tail
%define cmd_grep overlay_grep
%define cmd_strings overlay_strings
%include "filters.inc"
overlay_group_capture_error:
    mov dx, U(group_capture_usage)
    mov cx, group_capture_usage_end-group_capture_usage
    call write_stderr_span
    mov ax, 2
    ret

group_capture_usage db "sh: use simple commands in the first pipeline group",13,10
group_capture_usage_end:

overlay_pipeline_full:
    say pipeline_full
    mov ax, 1
    ret
pipeline_full db "sh: pipe or output file full",13,10,0
%include "line-tools.inc"
%include "manual.inc"
manual_data
%include "grep.inc"
%include "regex.inc"
%include "sed-program.inc"
%include "strings.inc"
overlay_script_usage:
    say script_usage_text
    mov ax, 1
    ret

script_usage_text db "usage: sh [-efux] [-o OPTION] FILE [ARG ...] | sh [-efux] [-o OPTION] -c COMMAND",13,10
                  db "       sh [-efux] [-o OPTION] -s [ARG ...] < FILE",13,10,0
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
%undef cmd_strings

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

; SI zero reports a here-document, one a quote, and two a continuation.
overlay_script_here_error:
    mov byte [U(script_stop)], 1
    test si, si
    jz .here
    cmp si, 2
    je .continued
    say script_quote_error
    jmp short .status
.continued:
    say script_continuation_error
    jmp short .status
.here:
    say here_error
.status:
    mov ax, 2
    ret
here_error db "sh: invalid, incomplete, or oversized here-document",13,10,0
script_continuation_error db "sh: continued line too long",13,10,0
script_quote_error db "sh: unclosed quote",13,10,0
