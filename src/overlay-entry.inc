%macro overlay_call 2
    call overlay_execute_%1
    dw U(%2)
%endmacro

%macro overlay_command 3
%1:
    overlay_call %2, %3
%endmacro

overlay_command cmd_cc, 0, overlay_cc
overlay_command cmd_cpp, 0, overlay_cpp
overlay_command cpp_emit, 3, overlay_cpp_emit
overlay_command cpp_usage, 3, overlay_cpp_usage
overlay_command cpp_version, 3, overlay_cpp_version
overlay_command cc_report_line, 3, overlay_cc_report_line
overlay_command cmd_as, 4, overlay_as
overlay_command cmd_od, CF_FILES_OVERLAY, overlay_od
overlay_command cmd_run, CF_FILES_OVERLAY, overlay_run
overlay_command dump_bytes, CF_FILES_OVERLAY, overlay_dump_bytes
overlay_command cmd_spin, CF_PAGER_OVERLAY, overlay_spin
overlay_command assemble_clock_from_disk, 4, overlay_assemble_clock_result
overlay_command cmd_bootstrap, 4, overlay_bootstrap
overlay_command cmd_bootstrap_argument, 4, overlay_bootstrap_argument
overlay_command cmd_ed, 1, overlay_ed
overlay_command cmd_edit, 1, overlay_edit
overlay_command cmd_vi, 1, overlay_vi
overlay_command cmd_viewbmp, 1, overlay_viewbmp
overlay_command cmd_desk, 1, overlay_desk
overlay_command cmd_browse, 1, overlay_browse
overlay_command cmd_find, 3, overlay_find
overlay_command cmd_tee, CF_FILES_OVERLAY, overlay_tee
overlay_command cmd_stty, 3, overlay_stty
overlay_command cmd_tty, 3, overlay_tty
overlay_command cmd_wait, 3, overlay_wait
overlay_command cmd_ps, CF_PAGER_OVERLAY, overlay_ps
overlay_command cmd_swapctl, 3, overlay_swapctl
overlay_command cmd_w, CF_PAGER_OVERLAY, overlay_w
overlay_command cmd_users, CF_PAGER_OVERLAY, overlay_users
overlay_command cmd_last, 1, overlay_last
overlay_command cmd_vmstat, CF_PAGER_OVERLAY, overlay_vmstat
overlay_command cmd_iostat, CF_BUILD_OVERLAY, overlay_iostat
overlay_command cmd_meminfo, 3, overlay_meminfo
overlay_command cmd_id, CF_PAGER_OVERLAY, overlay_id
overlay_command cmd_groups, CF_PAGER_OVERLAY, overlay_groups
overlay_command cmd_who, 1, overlay_who
overlay_command cmd_whoami, CF_PAGER_OVERLAY, overlay_whoami
overlay_command cmd_hostname, 3, overlay_hostname
overlay_command cmd_wc, CF_FILES_OVERLAY, overlay_wc
overlay_command cmd_cat_format, 1, overlay_cat_format
cmd_rev:
    mov di, U(rev_native_name)
    call native_filter_lookup
    overlay_call 2, overlay_rev
rev_native_name db "rev",0
overlay_command cmd_uniq, 2, overlay_uniq
overlay_command cmd_sort, 2, overlay_sort
overlay_command cmd_sed, 2, overlay_sed
; Keep the legacy three-operand form and the built-in on bare CF images.
cmd_tr:
    mov word [U(native_name)], U(tr_native_name)
    push si
    call pack_native_args
    pop si
    jc .builtin
    cmp al, 4
    jne .load
    cmp byte [si], '-'
    jne .builtin
.load:
    mov di, U(tr_native_name)
    call native_filter_lookup
.builtin:
    overlay_call 2, overlay_tr
tr_native_name db "tr",0

; Enter the native program on a hit. Return to the overlay on a miss.
native_filter_lookup:
    push si
    mov si, di
    call exec_lookup
    jc .unavailable
    mov dx, si
    mov word [U(native_name)], U(exec_lookup_path)
    pop si
    add sp, 2
    jmp start_program
.unavailable:
    pop si
    ret
