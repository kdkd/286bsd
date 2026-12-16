; Shells run this image at offset zero in their own segments.
%ifdef CF_COMMAND_OVERLAYS
    %define U(x) (x)
    %define SYSTEM_PATH_BITS 13
    %define SYSTEM_PATH_PREFIX (1 << (SYSTEM_PATH_BITS-1))
    %define SYSTEM_PATH_MASK (SYSTEM_PATH_PREFIX-1)
    %define SYSTEM_FILE_TAG (6 << SYSTEM_PATH_BITS)
    %define COMMAND_PACKED_PATH 0x8000
    %define SCRIPT_LOOP_WORD_BYTES 68
    %define SCRIPT_LOOP_NAME_BYTES 16
    %define SCRIPT_PATTERN_BYTES 384
    %define SCRIPT_JOIN_MAX 255
    %define SCRIPT_POS_BYTES (2*STREAM_STATE_WORDS+7)
%else
    %define U(x) (x-user_image)
%endif
%define LINE_MAX 159
%define COMMAND_ENTRY_BYTES 4
%ifdef CF_COMMAND_OVERLAYS
    %include "shell-group-defs.inc"
    %define ASM_LINE_BYTES 112
    %define CC_MACRO_STORAGE 204
    %define CC_SOURCE_MAX 6383
    %define CC_MACRO_NAME_BYTES 16
    ; Each macro record ends in its NUL-terminated name.
    %define CC_MACRO_VALUE 0
    %define CC_MACRO_KIND 2
    %define CC_MACRO_NAME 3
    %define CC_MACRO_EXPRESSION 2
%else
    %define ASM_LINE_BYTES 80
    %define CC_MACRO_SLOTS 8
    %define CC_SOURCE_MAX 3071
    %define CC_MACRO_NAME_BYTES 8
    %define CC_MACRO_RECORD_BYTES (CC_MACRO_NAME_BYTES+2)
    %define CC_MACRO_VALUE CC_MACRO_NAME_BYTES
%endif
%ifdef CF_COMMAND_OVERLAYS
    %define MAKE_MANIFEST_MAX 1271
%else
    %define MAKE_MANIFEST_MAX FILE_CAPACITY
%endif
%ifdef CF_ROOT
    %define SHELL_STARTUP 1
%elifdef SHELL_FULL
    %define SHELL_STARTUP 1
%endif
%macro say 1
    mov si, U(%1)
    call print
%endmacro
%include "user-asm.inc"

user_image:
    sys SYS_TTY
    or ax, ax
    jz user_restart
    say login_banner
    call print_session_tty
.login:
    say login_prompt
    call readline
    mov dx, U(line)
    sys SYS_LOGIN
    cmp ax, -1
%ifdef SHELL_FULL
    jne user_profile_restart
%else
    jne user_restart
%endif
    say login_failed
    jmp .login
%ifdef SHELL_FULL
user_profile_restart:
    mov byte [U(profile_pending)], 1
%endif
user_restart:
%ifdef CF_COMMAND_OVERLAYS
    call shell_var_init
    mov ax, [U(shell_var_capacity)]
    mov [U(shell_var_ceiling)], ax
    xor ax, ax
    mov [U(stderr_to_null)], ax
    mov [U(stdout_descriptor)], al
    mov [U(group_source)], ax
    mov [U(group_pipe_redirect)], ax
    mov [U(script_group_scope)], al
    mov [U(previous_cwd)], al
%endif
    call init_home
    mov si, U(motd_path)
    call cmd_cat
%ifdef CF_COMMAND_OVERLAYS
    mov si, U(meminfo_summary_option)
    call cmd_meminfo
%endif
%ifdef SHELL_STARTUP
    call refresh_files
%ifdef CF_COMMAND_OVERLAYS
    push cx
    mov si, U(system_profile_path)
    call cmd_shell.shell_operands
    pop cx
%endif
%ifdef SHELL_FULL
    xor al, al
    xchg al, [U(profile_pending)]
    test al, al
    je .root_startup
    mov si, U(profile_path)
    call resolve_path
    jc .startup_done
    jmp .startup_file
.root_startup:
%endif
    jcxz .startup_done
%ifdef CF_COMMAND_OVERLAYS
    call root_startup
    jmp prompt.commit
%else
    mov si, U(startup_path)
%endif
.startup_file:
    call lookup_ram
    jc .startup_done
%ifdef SHELL_FULL
    cmp byte [di+FILE_KIND], FS_DIR
    je .startup_done
%endif
%ifdef CF_COMMAND_OVERLAYS
    call cmd_shell.shell_operands
%else
    call cmd_shell
%endif
    jmp prompt.commit
.startup_done:
%endif
%ifdef SELFTEST_BOOT
    call selftest_boot
%endif
prompt:
%ifdef CF_COMMAND_OVERLAYS
    mov dx, U(empty_string)
    sys SYS_ACTIVITY
    cmp word [U(shell_vars_used)], 0
    je .default_text
    call shell_prompt_value
    test ax, ax
    jz .show
.default_text:
%endif
    mov si, U(prompt_text)
.show:
    call print
%ifdef SHELL_FULL
    mov byte [U(completion_enabled)], 1
%endif
    call readline
%ifdef SHELL_FULL
    mov byte [U(completion_enabled)], 0
%endif
    call remember_line
    mov dx, U(line)
    sys SYS_ACTIVITY
    call refresh_files
    call run_line
.commit:
    call commit_files
    mov [U(last_status)], ax
    jmp prompt

