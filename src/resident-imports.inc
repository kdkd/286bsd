; Workspace and runtime addresses for the resident shell.
shell_import "resident-layout_asm_output", asm_output
shell_import "resident-layout_build_args", build_args
shell_import "resident-layout_capture_output", capture_output
shell_import "resident-layout_cc_source", cc_source
shell_import "resident-layout_eval_buffer", eval_buffer
shell_import "resident-layout_exec_path", exec_path
shell_import "resident-layout_executable", executable
shell_import "resident-layout_files", files
shell_import "resident-layout_files_end", files_end
shell_import "resident-layout_history_data", history_data
shell_import "resident-layout_history_draft", history_draft
shell_import "resident-layout_lib_archive", lib_archive
shell_import "resident-layout_lib_archive_end", lib_archive_end
shell_import "resident-layout_lib_puts", lib_puts
shell_import "resident-layout_line", line
shell_import "resident-layout_literal_buffer", literal_buffer
shell_import "resident-layout_long_eval_line", long_eval_line
shell_import "resident-layout_make_manifest_buffer", make_manifest_buffer
shell_import "resident-layout_make_rule_text", make_rule_text
shell_import "resident-layout_native_args", native_args
shell_import "resident-layout_native_launch", native_launch
shell_import "resident-layout_pipe_input", pipe_input
shell_import "resident-layout_previous_cwd", previous_cwd
shell_import "resident-layout_root_clock_source", root_clock_source
shell_import "resident-layout_root_clock_source_end", root_clock_source_end
shell_import "resident-layout_run_image", run_image
shell_import "resident-layout_run_image_end", run_image_end
shell_import "resident-layout_script_body", script_body
shell_import "resident-layout_script_chunk_origin_skip", script_chunk_origin_skip
shell_import "resident-layout_script_chunk_stream", script_chunk_stream
shell_import "resident-layout_script_line_stream", script_line_stream
shell_import "resident-layout_script_loop_parent", script_loop_parent
shell_import "resident-layout_script_loop_fd", script_loop_fd
shell_import "resident-layout_script_loop_next", script_loop_next
shell_import "resident-layout_script_loop_end", script_loop_end
shell_import "resident-layout_script_loop_inline", script_loop_inline
shell_import "resident-layout_script_loop_words", script_loop_words
shell_import "resident-layout_shell_expanded", shell_expanded
shell_import "resident-layout_shell_overlay_base", shell_overlay_base
shell_import "resident-layout_shell_overlay_end", shell_overlay_end
shell_import "resident-layout_shell_vars", shell_vars
shell_import "resident-layout_shell_vars_used", shell_vars_used
shell_import "resident-layout_sort_table", sort_table
shell_import "resident-layout_src_record", src_record
shell_import "resident-layout_system_path_buf", system_path_buf
shell_import "resident-layout_terminal_name", terminal_name
shell_import "resident-layout_tmp_files", tmp_files
shell_import "resident-layout_worker_argc", worker_argc
shell_import "resident-layout_worker_image", worker_image
shell_import "resident-layout_worker_text", worker_text
shell_import "resident-layout_world_queue", world_queue

; Entry points emitted by both the host and guest overlay builds.
%macro resident_symbol 2
    db 4, "resident_", %1, 0
    dw %2
%endmacro
%include "resident-make-symbols.inc"
%include "resident-as-symbols.inc"
%include "resident-cc-symbols.inc"
%include "resident-files-symbols.inc"
%include "resident-editor-symbols.inc"
%include "resident-filters-symbols.inc"
%include "resident-admin-symbols.inc"
%include "resident-language-symbols.inc"
%include "resident-pager-symbols.inc"
%include "resident-pipeline-symbols.inc"
%unmacro resident_symbol 2