overlay_command cmd_cut, 2, overlay_cut
overlay_command cmd_head, 2, overlay_head
overlay_command cmd_history, CF_PAGER_OVERLAY, overlay_history
overlay_command cmd_more_interactive, CF_PAGER_OVERLAY, more_interactive
overlay_command cmd_man, 2, overlay_man
overlay_command cmd_apropos, 2, overlay_apropos
overlay_command cmd_whatis, 2, overlay_whatis
overlay_command cmd_tail, 2, overlay_tail
overlay_command cmd_tail_fat, CF_PAGER_OVERLAY, tail_fat
overlay_command cmd_tail_follow, CF_FILES_OVERLAY, overlay_tail_follow_run
overlay_command cmd_grep, 2, overlay_grep
overlay_command cmd_cmp, 1, overlay_cmp
overlay_command cmd_strings, 2, overlay_strings
overlay_command cmd_size, CF_FILES_OVERLAY, overlay_size
overlay_command cmd_nm, CF_FILES_OVERLAY, overlay_nm
overlay_command cmd_objdump, CF_FILES_OVERLAY, overlay_objdump
overlay_command cmd_ar, CF_FILES_OVERLAY, overlay_ar
cmd_uuencode:
    cmp word [si], '-m'
    jne .traditional
    cmp byte [si+2], ' '
    jne .traditional
    mov di, U(uuencode_native_name)
    call native_filter_lookup
.traditional:
    overlay_call 1, overlay_uuencode
uuencode_native_name db "uuencode",0
overlay_command cmd_date, CF_PAGER_OVERLAY, overlay_date
overlay_command cmd_cksum, CF_BUILD_OVERLAY, overlay_cksum
overlay_command cmd_sum, CF_BUILD_OVERLAY, overlay_sum
overlay_command cmd_md5, CF_BUILD_OVERLAY, overlay_md5
overlay_command cmd_uname, 3, overlay_uname
overlay_command cmd_sysctl, 3, overlay_sysctl
overlay_command cmd_df, CF_PAGER_OVERLAY, overlay_df
overlay_command cmd_logger, CF_FILES_OVERLAY, overlay_logger
overlay_command cmd_wall, CF_FILES_OVERLAY, overlay_wall
overlay_command cmd_basename, 3, overlay_basename
overlay_command cmd_dirname, 3, overlay_dirname
overlay_command cmd_env, 5, overlay_env
overlay_command cmd_printenv, 5, overlay_printenv
overlay_command cmd_which, CF_FILES_OVERLAY, overlay_which
overlay_command cmd_command, CF_FILES_OVERLAY, overlay_command_builtin
overlay_command cmd_type, CF_FILES_OVERLAY, overlay_type_builtin
overlay_command time_report, 1, overlay_time_report
overlay_command cmd_dot, CF_FILES_OVERLAY, overlay_dot
overlay_command script_child_frame, CF_FILES_OVERLAY, overlay_child_frame
overlay_command script_dot_finish, CF_FILES_OVERLAY, overlay_dot_finish
overlay_command script_read_error, CF_FILES_OVERLAY, overlay_script_read_error
overlay_command cmd_return, CF_FILES_OVERLAY, overlay_return
overlay_command cmd_eval, 3, overlay_eval
overlay_command eval_stream_error, 3, overlay_eval_stream_error
overlay_command cmd_exec, 3, overlay_exec
overlay_command cmd_trap, 5, overlay_trap
overlay_command cmd_file, CF_FILES_OVERLAY, overlay_file
overlay_command cmd_ls, CF_PAGER_OVERLAY, overlay_ls
overlay_command cmd_mkdir, CF_FILES_OVERLAY, overlay_mkdir
overlay_command cmd_rm, 1, overlay_rm
overlay_command cmd_rmdir, 1, overlay_rmdir
overlay_command cmd_cp, CF_FILES_OVERLAY, overlay_cp
overlay_command cmd_mv, CF_FILES_OVERLAY, overlay_mv
overlay_command cmd_kill, 3, overlay_kill
overlay_command cmd_write, CF_PIPELINE_OVERLAY, overlay_write
overlay_command cmd_append, CF_PIPELINE_OVERLAY, overlay_append
overlay_command cmd_srcmount, 3, overlay_srcmount
overlay_command cmd_pwd, 3, overlay_pwd
overlay_command cmd_cd, 3, overlay_cd
overlay_command cd_path, 3, overlay_cd_path
overlay_command cmd_help, CF_PIPELINE_OVERLAY, overlay_help
overlay_command cmd_diskctl, 2, overlay_diskctl
overlay_command cmd_sync, 2, overlay_sync
overlay_command cmd_touch, CF_FILES_OVERLAY, overlay_touch
%ifdef CF_NATIVE_SOCKETS
overlay_command cmd_chmod, 1, overlay_chmod
%else
overlay_command cmd_chmod, 3, overlay_chmod
%endif
overlay_command cmd_top, CF_PAGER_OVERLAY, overlay_top
overlay_command cmd_uptime, CF_PAGER_OVERLAY, overlay_uptime
overlay_command cmd_sleep, 3, overlay_sleep
overlay_command make_expand_recipe, CF_BUILD_OVERLAY, overlay_make_recipe
overlay_command make_save_state, CF_BUILD_OVERLAY, overlay_make_save_state
overlay_command make_restore_state, CF_BUILD_OVERLAY, overlay_make_restore_state
make_ignore_status:
    test ax, ax
    jnz .report
    ret