refresh_files:
    sys SYS_TMP_READ
    mov [U(tmp_revision)], ax
    xor cx, cx
    sys SYS_HOME_IO
    mov [U(home_copy_revision)], ax
    mov word [U(tmp_dirty)], 0
    ret

%ifdef SHELL_STARTUP
%ifndef CF_COMMAND_OVERLAYS
startup_path db "/root/rc",0
%endif
%endif
%ifdef CF_COMMAND_OVERLAYS
shell_var_segment dw 0x17
shell_var_base dw U(shell_vars)
shell_var_capacity dw SHELL_VAR_BYTES
subshell_bank_depth db 0
shell_var_top dw 0
shell_var_ceiling dw SHELL_VAR_BYTES

startup_default_path db "/etc/rc",0
system_profile_path db "/etc/profile",0

root_startup:
    sys SYS_SRC_MOUNT
    mov si, U(startup_default_path)
    jmp cmd_shell.shell_operands
%endif
%ifdef SHELL_FULL
profile_path db ".profile",0
profile_pending db 0
%endif

commit_files:
    call commit_home
    test ax, ax
    jnz .done
    jmp commit_tmp
.done:
    ret

commit_home:
    cmp byte [U(home_dirty)], 0
    je .done
    push ax
    mov bx, [U(home_copy_revision)]
    mov cx, 1
    sys SYS_HOME_IO
    test ax, ax
    jnz .conflict
    inc word [U(home_copy_revision)]
    mov [U(home_dirty)], al
    pop ax
.done:
    ret
.conflict:
    mov si, U(home_conflict)
    jmp short commit_tmp.report_conflict

commit_tmp:
    cmp byte [U(tmp_dirty)], 0
    je .done
    push ax
    mov bx, [U(tmp_revision)]
    sys SYS_TMP_COMMIT
    test ax, ax
    jnz .conflict
    inc word [U(tmp_revision)]
    mov [U(tmp_dirty)], al
    pop ax
.done:
    ret
.conflict:
    mov si, U(tmp_conflict)
.report_conflict:
    pop ax
    call print
    mov ax, 1
    ret

home_copy_revision dw 0
home_conflict db "home changed, retry",13,10,0

execute_line:
    call skip_spaces
    je ok
%ifdef CF_COMMAND_OVERLAYS
    call shell_line_fits
    jc .prepare
    mov bx, si
    xor ah, ah
.probe:
    mov al, [bx]
    test al, al
    jz .dispatch
    inc bx
    cmp al, '$'
    je .parameter
    cmp al, '*'
    je .prepare
    cmp al, '?'
    je .prepare
    cmp al, '['
    je .prepare
    cmp al, ' '
    ja .assignment
    inc ah
    jmp .probe
.assignment:
    cmp al, '='
    jne .probe
    test ah, ah
    jnz .probe
    jmp .prepare
.parameter:
    ; Keep the status query available when the language overlay cannot load.
    cmp word [bx], '?'
    jne .prepare
    sub bx, si
    cmp bx, 6
    jne .prepare
    cmp word [si], 'ec'
    jne .prepare
    cmp word [si+2], 'ho'
    jne .prepare
    test byte [U(script_options)], SCRIPT_XTRACE
    je cmd_echo_status
.prepare:
    call shell_prepare
    test ax, ax
    jnz .prepare_status
    ; An unquoted expansion can remove the leading command word.
    call skip_spaces
    je ok
    jmp .dispatch
.prepare_status:
    cmp ax, 3
    jne .done
    call script_trace_command
    jmp ok
.done:
    ret
.dispatch:
    call script_trace_command
    cmp byte [U(functions_defined)], 0
    je .prepared
    push si
    call function_prepare
    pop si
    test ax, ax
    jns .done
.prepared:
    cmp byte [si], 39
    je .quoted
    cmp byte [si], '"'
    jne .command
.quoted:
    call shell_path_word
    jc native_arguments_error
    mov di, dx
.token:
    mov al, [di]
    test al, al
    jz .join
    inc di
    cmp al, ' '
    ja .token
    mov bx, si
    mov si, dx
    mov [U(native_name)], si
    jmp run_native_path
.join:
    ; Removing the quotes leaves room to join the arguments in place.
    mov al, ' '
    stosb
    call copy_string
    mov si, dx
.command:
%endif
    call command_match
    jc .not_found
    call skip_spaces
%ifdef CF_COMMAND_OVERLAYS
.invoke_resolved:
    cmp word [U(input_disk_path)], 0
    je .invoke
    mov ax, [U(input_redirect_path)]
    test ax, ax
    jz .disk_command
    cmp ax, [U(pipe_group_stdin)]
    je .invoke
.disk_command:
    call disk_input_command
    jc disk_input_error
.invoke:
    cmp byte [U(substitution_active)], 0
    jne substitute_dispatch_command
%endif
    jmp [bx+2]
.not_found:
%ifdef CF_COMMAND_OVERLAYS
    call shell_word_path
    jc cmd_runfile
%else
    cmp byte [si], '/'
    je cmd_runfile
    cmp word [si], 0x2f2e
    je cmd_runfile
%endif
%ifdef CF_COMMAND_OVERLAYS
    call exec_lookup_script
    jc .unknown
    test ax, ax
    jnz .script
%else
    call exec_lookup
    jc .unknown
%endif
    mov dx, si
    mov word [U(native_name)], U(exec_lookup_path)
    mov si, [U(exec_lookup_args)]
    call skip_spaces
    jmp start_program
%ifdef CF_COMMAND_OVERLAYS
.script:
    mov si, U(exec_lookup_path)
    mov cx, [U(exec_lookup_args)]
    jmp cmd_shell_exec
