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
%ifndef NO_NIC
    ; Keep room for native edits without changing the overlay addresses.
    %assign resident_reserve 35*512
    %if shell_payload_end-$$ < resident_reserve
        times resident_reserve-(shell_payload_end-$$) db 0
    %endif
%endif
shell_resident_end:
section .compiler follows=.text vfollows=.text align=512 valign=512
shell_cc_overlay:
%define cmd_cc overlay_cc
%include "cc.inc"
%undef cmd_cc
shell_cc_overlay_end:

section .editor follows=.compiler vfollows=.text align=512 valign=512
shell_editor_overlay:
%include "editor-overlay.inc"
shell_editor_overlay_end:

section .filters follows=.editor vfollows=.text align=512 valign=512
shell_filter_overlay:
%include "filters-overlay.inc"
shell_filter_overlay_end:

section .admin follows=.filters vfollows=.text align=512 valign=512
shell_admin_overlay:
%include "admin-overlay.inc"
shell_admin_overlay_end:

section .assembler follows=.admin vfollows=.text align=512 valign=512
shell_assembler_overlay:
%include "assembler-overlay.inc"
shell_assembler_overlay_end:

section .language follows=.assembler vfollows=.text align=512 valign=512
shell_language_overlay:
%include "language-overlay.inc"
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
%include "make-options.inc"
%include "make-current.inc"
%include "make-state.inc"
%include "iostat.inc"
%define cmd_cksum overlay_cksum
%include "cksum.inc"
%undef cmd_cksum
%include "md5.inc"
%include "pipeline-messages.inc"
shell_build_overlay_end:

section .pager follows=.build vfollows=.text align=512 valign=512
shell_pager_overlay:
%include "pager-overlay.inc"
shell_pager_overlay_end:

section .files follows=.pager vfollows=.text align=512 valign=512
shell_files_overlay:
%include "files-overlay.inc"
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
section .pipeline follows=.asstorage vfollows=.text align=512 valign=512
shell_pipeline_overlay:
%include "pipeline-overlay.inc"
shell_pipeline_overlay_end:
section .assets follows=.pipeline align=1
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
shell_overlay_base equ (shell_resident_end-user_image+511)&-512
shell_overlay_end equ CF_CC_LIBRARY_ADDR-CF_CC_SYMBOL_BYTES
%if shell_overlay_base+((overlay_bytes+511)&-512) > shell_overlay_end
    %error CF command overlays exceed their workspace
%endif
; The loader installs any padding before the assembler initializes its
; tables. VT swap saves a sector whose table bytes differ from padding.
%if shell_overlay_base+assembler_bytes > asm_macro_calls
    %error Assembler overlay overlaps its temporary tables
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
%ifdef CF_AS_STORAGE
%if ASM_RELAX_TAIL_BYTES > cc_macro_end-asm_repeat_frames_end
    %error Branch bitmap overlaps the assembler repeat frames or make arguments
%endif
%endif
%ifdef CF_COMMAND_OVERLAYS
%if glob_records+(LINE_MAX/3+1)*(FILE_NAME+2) > var_input
    %error Shell pathname records overlap argument scratch
%endif
%if DOT_FIELD_BYTES > FILE_CAPACITY+1 || DOT_FIELD_BYTES > root_buffer_bytes
    %error Script frame fields exceed their scratch buffer
%endif
%if SCRIPT_JOIN_MAX+2+SCRIPT_LOOP_WORD_BYTES > SCRIPT_PATTERN_BYTES
    %error Script line and loop condition overlap the input chunk
%endif
%endif
%ifdef CF_EXTENDED_IO
; While cmp runs, the adjacent native launch scratch is also available.
%if CMP_WORK_BYTES > CC_SOURCE_MAX+1+EXEC_LAUNCH_BYTES || KERNEL_COPY_LIMIT > 512
    %error Comparison buffers exceed their workspace
%endif
%endif
%if U(shell_end) > USER_BYTES-512
    %error Shell image too large
