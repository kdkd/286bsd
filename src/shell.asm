cpu 286
bits 16
org 0
%include "abi.inc"
%ifdef CF_COMMAND_OVERLAYS
section .text align=1
%endif
%include "path.inc"
%include "user.inc"

rootfs_data
shell_payload_end:
%ifdef CF_COMMAND_OVERLAYS
section .compiler follows=.text vfollows=.text align=512 valign=512
shell_cc_overlay:
%define cmd_cc overlay_cc
%include "cc.inc"
%undef cmd_cc
shell_cc_overlay_end:

section .editor follows=.compiler vfollows=.text align=512 valign=512
shell_editor_overlay:
%define cmd_ed overlay_ed
%define cmd_edit overlay_edit
%define cmd_vi overlay_vi
%define cmd_viewbmp overlay_viewbmp
%define cmd_desk overlay_desk
%define cmd_browse overlay_browse
%include "editor.inc"
%include "screenedit.inc"
%include "bmp-view.inc"
%include "browse.inc"
%include "desk.inc"
%define cmd_who overlay_who
%define cmd_last overlay_last
%include "who.inc"
%undef cmd_who
%undef cmd_last
%undef cmd_ed
%undef cmd_edit
%undef cmd_vi
%undef cmd_viewbmp
%undef cmd_desk
%undef cmd_browse
shell_editor_overlay_end:

section .filters follows=.editor vfollows=.text align=512 valign=512
shell_filter_overlay:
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
shell_filter_overlay_end:

section .admin follows=.filters vfollows=.text align=512 valign=512
shell_admin_overlay:
%define cmd_date overlay_date
%define cmd_cksum overlay_cksum
%define cmd_uname overlay_uname
%define cmd_sysctl overlay_sysctl
%define cmd_logger overlay_logger
%define cmd_wall overlay_wall
%define cmd_find overlay_find
%define cmd_stty overlay_stty
%define cmd_swapctl overlay_swapctl
%define cmd_hostname overlay_hostname
%include "date.inc"
%include "cksum.inc"
%include "md5.inc"
%include "uname.inc"
%include "sysctl-user.inc"
%include "log-user.inc"
%include "find.inc"
%include "stty.inc"
swapctl_user_code
%define cmd_top overlay_top
%include "top-user.inc"
%undef cmd_top
uname_data
%undef cmd_date
%undef cmd_cksum
%undef cmd_uname
%undef cmd_sysctl
%undef cmd_logger
%undef cmd_wall
%undef cmd_find
%undef cmd_stty
%undef cmd_swapctl
%undef cmd_hostname
net_client_overlay
%ifdef CF_NATIVE_SOCKETS
%include "traceroute.inc"
%include "netstat-user.inc"
%include "inetd-user.inc"
%endif
shell_admin_overlay_end:

section .assembler follows=.admin vfollows=.text align=512 valign=512
shell_assembler_overlay:
overlay_assemble_clock_result:
    call assemble_clock
    mov ax, 0
    adc ax, 0
    ret

%include "as-engine.inc"
%include "as-encode.inc"
%include "as-patterns.inc"
%include "as-command.inc"
%include "as-native.inc"
%define cmd_bootstrap overlay_bootstrap
%define cmd_bootstrap_argument overlay_bootstrap_argument
%include "bootstrap-command.inc"
%undef cmd_bootstrap
%undef cmd_bootstrap_argument
shell_assembler_overlay_end:

section .language follows=.assembler vfollows=.text align=512 valign=512
shell_language_overlay:
%include "shell-vars.inc"
%include "shell-glob.inc"
%include "substitute-parse.inc"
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
%define cmd_which overlay_which
%include "which.inc"
%undef cmd_which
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
shell_language_overlay_end:

section .cclibrary follows=.language vstart=CF_CC_LIBRARY_ADDR align=512
shell_cc_library_overlay:
%include "cc-library.inc"
shell_cc_library_overlay_end:

section .build follows=.cclibrary vfollows=.text align=512 valign=512
shell_build_overlay:
%include "make-recipe.inc"
%include "make-substitute.inc"
%include "make-normalize.inc"
shell_build_overlay_end:

section .pager follows=.build vfollows=.text align=512 valign=512
shell_pager_overlay:
%define cmd_spin overlay_spin
spin_command_code
%undef cmd_spin
%include "df-dos.inc"
%include "pager.inc"
pager_data
%include "shell-test.inc"
%include "ps-user.inc"
%include "history-command.inc"
%define cmd_ls overlay_ls
%include "ls.inc"
%undef cmd_ls
%define cmd_w overlay_w
%define cmd_users overlay_users
%define cmd_vmstat overlay_vmstat
%define cmd_meminfo overlay_meminfo
%define cmd_id overlay_id
%define cmd_groups overlay_groups
%define cmd_whoami overlay_whoami
%include "process-user.inc"
%undef cmd_w
%undef cmd_users
%undef cmd_vmstat
%undef cmd_meminfo
%undef cmd_id
%undef cmd_groups
%undef cmd_whoami
%define cmd_sleep overlay_sleep
%include "sleep-user.inc"
sleep_data
%undef cmd_sleep
shell_pager_overlay_end:

section .files follows=.pager vfollows=.text align=512 valign=512
shell_files_overlay:
%define cmd_df overlay_df
%define cmd_file overlay_file
%define cmd_wc overlay_wc
%define cmd_tee overlay_tee
%define cmd_cp overlay_cp
%define cmd_mv overlay_mv
%include "df-user.inc"
%include "file-type.inc"
%include "wc.inc"
%include "tee.inc"
%include "mkdir-user.inc"
%include "copy-files.inc"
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
df_data
%undef cmd_df
%undef cmd_file
%undef cmd_wc
%undef cmd_tee
%undef cmd_cp
%undef cmd_mv
shell_files_overlay_end:

%ifdef CF_AS_STORAGE
section .asstorage follows=.files vstart=CF_AS_STORAGE_ADDR align=512
shell_as_storage_overlay:
%include "as-storage.inc"
%include "as-symbol-storage.inc"
%include "as-relax.inc"
shell_as_storage_overlay_end:
    %if shell_as_storage_overlay_end-shell_as_storage_overlay > CF_AS_STORAGE_BYTES
        %error Assembler storage overlay exceeds its workspace
    %endif
section .assets follows=.asstorage align=1
%else
section .assets follows=.files align=1
%endif
%assign compiler_bytes shell_cc_overlay_end-shell_cc_overlay
%assign editor_bytes shell_editor_overlay_end-shell_editor_overlay
%assign filter_bytes shell_filter_overlay_end-shell_filter_overlay
%assign admin_bytes shell_admin_overlay_end-shell_admin_overlay
%assign language_bytes shell_language_overlay_end-shell_language_overlay
%assign assembler_bytes shell_assembler_overlay_end-shell_assembler_overlay
%assign build_bytes shell_build_overlay_end-shell_build_overlay
%assign pager_bytes shell_pager_overlay_end-shell_pager_overlay
%assign files_bytes shell_files_overlay_end-shell_files_overlay
%assign overlay_bytes compiler_bytes
%if editor_bytes > compiler_bytes
    %assign overlay_bytes editor_bytes
%endif
%if filter_bytes > overlay_bytes
    %assign overlay_bytes filter_bytes
%endif
%if admin_bytes > overlay_bytes
    %assign overlay_bytes admin_bytes
%endif
%if language_bytes > overlay_bytes
    %assign overlay_bytes language_bytes
%endif
%if assembler_bytes > overlay_bytes
    %assign overlay_bytes assembler_bytes
%endif
%if build_bytes > overlay_bytes
    %assign overlay_bytes build_bytes
%endif
%if pager_bytes > overlay_bytes
    %assign overlay_bytes pager_bytes
%endif
%if files_bytes > overlay_bytes
    %assign overlay_bytes files_bytes
%endif
shell_overlay_base equ (shell_payload_end-user_image+511)&-512
shell_overlay_end equ CF_CC_LIBRARY_ADDR-1024
%if shell_overlay_base+((overlay_bytes+511)&-512) > shell_overlay_end
    %error CF command overlays exceed their workspace
%endif
; The loader installs any padding before the assembler initializes its
; tables. VT swap saves a sector whose table bytes differ from padding.
%if shell_overlay_base+assembler_bytes > asm_macro_calls
    %error Assembler overlay overlaps its temporary tables
%endif
%if shell_overlay_base+((language_bytes+511)&-512) > var_input
    %error Language overlay overlaps its input buffer
%endif
%endif
store_payload:
%ifndef CF_ROOT
rom_root_data
%endif
root_catalog_data
%include "runtime.inc"
clock_source_data
lib_archive_data
store_payload_end:
%ifdef CF_ROOT
cf_root_marker
%endif

%ifdef CF_EXTENDED_IO
%if W(worker_text)+EXEC_TEXT_BYTES > WORKER_EXT || WX(worker_extensions_end) > W(worker_literals) || W(worker_end) > WORKER_BYTES-CC_ARRAY_MAX-CC_FRAME_BYTES-128
    %error Large worker arenas overlap or leave too little room for the stack
%endif
%elif W(worker_end) > WORKER_EXT || WX(worker_extensions_end) > WORKER_BYTES-512
    %error Worker image too large