%endif
.unknown:
%ifdef CF_COMMAND_OVERLAYS
    jmp command_missing
%else
    say unknown_msg
    mov ax, 127
    ret
%endif

; Return the matching built-in in BX and leave SI at its arguments.
command_match:
    mov bx, U(commands)
.match:
    cmp byte [si], '/'
    je .qualified
    call command_short_name
    jmp .compare_path
.qualified:
    call command_full_name
.compare_path:
    test di, di
    jz .missing
    push si
.compare:
    mov al, [di]
    test al, al
    jz .end
    cmp al, [si]
    jne .next
    inc di
    inc si
    jmp .compare
.end:
    cmp byte [si], ' '
    ja .next
    pop ax
    clc
    ret
.next:
    pop si
    add bx, COMMAND_ENTRY_BYTES
    jmp .match
.missing:
    stc
    ret

command_full_name:
    mov di, [bx]
%ifdef CF_COMMAND_OVERLAYS
    test di, di
    jns .done
    mov ax, di
    call system_decode_path
    mov di, ax
.done:
%endif
    ret

; Read a command's basename directly from its packed path when possible.
command_short_name:
    mov di, [bx]
    test di, di
    jz .done
%ifdef CF_COMMAND_OVERLAYS
    jns .plain
    and di, SYSTEM_PATH_MASK
    add di, U(rootfs_files)
    cmp byte [di], 0
    js .encoded
    inc di
    jmp .scan
.encoded:
    call command_full_name
    jmp .scan
.plain:
%endif
    cmp byte [di], '/'
    jne .done
.scan:
    push si
    mov si, di
.byte:
    lodsb
    cmp al, '/'
    jne .end
    mov di, si
.end:
    test al, al
    jnz .byte
    pop si
.done:
    ret

%include "lineedit.inc"
%ifdef SHELL_FULL
%ifndef CF_COMMAND_OVERLAYS
%include "completion.inc"
%endif
%endif
%ifdef CF_COMMAND_OVERLAYS
%include "script-trace.inc"

; Command completion inserts unquoted text into the interactive line.
completion_simple_name:
    push si
.byte:
    lodsb
    test al, al
    jz .done
    cmp al, '.'
    je .byte
    cmp al, '-'
    je .byte
    cmp al, '+'
    je .byte
    call cc_id_char
    jnc .byte
.done:
    pop si
    ret
%endif

print_char:
    mov [U(one_char)], al
    mov dx, U(one_char)
    mov bx, 1
    jmp write_bytes

print:
    mov dx, si
    xor bx, bx
.count:
    cmp byte [si+bx], 0
    je write_bytes
    inc bx
    cmp bx, 255
    jb .count
write_bytes:
    test bx, bx
    jz .done
%ifdef CF_COMMAND_OVERLAYS
    mov al, [U(stdout_descriptor)]
    test al, al
    jnz .descriptor
%endif
.send:
    sys SYS_WRITE
    add dx, ax
    sub bx, ax
    jz .done
    sys SYS_YIELD
    jmp .send
.done:
    ret
%ifdef CF_COMMAND_OVERLAYS
.descriptor:
    push cx
    mov cx, bx
    xor bx, bx
    mov bl, al
    shr bl, REDIRECT_FD_SHIFT
    cmp bl, 2
    je .stderr
    call write_fd_span
    jmp .restore
.stderr:
    call write_stderr_span
.restore:
    pop cx
    ret
%endif

print_number:
    xor cx, cx
    mov bx, 10
.divide:
    xor dx, dx
    div bx
    push dx
    inc cx
    test ax, ax
    jnz .divide
.digit:
    pop ax
    add al, '0'
    push cx
    call print_char
    pop cx
    loop .digit
    ret

; Leave SI at the next nonspace byte and set ZF at the end of the string.
skip_spaces:
    cmp byte [si], 0
    je .done
    cmp byte [si], ' '
    ja .done
    inc si
    jmp skip_spaces
.done:
    ret

; ZF if the NUL-terminated strings match.
same:
    push si
    push di
.loop:
    lodsb
    scasb
    jne .done
    test al, al
    jnz .loop
.done:
    pop di
    pop si
    ret

%include "shell-basic.inc"
%ifndef CF_COMMAND_OVERLAYS
help_code
%endif

ok:
    xor ax, ax
    ret

%ifndef CF_COMMAND_OVERLAYS
%include "uname.inc"
%endif

%ifdef CF_COMMAND_OVERLAYS
cmd_echo_status:
    mov ax, [U(last_status)]
    call print_number
%else
cmd_echo:
    mov di, U(status_arg)
    call same
    je .status
    cmp word [si], 0x6e2d
    jne .normal
    cmp byte [si+2], 0
    je ok
    cmp byte [si+2], ' '
    jne .normal
    add si, 3
    call print
    jmp ok
.status:
    mov ax, [U(last_status)]
    call print_number
    jmp .newline
.normal:
    call print
.newline:
%endif
print_newline_ok:
    call print_newline
    jmp ok

print_newline:
    mov si, U(newline)
    jmp print

%ifndef CF_COMMAND_OVERLAYS
cmd_ps:
    sys SYS_PS
    ret
%endif

%ifdef CF_COMMAND_OVERLAYS
; ZF is set when the shell's standard input is its terminal.
shell_stdin_terminal:
    cmp byte [U(pipe_input_active)], 0
    jne .done
    cmp word [U(input_disk_path)], 0
.done:
    ret
%else
cmd_tty:
%endif

print_session_tty:
    say tty_prefix
    sys SYS_TTY
    call print_tty_name
    jmp print_newline_ok