%endif
%ifdef CF_COMMAND_OVERLAYS
    %if W(worker_environment)+WORKER_ENV_BYTES != WORKER_STDIO_FLAGS
        %error Stream indicators must follow the native environment
    %endif
    %if W(worker_text)+EXEC_TEXT_BYTES > WORKER_ALLOC_END
        %error Native program text overlaps the allocator break
    %endif
    %if WORKER_STDIO_PUSHBACK+VFS_STORAGE_FDS > WORKER_BYTES-CC_ARRAY_MAX-CC_FRAME_BYTES-128 || WORKER_ENV_BYTES < SHELL_EXPORT_BYTES+EXEC_PATH_BYTES+HOME_PATH_BYTES+TERM_NAME_MAX+1+3*7+2
        %error Native environment, streams or worker stack exceed their workspace
    %endif
    %if U(cc_array_table_end) > CF_CC_LIBRARY_ADDR
        %error Compiler symbols exceed the translation unit workspace
    %endif
    %if U(script_loop_words)+FOR_EXPANDED_BYTES > 65535
        %error Spilled for-loop cursor exceeds the shell segment
    %endif
    %if CF_CC_LIBRARY_ADDR+CF_CC_LIBRARY_BYTES > U(root_buffer_a)+root_buffer_bytes || shell_cc_library_overlay_end-shell_cc_library_overlay > CF_CC_LIBRARY_BYTES
        %error Compiler library overlay exceeds the root read buffer
    %endif
    %if U(uniq_previous)+UNIQ_LINE_MAX > U(root_buffer_a)+root_buffer_bytes
        %error uniq line buffer exceeds its workspace
    %endif
    %if KERNEL_COPY_LIMIT > 512 || U(rx_workspace_end) > U(root_buffer_a)+root_buffer_bytes
        %error Regular expression tables exceed the filter read buffer
    %endif
    %if SHELL_OPERAND_LEVELS*SHELL_OPERAND_BYTES+LINE_MAX+1 > root_buffer_bytes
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
        %if CF_AS_STORAGE_ADDR < U(asm_native_symbols) || CF_AS_STORAGE_ADDR+CF_AS_STORAGE_BYTES > U(asm_source_buffer)
            %error Assembler storage overlay exceeds the native symbol workspace
        %endif
        %if ASM_SYMBOL_CACHE_SLOTS*512+ASM_SYMBOL_FILTER_BYTES > CC_TEXT_BYTES
            %error Assembler symbol pages and filter exceed the compiler output buffer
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
    %ifdef NO_NIC
    shell_value shell_editor_extra_lba, CF_SHELL_AT_EDIT_LBA
    %else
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
    shell_value shell_pipeline_overlay_disk, section..pipeline.start
    shell_value shell_pipeline_overlay_size, shell_pipeline_overlay_end-shell_pipeline_overlay
    shell_value shell_files_lba, CF_SHELL_FILES_LBA
    %ifdef CF_AS_STORAGE
    shell_value shell_as_storage_overlay_disk, section..asstorage.start
    shell_value shell_as_storage_overlay_size, shell_as_storage_overlay_end-shell_as_storage_overlay
    shell_value shell_as_storage_lba, CF_AS_STORAGE_LBA
    %endif
    ; Type 4 records generate the symbol maps for guest overlay builds.
    %macro shell_import 2
        db 4, %1, 0
        dw %2
    %endmacro
    %include "make-overlay-imports.inc"
    %ifdef CF_AS_STORAGE
    %include "as-storage-imports.inc"
    %endif
    %include "assembler-imports.inc"
    %include "resident-imports.inc"
    %include "compiler-imports.inc"
    %macro cc_library_import 2
        db 4, "cc-library_", %1, 0
        dw %2
    %endmacro
    %include "cc-library-imports.inc"
    %unmacro cc_library_import 2
    %include "files-imports.inc"
    %include "pipeline-imports.inc"
    %include "editor-imports.inc"
    %include "filters-imports.inc"
    %include "language-imports.inc"
    %include "pager-imports.inc"
    %unmacro shell_import 2
    %ifdef NO_NIC
    %define ADMIN_PREFIX "admin_"
    %else
    %define ADMIN_PREFIX "admin-net_"
    %endif
    %macro admin_import 2
        db 4, ADMIN_PREFIX, %1, 0
        dw %2
    %endmacro
    %include "admin-imports.inc"
    %unmacro admin_import 2
    %ifdef CF_NATIVE_SOCKETS
        %macro resident_symbol 2
            db 4, "admin-entry_", %1, 0
            dw %2
        %endmacro
        %include "resident-admin-symbols.inc"
        %unmacro resident_symbol 2
    %endif
    shell_value shell_extra_lba, CF_SHELL_LANGUAGE_LBA
    shell_value shell_vars, U(shell_vars)
    shell_value shell_var_segment, U(shell_var_segment)
    shell_value shell_var_capacity, U(shell_var_capacity)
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
%ifdef CF_COMMAND_OVERLAYS
    shell_value native_exec_text_bytes, EXEC_TEXT_BYTES
    shell_value native_exec_heap_origin, EXEC_HEAP_ORIGIN
    shell_value native_exec_heap_image_bytes, EXEC_HEAP_IMAGE_MAX
    shell_value native_exec_split_image_bytes, SPLIT_EXEC_IMAGE_MAX
    shell_value native_exec_heap_tag, EXEC_HEAP_TAG
    shell_value native_worker_bytes, WORKER_BYTES
    shell_value native_worker_heap_bytes, WORKER_HEAP_BYTES
%endif
    shell_value native_exec_abi, EXEC_ABI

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
%ifdef CF_COMMAND_OVERLAYS
    shell_value root_disk_files_bytes, root_disk_files_end-root_catalog
    shell_value shell_system_path_buf, U(system_path_buf)
%endif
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
    %ifdef CF_COMMAND_OVERLAYS
        shell_value cf_library_backend, cf_library_backend
        shell_value cf_library_bank, cf_library_bank
        shell_value cf_library_offset, cf_library_offset
        shell_value cf_library_checksum, cf_library_checksum
    %endif
%endif
    db 0
    dd shell_exports
    db "S286"