.report:
    mov cx, ax
    overlay_call CF_FILES_OVERLAY, overlay_make_ignored
overlay_command make_next_dependency, CF_BUILD_OVERLAY, overlay_make_next_dependency
overlay_command cmd_test, CF_PAGER_OVERLAY, overlay_test
overlay_command cmd_bracket, CF_PAGER_OVERLAY, overlay_bracket
overlay_command cmd_export, 5, overlay_export
overlay_command cmd_unset, 5, overlay_unset
overlay_command cmd_shift, 1, overlay_shift
overlay_command cmd_set, 5, overlay_set
overlay_command script_report_options, 3, overlay_script_opts
overlay_command set_list_variables, 3, overlay_set_variables
overlay_command set_usage_error, 2, overlay_set_usage
overlay_command shell_var_init, CF_FILES_OVERLAY, overlay_shell_var_init
overlay_command shell_prompt_value, 3, overlay_shell_prompt_value
overlay_command cmd_read, 5, overlay_read
overlay_command cmd_getopts, 5, overlay_getopts
overlay_command complete_line, 3, overlay_complete
overlay_command cmd_mount, 3, overlay_mount
overlay_command cmd_mount_msdos, 3, overlay_mount_msdos
overlay_command shell_prepare, 5, overlay_prepare
overlay_command shell_prepare_substitution, 5, overlay_prepare_substitution
overlay_command shell_scan_substitution, 5, overlay_scan_substitution
overlay_command shell_store_substitution, 5, overlay_store_substitution
overlay_command shell_prepare_word_substitution, 5, overlay_prepare_word_substitution
overlay_command shell_finish_word_substitution, 5, overlay_finish_word_substitution
overlay_command shell_begin_group_substitution, 5, overlay_begin_group_substitution
overlay_command shell_end_group_substitution, CF_FILES_OVERLAY, overlay_end_group_substitution
overlay_command substitute_report, 3, overlay_substitute_report
overlay_command cmd_echo, CF_FILES_OVERLAY, overlay_echo_words
overlay_command command_missing, CF_FILES_OVERLAY, overlay_command_missing
overlay_command script_prepare_control, 5, overlay_script_control
overlay_command script_group_end, 5, overlay_group_end
overlay_command prepare_group, 5, overlay_prepare_group
overlay_command script_list_operator, 5, overlay_list_operator
overlay_command subshell_save, 3, overlay_subshell_save
overlay_command subshell_restore, 3, overlay_subshell_restore
overlay_command script_commit_condition, 5, overlay_script_result
overlay_command script_commit_case, 5, overlay_case_commit
overlay_command script_conditional_error, 3, overlay_script_conditional_error
overlay_command script_take_trap, 5, overlay_trap_take
overlay_command native_arguments_error, 3, overlay_native_arguments_error
overlay_command worker_error, 3, overlay_worker_error
overlay_command console_logout_error, 3, overlay_console_logout_error
overlay_command script_parse_here, 5, overlay_script_here
overlay_command script_collect_case, CF_PAGER_OVERLAY, overlay_collect_case
overlay_command parse_overlay_operators, 5, overlay_parse_operators
overlay_command pipeline_syntax_message, CF_BUILD_OVERLAY, overlay_pipeline_syntax_message
overlay_command pipeline_overflow, 2, overlay_pipeline_full
overlay_command group_capture_error, 2, overlay_group_capture_error
overlay_command disk_input_error, CF_BUILD_OVERLAY, overlay_disk_input_error
overlay_command expand_redirect_paths, 5, overlay_expand_redirect_paths
overlay_command open_stdout_redirect, 3, overlay_open_stdout_redirect
overlay_command open_stderr_redirect, 3, overlay_open_stderr_redirect
overlay_command make_check_current, CF_BUILD_OVERLAY, overlay_make_current
overlay_command make_declared_phony, CF_BUILD_OVERLAY, overlay_make_declared_phony
overlay_command make_load_manifest, CF_BUILD_OVERLAY, overlay_make_load_manifest
overlay_command make_rule_error, CF_BUILD_OVERLAY, overlay_make_rule_error
overlay_command make_world_report, CF_BUILD_OVERLAY, overlay_make_world_report
overlay_command make_select_target, CF_FILES_OVERLAY, overlay_make_select_target
overlay_command make_usage_error, 3, overlay_make_usage
make_read_options:
    push di
    call .load
    pop di
    neg ax
    ret
    overlay_command .load, CF_BUILD_OVERLAY, overlay_make_options