; AX is the terminal number, with zero for the first console.
print_tty_name:
%ifdef NO_NIC
    push ax
    say tty_virtual
    pop ax
    add al, '0'
%else
    add ax, '0'-1
    cmp al, '0'
    jae .remote
    say tty_console
    ret
.remote:
    push ax
    say tty_network
    pop ax
%endif
    jmp print_char

identity:
    sys SYS_IDENTITY
    shl ax, 3
    mov di, U(account_table)
    add di, ax
    mov si, [di]
    ret

%ifndef CF_COMMAND_OVERLAYS
cmd_uptime:
    mov bx, 2
    sys SYS_W
    ret
%endif

%ifndef CF_COMMAND_OVERLAYS
spin_command_code
%endif

cmd_jobs:
    sys SYS_JOBS
    ret

%ifndef CF_COMMAND_OVERLAYS
%include "kill-user.inc"
%endif

cmd_stop:
    mov dx, JOB_STOP
    jmp do_jobctl
cmd_bg:
    mov dx, JOB_CONT
do_jobctl:
    call job_pid
    jc worker_error
    sys SYS_JOBCTL
    cmp ax, -1
    je worker_error
    ret

cmd_fg:
    call job_pid
    jc worker_error
    mov dx, JOB_CONT
    sys SYS_JOBCTL
    jmp foreground

%ifndef CF_COMMAND_OVERLAYS
cmd_wait:
    call job_pid
    jc worker_error
    jmp foreground
%endif

job_pid:
%ifdef CF_COMMAND_OVERLAYS
    push dx
    call shell_path_operand
    pop dx
    jc .bad
%endif
    cmp byte [si], '%'
    jne .begin
    inc si
.begin:
    xor bx, bx
    cmp byte [si], 0
    je .done
    call decimal_argument
    jc .bad
    cmp ax, PROC_COUNT
    ja .bad
    xchg ax, bx
.done:
    clc
    ret
.bad:
    stc
    ret

foreground:
%ifdef CF_COMMAND_OVERLAYS
    xor cx, cx
%endif
    sys SYS_WAIT
    cmp ax, -3
    je worker_error
    cmp ax, -2
    je .stopped
    cmp ax, -1
    jne .done
    push bx
    sys SYS_READ
    pop bx
    test al, al
    jz .yield
    cmp byte [U(after_cr)], 0
    je .key
    mov byte [U(after_cr)], 0
    cmp al, 10
    je .yield
.key:
    cmp al, 3
    je .interrupt
    cmp al, 26
    je .stop
    xor ah, ah
    mov dx, ax
%ifdef CF_COMMAND_OVERLAYS
    ; The first pipeline stage owns the original standard input.
    push bx
    mov ax, [U(native_pipe_pid)]
    test ax, ax
    jle .feed
    xchg ax, bx
.feed:
%endif
    sys SYS_TTY_FEED
%ifdef CF_COMMAND_OVERLAYS
    pop bx
    cmp al, 3
    je .interrupt
%endif
.yield:
%ifdef CF_COMMAND_OVERLAYS
    sys SYS_TTY_PAUSE
%else
    sys SYS_YIELD
%endif
    jmp foreground
.interrupt:
%ifdef CF_COMMAND_OVERLAYS
    mov byte [U(script_stop)], 1
    mov dx, JOB_TTY_INT
%else
    mov dx, JOB_INT
%endif
    jmp short .signal
.stop:
    mov dx, JOB_STOP
.signal:
%ifdef CF_COMMAND_OVERLAYS
    mov ax, [U(native_pipe_pid)]
    test ax, ax
    jle .single
    push bx
    push dx
    mov bx, ax
    sys SYS_JOBCTL
    pop dx
    pop bx
.single:
%endif
    sys SYS_JOBCTL
    jmp foreground
.stopped:
    say job_stopped
    mov ax, 148
.done:
wait_refresh:
    ; A worker may have changed either pool before a later pipeline stage
    ; or redirection uses it. Keep any edits this shell has not committed.
    push ax
    cmp byte [U(tmp_dirty)], 0
    jne .home
    sys SYS_TMP_READ
    mov [U(tmp_revision)], ax
.home:
    cmp byte [U(home_dirty)], 0
    jne .status
    xor cx, cx
    sys SYS_HOME_IO
    mov [U(home_copy_revision)], ax
.status:
    pop ax
    ret

announce_job:
%ifdef CF_COMMAND_OVERLAYS
    mov [U(last_background_pid)], bx
%endif
    push bx
    say spin_started
    pop ax
    call print_number
    jmp print_newline_ok

%ifndef CF_COMMAND_OVERLAYS
worker_error:
    say worker_msg
    mov ax, 1
    ret
%endif

%ifndef CF_COMMAND_OVERLAYS
cmd_who:
    sys SYS_WHO
    ret
%endif
cmd_dmesg:
    sys SYS_DMESG
    ret
%ifndef CF_COMMAND_OVERLAYS
%include "netstat-user.inc"
%endif

cmd_fault:
    sys SYS_FAULT
    ret

cmd_exit:
%ifdef CF_COMMAND_OVERLAYS
    test byte [U(script_active)], 1
    jz cmd_exit_session
    jmp script_exit_status
%else
    cmp byte [U(script_active)], 0
    je cmd_exit_session
    mov byte [U(script_stop)], 1
    jmp ok
%endif
cmd_exit_session:
    sys SYS_TTY
    or ax, ax
    jz .console
    say bye
    sys SYS_LOGOUT
.console:
%ifdef CF_COMMAND_OVERLAYS
    jmp console_logout_error