%endif
%if lib_archive_end-lib_archive >= ROOT_BUFFER_BYTES
    root_buffer_bytes equ lib_archive_end-lib_archive+1
%else
    root_buffer_bytes equ ROOT_BUFFER_BYTES
%endif
%if root_clock_source_end-root_clock_source >= root_buffer_bytes
    %error Clock source exceeds the shell root read buffer
%endif
%ifdef CF_EXTENDED_IO
%if EXEC_INLINE_MAX >= root_buffer_bytes || EXEC_IMAGE_MAX >= CC_SOURCE_MAX+1
    %error The native executable buffers do not fit
%endif
%endif
shell_workspace
%ifdef CF_EXTENDED_IO
%if CMP_HELD_OFFSET+root_buffer_bytes > CC_SOURCE_MAX+1 || KERNEL_COPY_LIMIT > 512
    %error Comparison buffers exceed their workspace
%endif
%endif
%if U(shell_end) > USER_BYTES-512
    %error Shell image too large
%endif
%ifdef CF_COMMAND_OVERLAYS
    %if W(worker_environment)+WORKER_ENV_BYTES > WORKER_BYTES-CC_ARRAY_MAX-CC_FRAME_BYTES-128 || WORKER_ENV_BYTES < SHELL_VAR_BYTES+EXEC_PATH_BYTES+HOME_PATH_BYTES+TERM_NAME_MAX+1+3*7
        %error Native environment or worker stack exceeds its workspace
    %endif
    %if U(cc_array_table_end) > U(root_buffer_a)+1024
        %error Compiler symbols exceed the translation unit workspace
    %endif
    %if CF_CC_LIBRARY_ADDR+CF_CC_LIBRARY_BYTES > U(root_buffer_a)+root_buffer_bytes || shell_cc_library_overlay_end-shell_cc_library_overlay > CF_CC_LIBRARY_BYTES
        %error Compiler library overlay exceeds the root read buffer
    %endif
    %if U(uniq_previous)+UNIQ_LINE_MAX > U(root_buffer_a)+root_buffer_bytes
        %error uniq line buffer exceeds its workspace
    %endif
    %if SHELL_OPERAND_LEVELS*SHELL_OPERAND_BYTES > root_buffer_bytes
        %error Shell pattern scratch exceeds the root read buffer
    %endif
    %if U(asm_pp_text_slots_end) > U(root_buffer_a)+root_buffer_bytes
        %error Assembler preprocessor tables exceed the root read buffer
    %endif
    %if U(asm_pp_saved)+ASM_PP_SAVED_BYTES > U(src_record)
        %error Assembler options overlap the source catalog scratch
    %endif
    %ifdef CF_AS_STORAGE
        %if U(asm_macros)+512 > U(asm_macros_end)
            %error Expanded definition text overlaps the multiline macro reader
        %endif
        %if U(asm_raw_symbols)+ASM_MACRO_DISK_LIMIT*ASM_MACRO_BYTES > ASM_RELAX_OUTPUT
            %error Multiline macro records exceed their CF assembly workspace
        %endif
        %if CF_AS_STORAGE_ADDR < U(asm_native_symbols) || CF_AS_STORAGE_ADDR+CF_AS_STORAGE_BYTES+512 > U(asm_source_buffer)
            %error Assembler storage overlay exceeds the native symbol workspace
        %endif
    %endif
    %if shell_payload_end-rootfs_files > SYSTEM_PATH_MASK+1
        %error Shell pathname offsets exceed the root table field
    %endif
%endif

; The host packer copies only the data and offsets used directly by ring 0.
%macro shell_value 2
    %defstr %%name %1
    db 1, %%name, 0
    dw %2
%endmacro
%macro shell_asset 1
    shell_value %1 %+ _bytes, %1 %+ _end-%1
%endmacro
%macro shell_bytes 1-2 2
    %defstr %%name %1
    db %2, %%name, 0
    dd %1, %1 %+ _end
%endmacro

shell_exports:
    dw shell_payload_end-user_image