overlay_command script_store_args, 3, overlay_script_args
overlay_command script_store_exec_args, 3, overlay_script_exec_args
overlay_command script_parse_operand, 3, overlay_script_operand
overlay_command script_open_stdin, CF_FILES_OVERLAY, overlay_script_open_stdin
overlay_command script_pin_input, CF_FILES_OVERLAY, overlay_script_pin_input
overlay_command script_case_stdin, CF_FILES_OVERLAY, overlay_case_stdin
overlay_command script_select_stdin, CF_FILES_OVERLAY, overlay_select_stdin
overlay_command function_collect, CF_FILES_OVERLAY, overlay_function_collect
overlay_command function_prepare, CF_FILES_OVERLAY, overlay_function_prepare
overlay_command function_store, 5, overlay_function_store
overlay_command command_list_error, CF_PIPELINE_OVERLAY, overlay_list_error
overlay_command shell_line_too_long, 3, overlay_shell_line_too_long
overlay_command native_exec_denied, 3, overlay_native_exec_denied
; Pipeline probing can decline a script as soon as it sees its shebang.
; Loading the files overlay there would replace the pipeline probe.
script_validate_shebang:
    mov al, [U(overlay_current)]
    cmp al, CF_PIPELINE_OVERLAY+1
    je .possible_script
    cmp al, CF_FILES_OVERLAY+1
    jne .load
    jmp overlay_script_interpreter
.load:
    overlay_call CF_FILES_OVERLAY, overlay_script_interpreter
.possible_script:
    xor ax, ax
    ret

overlay_command script_print_usage, CF_BUILD_OVERLAY, overlay_script_usage
overlay_command getopts_usage_error, 3, overlay_getopts_usage
overlay_command script_here_error, 2, overlay_script_here_error
overlay_command script_exit_status, CF_FILES_OVERLAY, overlay_script_exit
%ifdef CF_NATIVE_SOCKETS
overlay_command cmd_inetd, 3, overlay_inetd
overlay_command cmd_traceroute, 3, overlay_traceroute
%endif
overlay_command cmd_netstat, 3, overlay_netstat
overlay_command shutdown_failure, 3, overlay_shutdown_failure
overlay_command cmd_ifconfig, 3, overlay_ifconfig
overlay_command cmd_route, 3, overlay_route
overlay_command cmd_ping, 3, overlay_ping
overlay_command ping_summary, CF_FILES_OVERLAY, overlay_ping_summary
overlay_command cmd_host, 3, overlay_host
overlay_command cmd_dhclient, 3, overlay_dhclient
overlay_command cmd_tftp, 3, overlay_tftp

; Each disk overlay shares a dispatcher. Individual command stubs only
; need to carry their entry address.
%macro overlay_dispatch 1-2
overlay_execute_%1:
%if %1 = 0
    xor ax, ax
%else
    mov ax, %1
%endif
%if %0 = 1
    jmp overlay_execute
%endif
%endmacro

overlay_dispatch 0
overlay_dispatch 1
overlay_dispatch 2
overlay_dispatch 3
overlay_dispatch 4
overlay_dispatch 5
overlay_dispatch CF_BUILD_OVERLAY
overlay_dispatch CF_PAGER_OVERLAY
overlay_dispatch CF_PIPELINE_OVERLAY
overlay_files_dispatch:
overlay_dispatch CF_FILES_OVERLAY, fall_through
overlay_execute:
    ; The stub's return address points to the command entry address.
    pop bx
    mov dx, [bx]
    xchg ax, bx
    sys SYS_SHELL_OVERLAY
    test ax, ax
    js .unavailable
    inc bx
    mov [U(overlay_current)], bl
    call dx
    jmp .clear
.unavailable:
    say overlay_failure
    mov ax, 1
    call .clear
    stc
    ret
.clear:
    ; Leave no unused command code in an idle console's swap image.
    push ax
    push ds
    pop es
    xor ax, ax
    cmp byte [U(overlay_current)], 1
    jne .window
    mov di, CF_CC_LIBRARY_ADDR
    mov cx, CF_CC_LIBRARY_BYTES/2
    rep stosw
.window:
    mov di, shell_overlay_base
    mov cx, (shell_overlay_end-shell_overlay_base)/2
    rep stosw
    mov byte [U(overlay_current)], 0
    pop ax
    clc
    ret

overlay_failure db "Cannot load CF command",13,10,0
overlay_current db 0
listing_consumer dw 0
ls_directory_only db 0
ls_is_directory db 0
ls_date dw 0
ls_time dw 0
%include "cc-id-char.inc"