%else
    say console_msg
    mov ax, 1
    ret
%endif

%include "files.inc"
%include "fat-user.inc"
%ifdef CF_ROOT
%include "spool-user.inc"
%endif
%include "pipeline.inc"
%include "source-tools.inc"
%include "utilities.inc"
%include "nettools.inc"
%include "extras.inc"
%include "status.inc"
%ifndef CF_COMMAND_OVERLAYS
%include "process-user.inc"
%endif
%include "termtools.inc"
%ifdef CF_COMMAND_OVERLAYS
%include "overlay-entry.inc"
%else
%include "find.inc"
%include "editor.inc"
%include "screenedit.inc"
%ifdef SHELL_FULL
%include "browse.inc"
%endif
%endif
%ifdef SHELL_FULL
%include "shell-path.inc"
%endif
%include "build.inc"
%include "native-save.inc"
%ifdef CF_COMMAND_OVERLAYS
%include "substitute.inc"
%endif
%include "texttools.inc"

%ifndef CF_COMMAND_OVERLAYS
%include "run-volatile.inc"
%endif

cmd_runfile:
%ifdef CF_COMMAND_OVERLAYS
    call shell_path_word
    jc native_arguments_error
    mov bx, si
    mov si, dx
    mov [U(native_name)], si
%else
    mov [U(native_name)], si
    call split_argument
    jnc .arguments
    mov bx, U(empty_string)
.arguments:
%endif
run_native_path:
%ifdef CF_COMMAND_OVERLAYS
    call spool_query_exec
    cmp ax, SPOOL_EXEC_DENY
    je native_exec_denied
%endif
%ifdef CF_EXTENDED_IO
    mov word [U(native_cf_record)], 0
%endif
    push bx
    call native_open_file
    jc .missing
    cmp cx, EXEC_HEADER
    jb .missing
    cmp word [si], EXEC_MAGIC
    jne .missing
    mov dx, si
    pop si
    call skip_spaces
    jmp start_program
.missing:
%ifdef CF_COMMAND_OVERLAYS
    pop cx
    mov si, [U(native_name)]
    push cx
    call script_check_shebang
    pop cx
    test ax, ax
    jnz file_error
    jmp cmd_shell_exec
%else
    pop bx
    jmp file_error
%endif

%ifdef CF_EXTENDED_IO
; Large CF executables use the compiler's input space. Small consumers
; continue to use the ordinary root buffer and its original size limit.
native_open_file:
    push si
    call open_file
    jc .disk
    pop di
    ret
.disk:
    pop si
    call resolve_path
    jnc .resolved
    ret
.resolved:
%ifdef CF_COMMAND_OVERLAYS
    call fat_stat
    jc .spool
    cmp ax, FS_FAT
    jne .missing
    cmp word [U(fat_length)+2], 0
    jne .missing
    cmp cx, EXEC_IMAGE_MAX
    ja .large_file
    jmp short .read
.spool:
%endif
    call spool_stat
%ifdef CF_COMMAND_OVERLAYS
    jc .source
%else
    jc .done
%endif
    test ax, ax
    jz .missing
    cmp cx, EXEC_IMAGE_MAX
%ifdef CF_COMMAND_OVERLAYS
    ja .large_file
%else
    ja .missing
%endif
    mov [U(native_cf_record)], ax
    mov [U(native_cf_cookie)], dx
%ifdef CF_COMMAND_OVERLAYS
    jmp short .read
.source:
    call source_find
    jc .done
    cmp byte [U(src_record)], FS_EXECUTABLE
    jne .missing
    mov cx, [U(src_record)+SRC_LENGTH]
    cmp cx, EXEC_IMAGE_MAX
    ja .large_file
    or bx, EXEC_SOURCE_BACKING
    mov [U(native_cf_record)], bx
.read:
%endif
    mov di, U(cc_source)
    mov cx, EXEC_IMAGE_MAX
    call read_small_file
    mov si, U(cc_source)
    ret
%ifdef CF_COMMAND_OVERLAYS
.large_file:
    call stream_open
    jc .done
    mov bx, EXEC_HEADER
    ; A header may span two chunks. Assemble it beyond the read buffer
    ; and keep it intact while start_program packs the arguments.
    mov di, U(root_buffer_a)+512
    call stream_read_prefix_at
    jc .done
    test bx, bx
    jnz .missing
    cmp word [si+6], EXEC_HEAP_TAG
    je .done
%endif
.missing:
    stc
.done:
    ret
%else
native_open_file equ open_file
%endif

; Search a bare command in the configured path or the caller's private bin.
%ifdef CF_COMMAND_OVERLAYS
exec_lookup_script:
    mov al, 1
    jmp short exec_lookup.mode
%endif
exec_lookup:
%ifdef CF_COMMAND_OVERLAYS
    xor al, al
.mode:
    mov [U(exec_path_scripts)], al
%endif
%ifdef SHELL_FULL
    cmp byte [U(exec_path_set)], 0
    jne path_exec_lookup
%endif
    push si
    call identity
    mov si, [di+2]
    mov di, U(exec_lookup_path)
    call copy_string
    dec di
    mov si, U(home_exec_suffix)
    call copy_string
    dec di
    pop si
.name:
    mov al, [si]
    cmp al, ' '
    jbe .resolve
    cmp al, '/'
    je .missing
    cmp di, U(exec_lookup_path)+FILE_NAME-1
    jae .missing
    movsb
    jmp .name