%ifdef CF_COMMAND_OVERLAYS
    shell_value shell_overlay_base, shell_overlay_base
    shell_value shell_overlay_end, shell_overlay_end
    shell_value source_boot_gap, 1
    shell_value overlay_current, U(overlay_current)
    shell_value shell_cc_overlay_disk, section..compiler.start
    shell_value shell_cc_overlay_size, compiler_bytes
    shell_value shell_editor_overlay_disk, section..editor.start
    shell_value shell_editor_overlay_size, editor_bytes
    shell_value shell_filter_overlay_disk, section..filters.start
    shell_value shell_filter_overlay_size, filter_bytes
    shell_value shell_filter_lba, CF_SHELL_FILTER_LBA
    shell_value shell_admin_overlay_disk, section..admin.start
    shell_value shell_admin_overlay_size, admin_bytes
    shell_value shell_language_overlay_disk, section..language.start
    shell_value shell_language_overlay_size, language_bytes
    shell_value shell_assembler_overlay_disk, section..assembler.start
    shell_value shell_assembler_overlay_size, assembler_bytes
    shell_value shell_assembler_extra_lba, CF_SHELL_AS_LBA
    shell_value shell_cc_library_extra_lba, CF_SHELL_CC_LIBRARY_LBA
    %ifndef NO_NIC
    shell_value shell_editor_extra_lba, CF_SHELL_NET_EDIT_LBA
    %endif
    shell_value shell_cc_library_overlay_disk, section..cclibrary.start
    shell_value shell_cc_library_overlay_size, shell_cc_library_overlay_end-shell_cc_library_overlay
    shell_value shell_build_overlay_disk, section..build.start
    shell_value shell_build_overlay_size, build_bytes
    shell_value shell_build_lba, CF_SHELL_BUILD_LBA
    shell_value shell_pager_overlay_disk, section..pager.start
    shell_value shell_pager_overlay_size, pager_bytes
    shell_value shell_pager_lba, CF_SHELL_PAGER_LBA
    shell_value shell_files_overlay_disk, section..files.start
    shell_value shell_files_overlay_size, files_bytes
    shell_value shell_files_lba, CF_SHELL_FILES_LBA
    %ifdef CF_AS_STORAGE
    shell_value shell_as_storage_overlay_disk, section..asstorage.start
    shell_value shell_as_storage_overlay_size, shell_as_storage_overlay_end-shell_as_storage_overlay
    ; Type 4 records generate the symbol maps for guest overlay builds.
    %macro shell_import 2
        db 4, %1, 0
        dw %2
    %endmacro
    %include "make-overlay-imports.inc"
    %include "as-storage-imports.inc"
    %unmacro shell_import 2
    %endif
    shell_value shell_extra_lba, CF_SHELL_LANGUAGE_LBA
    shell_value shell_vars, U(shell_vars)
    shell_value exec_path, U(exec_path)
    shell_value exec_path_set, U(exec_path_set)
    shell_value worker_environment, W(worker_environment)
%endif
    shell_value user_restart, U(user_restart)
    shell_value fault_image, U(fault_image)
    shell_value executable_ready, U(executable_ready)
    shell_value executable, U(executable)
    shell_value literal_buffer, U(literal_buffer)
    shell_value executable_end, U(executable_end)
    shell_value files, U(files)
    shell_value tmp_files, U(tmp_files)
    shell_value capture_output, U(capture_output)
    shell_value cwd_path, U(cwd_path)
    shell_value cc_source, U(cc_source)
    shell_value EXEC_TAG, EXEC_TAG

    shell_value spin_entry, W(spin_image)
    shell_value run_entry, W(run_image)
    shell_value sleep_entry, W(sleep_image)
    shell_value worker_text, W(worker_text)
    shell_value worker_literals, W(worker_literals)
    shell_value worker_input, W(worker_input)
    shell_value worker_input_size, W(worker_input_size)
    shell_value worker_input_next, W(worker_input_next)
    shell_value worker_args, W(worker_args)
%ifdef CF_COMMAND_OVERLAYS
    shell_value worker_argc, W(worker_argc)
    shell_value worker_argv, W(worker_argv)
    shell_value worker_getchar_operand, W(lib_getchar)+1
    shell_value worker_getchar_dispatch_offset, lib_getchar_dispatch-worker_extensions
%endif

    shell_asset worker_image
    shell_asset worker_extensions
    shell_asset root_clock_source
    shell_asset lib_archive
    shell_bytes store_payload, 3
    shell_value root_files_bytes, root_files_end-root_catalog
    shell_value root_buffer_a, U(root_buffer_a)
%ifdef CF_COMMAND_OVERLAYS
    shell_value root_buffer_bytes, root_buffer_bytes
%endif
    shell_value VFS_ROOT_BYTES, vfs_root_bytes
    shell_value VFS_CATALOG_BYTES, root_catalog_end-root_catalog
%ifdef CF_EXTENDED_IO
    shell_value root_dirs_offset, root_dirs-root_catalog
    shell_asset root_dirs
%endif
%ifdef CF_ROOT
    shell_value cf_root_sectors, CF_ROOT_SECTORS
    shell_value cf_root_extra_sectors, CF_ROOT_EXTRA_SECTORS
    shell_bytes cf_root_signature
%endif
    db 0
    dd shell_exports
    db "S286"