.resolve:
    mov [U(exec_lookup_args)], si
    mov byte [di], 0
    mov si, U(exec_lookup_path)
    call lookup_ram
    jc .missing
    cmp byte [di+FILE_KIND], FS_EXECUTABLE
    jne .missing
    mov cx, [di+FILE_LENGTH]
    lea si, [di+FILE_DATA]
    jmp exec_lookup_image
.missing:
    stc
    ret

exec_lookup_image:
    cmp cx, EXEC_HEADER
    jb .missing
    cmp word [si], EXEC_MAGIC
    jne .missing
    call native_abi_match
    jne .missing
%ifdef CF_COMMAND_OVERLAYS
    xor ax, ax
%else
    clc
%endif
    ret
.missing:
    stc
    ret

start_program:
%ifndef CF_COMMAND_OVERLAYS
    mov di, U(flag_background)
    call same
    jne .foreground
    cmp word [U(pipe_stage)], 0
    jne pipeline_syntax
    cmp word [U(redirect_path)], 0
    jne pipeline_syntax
    mov si, U(empty_string)
    push byte 1
    jmp .spawn
%endif
.foreground:
    push byte 0
.spawn:
    ; Native programs see file edits from earlier commands in a script.
    pusha
    xor ax, ax
    call commit_files
    test ax, ax
    jz .files_ready
    popa
    add sp, 2
    mov ax, 1
    ret
.files_ready:
    popa
    push cx
    push dx
    call pack_native_args
    pop dx
    pop cx
%ifdef CF_COMMAND_OVERLAYS
    jnc .args_ready
    pop ax
    jmp native_arguments_error
.args_ready:
    test bx, bx
    jz .launch
    cmp word [U(pipe_stage)], 0
    jne .background_syntax
    cmp word [U(redirect_path)], 0
    je .background
.background_syntax:
    pop ax
    jmp pipeline_syntax
.background:
    pop ax
    push byte 1
.launch:
%else
    jc .bad
%endif
    mov bx, U(native_launch)
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [U(stderr_to_null)], 0
    je .stderr_ready
    or byte [bx+EXEC_LAUNCH_FLAGS], EXEC_LAUNCH_QUIET
.stderr_ready:
    mov al, [U(stderr_descriptor)]
    mov [bx+EXEC_LAUNCH_ERROR_FD], al
    mov al, [U(stdout_descriptor)]  ; Stored in the worker launch flag position.
    or [bx+EXEC_LAUNCH_FLAGS], al
    test dx, dx
    jz .prepare_input
    mov si, dx
    cmp word [si+6], EXEC_HEAP_TAG
    jne .prepare_input
    ; The kernel opens the executable by absolute path. Preserve it in
    ; a separate buffer because resolving input can reuse path_buf.
    pusha
    mov si, [U(native_name)]
    call resolve_path
    jnc .path_ready
    popa
    pop ax
    jmp file_error
.path_ready:
    mov di, U(exec_lookup_path)
    call copy_string
    popa
    mov dx, U(exec_lookup_path)
    or byte [bx+EXEC_LAUNCH_FLAGS], EXEC_LAUNCH_PATH
.prepare_input:
    xor ax, ax
    mov [bx+EXEC_LAUNCH_INPUT], ax
    mov ax, [U(input_disk_path)]
    test ax, ax
    jz .input_ready
    cmp ax, U(descriptor_input_name)
    je .existing_input
    cmp ax, U(pipe_disk_name)
    jne .resolve_input
    mov ax, EXEC_INPUT_PIPE
    jmp .bind_input
.existing_input:
    mov ax, [U(input_redirect_path)]
.bind_input:
    mov [bx+EXEC_LAUNCH_INPUT], ax
    jmp .input_ready
.resolve_input:
    pusha
    mov si, [U(input_disk_path)]
    call resolve_path
    popa
    jc .input_error
    mov word [bx+EXEC_LAUNCH_INPUT], U(path_buf)
.input_ready:
%endif
    mov word [bx], -1
    cmp byte [U(pipe_input_active)], 0
    je .start
    mov ax, [U(pipe_length)]
    mov [bx], ax
.start:
    mov word [bx+2], U(pipe_input)
%ifdef CF_EXTENDED_IO
    xor si, si
    cmp dx, U(root_buffer_a)
    je .disk
    cmp dx, U(cc_source)
    jne .exec
.disk:
    mov si, [U(native_cf_record)]
    mov di, [U(native_cf_cookie)]
.exec:
%endif
    sys SYS_EXEC
    cmp ax, -1
    je .no_slot
%ifdef CF_COMMAND_OVERLAYS
    cmp ax, -2
    je .input_error
%endif
    mov bx, ax
    pop ax
%ifdef CF_COMMAND_OVERLAYS
    cmp word [U(native_pipe_pid)], -1
    jne .foreground_mode
    mov [U(native_pipe_pid)], bx
    jmp ok
.foreground_mode:
%endif
    test ax, ax
    jnz announce_job
    jmp foreground
.no_slot:
    pop ax
    jmp worker_error
%ifdef CF_COMMAND_OVERLAYS
.input_error:
    pop ax
    jmp file_error
%else
.bad:
    pop ax
native_arguments_error:
    say exec_usage
    mov ax, 1
    ret
%endif

pack_native_args:
    push si
    mov di, U(native_args)
    mov cx, EXEC_SHELL_ARG_BYTES
    xor al, al
    rep stosb
    mov di, U(native_args)
    mov si, [U(native_name)]
%ifdef CF_EXTENDED_IO
    xor dx, dx                   ; preserve spaces in the executable path
%endif
    call .copy_word
    pop si
    jc .full
    mov cx, EXEC_ARG_COUNT-1
.next:
    call skip_spaces
%ifdef CF_COMMAND_OVERLAYS
    je .packed
    cmp byte [si], '&'
    jne .check_count
    mov bx, si
    inc si
    call skip_spaces
    je .background
    mov si, bx
.check_count:
%else
    je .done
%endif
    jcxz .full
%ifdef CF_COMMAND_OVERLAYS
    xor dx, dx
.argument:
    call shell_arg_byte
    jc .full
    jz .end_argument
    cmp di, U(native_args)+EXEC_SHELL_ARG_BYTES-1
    jae .full
    stosb
    jmp .argument
.end_argument:
    cmp di, U(native_args)+EXEC_SHELL_ARG_BYTES
    jae .full
    inc di
%else
%ifdef CF_EXTENDED_IO
    mov dl, ' '
%endif
    call .copy_word
    jc .full
%endif
    dec cx
    jmp .next
%ifdef CF_COMMAND_OVERLAYS
.packed:
    xor bx, bx
    jmp .argc
.background:
    mov bx, EXEC_LAUNCH_BACKGROUND
.argc:
    mov ax, EXEC_ARG_COUNT
    sub ax, cx
    mov ah, bl                 ; high byte marks a background launch
    mov [U(native_launch)+EXEC_LAUNCH_ARGC], ax
    clc
    ret
%endif
.copy_word:
%ifdef CF_EXTENDED_IO
    cmp byte [si], dl
%else
    cmp byte [si], ' '
%endif
    jbe .terminate
    cmp di, U(native_args)+EXEC_SHELL_ARG_BYTES-2
    jae .full
    movsb
    jmp .copy_word
.terminate:
    inc di
.done:
    clc
    ret
.full:
    stc
    ret

native_name dw 0
exec_lookup_args dw 0
%ifndef CF_COMMAND_OVERLAYS
home_exec_suffix db "/bin/",0
%endif
exec_lookup_path equ man_path
pipe_input_active db 0
%ifdef CF_COMMAND_OVERLAYS
last_background_pid dw 0
%include "cc-error-text.inc"
%else
exec_usage db "sh: too many arguments or argument text too long",13,10,0
%endif
empty_string db 0

native_abi_match:
%ifdef CF_COMMAND_OVERLAYS
    cmp word [si+6], EXEC_HEAP_TAG
    je .done
    cmp word [si+6], EXEC_TAG
.done:
    ret
%else
    cmp word [si+6], EXEC_TAG
    je .done
%ifdef CF_EXTENDED_IO
    cmp word [si+6], EXEC_PREVIOUS_TAG
    je .done
%endif
    cmp word [si+6], EXEC_LEGACY_TAG
.done:
    ret
%endif

fault_image:
    cli                        ; traps when executed at CPL 3
    jmp $

%ifndef CF_COMMAND_OVERLAYS
%include "cc.inc"
%endif

%ifdef NATIVE_RESIDENT
%ifdef NATIVE_SHELL_NET
%include "net/rootfs-resident.inc"
%else
%include "rootfs-resident.inc"
%endif
%elifdef CF_ROOT
%include "rootfs-cf.inc"
%else
%include "rootfs.inc"
%endif

%include "base.inc"

%ifdef CF_COMMAND_OVERLAYS
login_banner db 13,10,"286BSD/i286 ",0
meminfo_summary_option db "-s",0
%else
login_banner db 13,10,"286BSD/i286 (at286) ",0
%endif
login_prompt db "login: ",0
login_failed db "Login incorrect",13,10,0
prompt_text db "at286% ",0
%ifndef CF_COMMAND_OVERLAYS
uname_data
%endif
%ifndef CF_COMMAND_OVERLAYS
tty_prefix db "/dev/",0
%endif
%ifdef NO_NIC
tty_virtual db "ttyv",0
%else
tty_console db "ttyv0",0
tty_network db "ttyp",0
%endif
account_table:
    dw U(account_root),U(home_root),0,0
    dw U(account_root),U(home_root),0,0
    dw U(account_guest),U(home_guest),GUEST_UID,GUEST_GID
    dw U(account_games),U(home_games),GAMES_UID,GAMES_GID
    dw U(account_operator),U(home_operator),OPERATOR_UID,OPERATOR_GID
account_table_end:
%ifndef CF_COMMAND_OVERLAYS
home_root db '/'
account_root db "root",0
home_guest db "/home/"
account_guest db "guest",0
home_games db "/home/"
account_games db "games",0
home_operator db "/home/"
account_operator db "operator",0
%endif
job_stopped db "^Z",13,10,"Stopped",13,10,0
flag_background db "&",0
spin_started db "started PID ",0
%ifndef CF_COMMAND_OVERLAYS
worker_msg db "sh: no such job or no free process slot",13,10,0
%endif
bye db "logout",13,10,0
%ifndef CF_COMMAND_OVERLAYS
console_msg db "console login is always available",13,10,0
%endif
%ifndef CF_COMMAND_OVERLAYS
unknown_msg db "sh: command not found",13,10,0
%endif
newline db 13,10,0
erased db 8,32,8,0
%ifndef CF_COMMAND_OVERLAYS
status_arg db "$?",0
%endif
one_char db 0
after_cr db 0
last_status dw 0
executable_ready db 0
executable_length dw 0
%ifdef SELFTEST_BOOT
%include "boot-selftest.inc"
%endif
user_image_end:

; The loader zeroes these per-process arenas. They occupy address-space
; offsets without putting thousands of zero bytes in the DOS load image.
exec_tag_code equ (W(worker_text)*13) ^ (W(lib_puts)*29)
EXEC_TAG equ (EXEC_ABI ^ exec_tag_code ^ W(worker_argc)) & 0xffff
rootfs_files equ user_image_end
%ifdef CF_COMMAND_OVERLAYS
root_buffer_a equ shell_overlay_end
%else
root_buffer_a equ rootfs_files+ROOTFS_BYTES
%endif
%macro shell_cc_workspace 0
cc_macros equ native_launch
%ifdef CF_COMMAND_OVERLAYS
cc_macro_ident equ cc_macros+CC_MACRO_STORAGE
cc_macro_end equ cc_macro_ident+CC_MACRO_NAME_BYTES
; Switch emission starts after the last header read.
cc_switch_tables equ root_buffer_a
%else
cc_macro_ident equ cc_ident
cc_switch_tables equ cc_macros+CC_MACRO_SLOTS*CC_MACRO_RECORD_BYTES
%endif
%endmacro

%macro shell_workspace 0
executable equ root_buffer_a+root_buffer_bytes
literal_buffer equ executable+CC_TEXT_BYTES
executable_end equ literal_buffer+FILE_CAPACITY+1
files equ executable_end
tmp_files equ files+FILE_COUNT*FILE_SIZE
files_end equ tmp_files+SHARED_SIZE
history_data equ files_end
%ifdef CF_COMMAND_OVERLAYS
; Put the PATH in the reclaimed history space to keep workspace offsets fixed.
exec_path equ history_data+HISTORY_BYTES
eval_buffer equ exec_path+EXEC_PATH_BYTES
capture_output equ eval_buffer+LINE_MAX+1
%else
capture_output equ history_data+HISTORY_BYTES
%endif
pipe_input equ capture_output+(PIPE_CAPACITY)
sort_table equ pipe_input+(PIPE_CAPACITY+1)
; These commands and the line editor reuse one temporary work area.
tr_from equ sort_table
tr_to equ tr_from+(128)
crc_chunk equ sort_table
asm_line equ sort_table
asm_output equ asm_line+ASM_LINE_BYTES
uu_chunk equ sort_table
history_draft equ sort_table
terminal_name equ sort_table
; The make queue and one rule each use at most LINE_MAX+1 bytes. Keep
; both alongside one source record so the compiler can load disk files.
world_queue equ sort_table
make_rule_text equ world_queue+(LINE_MAX+1)
src_record equ make_rule_text+(LINE_MAX+1)
script_body equ src_record+SRC_RECORD
make_manifest_buffer equ script_body+(FILE_CAPACITY+1)
line equ make_manifest_buffer+(MAKE_MANIFEST_MAX+1)
cc_source equ line+(LINE_MAX+1)
%ifndef CF_COMMAND_OVERLAYS
asm_symbols equ cc_source+FILE_CAPACITY+1
%endif
tftp_request_area equ cc_source+FILE_CAPACITY+1
native_launch equ cc_source+CC_SOURCE_MAX+1
native_args equ native_launch+EXEC_LAUNCH_HEADER
shell_cc_workspace
; The editor and the C compiler cannot run at the same time in one shell.
ed_buffer equ cc_source
ed_path equ ed_buffer+ED_BUFFER_CAPACITY+1
ed_chunk equ ed_path+FILE_NAME
%ifdef CF_COMMAND_OVERLAYS
; Native launch and compilation share the scratch space before make's arguments.
build_args equ cc_macro_end
; sed can use the idle launch area without touching make's live arguments.
; The language overlay can use the end of the inactive C source buffer.
var_input equ native_launch-(LINE_MAX+1)
long_eval_line equ cc_source
long_sed_line equ native_launch
long_sed_limit equ build_args-1
%if CC_MACRO_STORAGE+CC_MACRO_NAME_BYTES < EXEC_LAUNCH_BYTES
    %error Native launch overlaps make arguments
%endif
shell_expanded equ build_args+LINE_MAX+1
shell_vars_used equ shell_expanded+LINE_MAX+1
shell_vars equ shell_vars_used+2
system_path_buf equ shell_vars+SHELL_VAR_BYTES
script_chunk_stream equ system_path_buf+FILE_NAME
script_line_stream equ script_chunk_stream+2*STREAM_STATE_WORDS
script_loop_parent equ script_line_stream+SCRIPT_POS_BYTES
script_loop_fd equ script_loop_parent+2
script_loop_next equ script_loop_fd+2
script_loop_end equ script_loop_next+2
script_loop_inline equ script_loop_end+2
script_loop_stream equ script_loop_inline+2
script_loop_skip equ script_loop_stream+2*STREAM_STATE_WORDS
script_loop_index equ script_loop_skip+2
script_loop_cr equ script_loop_index+2
script_loop_lineno equ script_loop_cr+1
script_loop_words equ script_loop_stream+SCRIPT_POS_BYTES
script_loop_name equ script_loop_words+SCRIPT_LOOP_WORD_BYTES
script_chunk_origin_skip equ script_loop_name+SCRIPT_LOOP_NAME_BYTES
previous_cwd equ script_chunk_origin_skip+2
script_arg_reserved equ previous_cwd+FILE_NAME
dot_argument_frames equ script_arg_reserved+2
shell_end equ dot_argument_frames+2
%else
shell_end equ native_args+EXEC_SHELL_ARG_BYTES
%endif
%if ED_BUFFER_CAPACITY+1+FILE_NAME+edit_row_bytes+edit_state_bytes > CC_SOURCE_MAX+1+EXEC_LAUNCH_BYTES
    %error Editor scratch exceeds shell workspace
%endif
%endmacro

