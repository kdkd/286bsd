%define file_target_path man_path

%ifndef CF_COMMAND_OVERLAYS
    %define SYSTEM_FILE_KEY 4
    %define SYSTEM_FILE_LENGTH 6
%endif

%include "system-entry.inc"

%macro system_size 1
%ifdef CF_COMMAND_OVERLAYS
    push di
    mov di, %1
    call system_payload_size
    pop di
%else
    mov cx, [%1+SYSTEM_FILE_LENGTH]
%endif
%endmacro

init_home:
    call identity
    mov si, [di+2]
    mov di, U(cwd_path)
    jmp copy_string

%include "file-shell-commands.inc"
%ifndef CF_COMMAND_OVERLAYS
cwd_command_code
%endif

%ifdef CF_COMMAND_OVERLAYS
ls_list:
    mov byte [U(ls_is_directory)], 0
    mov word [U(ls_date)], 0
%else
cmd_ls:
    mov byte [U(long_listing)], 0
    cmp word [si], 0x6c2d
    jne .resolve
    cmp byte [si+2], ' '
    ja .resolve
    add si, 2
    call skip_spaces
    mov byte [U(long_listing)], 1
.resolve:
%endif
    call resolve_path
    jc ls_scan_error
%ifdef CF_ROOT
%ifdef CF_COMMAND_OVERLAYS
    call spool_is_usr_root
    je .check_fat
%endif
    call spool_stat
    jnc spool_ls
%ifdef CF_COMMAND_OVERLAYS
.check_fat:
    mov cx, FAT_MTIME
    call fat_stat_options
%else
    call fat_stat
%endif
    jnc fat_list
%endif
    call lookup_directory
    jnc .directory
    call lookup_system
    jnc .system_file
    call lookup_ram
    jc .local_program
    xor dx, dx
    mov dl, [di+FILE_KIND]
    mov cx, [di+FILE_LENGTH]
    jmp show_entry
.local_program:
    push si
    call open_resolved
    pop si
    jnc .volatile_program
    call source_find
    jc ls_scan_error
    xor dx, dx
    mov dl, [U(src_record)]
    mov cx, [U(src_record)+SRC_LENGTH]
    jmp show_entry
.volatile_program:
    mov dx, FS_COMMAND
    jmp show_entry
.system_file:
    system_kind di
    system_size di
    call kernel_entry_size
    jc ls_scan_error
    jmp show_entry
.directory:
%ifdef CF_COMMAND_OVERLAYS
    call ls_directory_mode
    jnz ls_report_directory
%endif
    call source_find
    jnc source_ls
    call lookup_system
    jnc .static_children
    call lookup_ram
    jc source_ls
.static_children:
%ifdef CF_COMMAND_OVERLAYS
    mov bx, SYSTEM_FILE_TAG
%else
    mov bx, U(system_files)
%endif
.system:
%ifdef CF_COMMAND_OVERLAYS
    call system_entry_word
    mov si, ax
%else
    mov si, [bx]
%endif
    test si, si
    jz .ram_start
    system_kind bx
    system_path si
    call ls_child_path
    jc .next_system
    system_size bx
    call kernel_entry_size
    jc .next_system
    call show_entry
.next_system:
%ifdef CF_COMMAND_OVERLAYS
    call next_system_entry
%else
    add bx, 8
%endif
    jmp .system
.ram_start:
%ifdef CF_ROOT
    mov si, U(fat_root_path)
    call fat_stat
    jc .spool_root
    call ls_child_path
    jc .spool_root
    mov dx, FS_DIR
    xor cx, cx
    call show_entry
.spool_root:
    cmp word [U(path_buf)], '/'
    jne .ram_entries
    mov si, U(spool_root_path)
    call spool_stat
    jc .ram_entries
    inc si
    mov dx, FS_DIR
    xor cx, cx
    call show_entry
.ram_entries:
%endif
    mov bx, U(files)
.ram:
    cmp byte [bx], 0
    je .next
    mov si, bx
    xor dx, dx
    mov dl, [bx+FILE_KIND]
    mov cx, [bx+FILE_LENGTH]
    call ls_child
.next:
    add bx, FILE_SIZE
    cmp bx, U(files_end)
    jb .ram
    cmp byte [U(executable_ready)], 0
    je .usr
    mov si, U(executable_directory)
    mov di, U(path_buf)
    call same
    jne .usr
    mov si, U(binary_name)
    mov cx, [U(executable_length)]
    mov dx, FS_COMMAND
    call show_entry
.usr:
%ifdef CF_COMMAND_OVERLAYS
    mov si, U(path_buf)
    call spool_is_usr_root
    jne ok
    call spool_stat
    jc ok
    jmp spool_ls.directory
%else
    jmp ok
%endif

%ifdef CF_COMMAND_OVERLAYS
ls_scan_error:
    mov ax, 1
    ret

ls_directory_mode:
    mov byte [U(ls_is_directory)], 1
    cmp byte [U(ls_directory_only)], 0
    ret

ls_report_directory:
    mov dx, FS_DIR
    xor cx, cx
    jmp show_entry
%else
ls_scan_error equ file_error
%endif

kernel_entry_size:
    cmp dx, FS_KERNEL
    jne .bootstrap
    sys SYS_KERNEL_SIZE
    jmp .size
.bootstrap:
    cmp dx, FS_BOOTSTRAP
    jne .ok
    sys SYS_BOOT_SIZE
.size:
    cmp ax, -1
    je .missing
    mov cx, ax
.ok:
    clc
    ret
.missing:
    stc
    ret

ls_child:
    call ls_child_path
    jc .skip
    jmp show_entry
.skip:
    ret

ls_child_path:
    mov di, U(path_buf)
    cmp word [di], '/'
    je .root
.prefix:
    mov al, [di]
    test al, al
    jz .boundary
    cmp al, [si]
    jne .skip
    inc di
    inc si
    jmp .prefix
.boundary:
    cmp byte [si], '/'
    jne .skip
.root:
    inc si
    cmp byte [si], 0
    je .skip
    mov di, si
.remainder:
    mov al, [di]
    cmp al, '/'
    je .skip
    inc di
    test al, al
    jnz .remainder
    clc
    ret
.skip:
    stc
    ret

show_entry:
%ifdef SHELL_FULL
    cmp word [U(listing_consumer)], 0
    je .ordinary
    xor ax, ax
    jmp [U(listing_consumer)]
.ordinary:
%endif
    pusha
%ifndef CF_COMMAND_OVERLAYS
    push si
    cmp byte [U(long_listing)], 0
    je .name
    push cx
    mov si, U(mode_text)
    cmp dx, FS_DIR
    jne .regular
    mov si, U(mode_dir)
    jmp .mode
.regular:
    cmp dx, FS_COMMAND
    je .command_mode
    cmp dx, FS_EXECUTABLE
    je .command_mode
    cmp dx, FS_SOURCE
    jne .mode
    mov si, U(mode_readonly)
    jmp .mode
.command_mode:
    mov si, U(mode_command)
.mode:
    call print
    pop ax
    call print_number
    mov al, ' '
    call print_char
.name:
    pop si
%endif
    call print
    call print_newline
    popa
    xor ax, ax
    ret

cmd_cat:
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [si], '-'
    jne .path
    cmp byte [si+1], ' '
    ja cmd_cat_format
.path:
    push si
.scan:
    lodsb
    test al, al
    jz .single
    cmp al, ' '
    ja .scan
    pop si
    jmp cmd_cat_format
.single:
    pop si
    call shell_path_operand
    jc file_error
cmd_cat_raw:
    call disk_input_operand
%endif
    cmp byte [si], 0
    je .ordinary_path
    mov di, U(pipe_name)
    call same
    je .ordinary_path
    call resolve_path
    jc file_error
    mov di, U(syslog_path)
    call same
    jne .ordinary
    xor bx, bx
    sys SYS_SYSLOG
    ret
.ordinary_path:
    call open_file
    jmp .output
.ordinary:
    push si
    call open_resolved
    jnc .local
    pop si
    call stream_open
    jc file_error
    jmp stream_cat
.local:
    add sp, 2
.output:
    jc file_error
    mov dx, si
    call write_span
    jmp ok

; DS:SI data and CX length. Includes zeros for binaries.
open_file:
    cmp byte [si], 0
    je .pipe
    mov di, U(pipe_name)
    call same
    jne .path
.pipe:
    cmp byte [U(pipe_input_active)], 0
    je open_resolved.missing
    mov si, U(pipe_input)
    mov cx, [U(pipe_length)]
    clc
    ret
.path:
    call resolve_path
    jc open_resolved.missing
open_resolved:
    call lookup_ram
    jc .system
    cmp byte [di+FILE_KIND], FS_DIR
    je .missing
    lea si, [di+FILE_DATA]
    mov cx, [di+FILE_LENGTH]
    clc
    ret
.system:
%ifdef CF_ROOT
    push bx
    push dx
    call fat_open_small
    jnc .disk_result
    call spool_open_small
.disk_result:
    pop dx
    pop bx
    jnc .buffered
%endif
    call lookup_system
    jc .executable
%ifdef CF_COMMAND_OVERLAYS
    cmp di, SYSTEM_FILE_TAG
    jae .disk
%else
    cmp word [di+2], FS_ROOT_TEXT
    je .disk
    cmp word [di+2], FS_TEXT
    je .text
    cmp word [di+2], FS_BINARY
    je .disk
%endif
    mov di, U(null_path)
    call same
    jne .missing
    xor cx, cx
    clc
    ret
%ifndef CF_COMMAND_OVERLAYS
.text:
    mov si, [di+4]
    mov cx, [di+6]
    clc
    ret
%endif
.disk:
    push bx
    push dx
%ifdef CF_COMMAND_OVERLAYS
    call system_file_key
%else
    mov bx, [di+SYSTEM_FILE_KEY]
%endif
    mov dx, U(root_buffer_a)
    sys SYS_ROOT_READ
    cmp ax, -1
    je .disk_done
    mov si, dx
    mov cx, ax
.disk_done:
    pop dx
    pop bx
    cmp ax, -1
    je .missing
    clc
%ifdef CF_ROOT
.buffered:
%endif
    ret
.executable:
    cmp byte [U(executable_ready)], 0
    je .missing
    push si
    mov di, U(executable_directory)
    call match_child
    jc .no_program
    mov di, U(binary_name)
    call same
    jne .no_program
    pop si
    mov si, U(executable)
    mov cx, [U(executable_length)]
    clc
    ret
.no_program:
    pop si
.missing:
    stc
    ret

write_span:
    jcxz .done
.loop:
    mov bx, cx
    cmp bx, 255
    jbe .write
    mov bx, 255
.write:
    sub cx, bx
    call write_bytes
    jcxz .done
    jmp .loop
.done:
    ret

%ifndef CF_COMMAND_OVERLAYS
%include "wc.inc"
%endif

%ifndef CF_COMMAND_OVERLAYS
line_write_code
%endif

%ifndef CF_COMMAND_OVERLAYS
cmd_mkdir:
%endif
mkdir_basic:
    call resolve_path
    jc write_error
mkdir_resolved:
%ifdef CF_ROOT
    mov cx, SPOOL_MKDIR
    call spool_directory_edit
    jnc spool_path_result
%endif
    call new_record
    jc write_error
    call mark_file_changed
    mov byte [di+FILE_KIND], FS_DIR
    jmp ok

%ifndef CF_COMMAND_OVERLAYS
%include "remove.inc"
%endif

%ifndef CF_COMMAND_OVERLAYS
%include "copy-files.inc"
%endif

update_file:
    call resolve_path
    jc .error
    call lookup_ram
    jc new_record
    cmp byte [di+FILE_KIND], FS_DIR
    je .error
    clc
    ret
.error:
    stc
    ret

new_record:
    call lookup_ram
    jnc .error
    call check_new_path
    jc .error
    mov di, [U(file_pool)]
.free:
    cmp byte [di], 0
    je .install
    add di, FILE_SIZE
    cmp di, [U(file_pool_end)]
    jb .free
.error:
    stc
    ret
.install:
    push di
    call copy_string
    pop di
    mov word [di+FILE_KIND], 0x100 | FS_TEXT
    mov word [di+FILE_LENGTH], 0
    mov byte [di+FILE_DATA], 0
    call mark_file_changed
    clc
    ret

check_new_path:
    call lookup_system
    jnc .error
    mov word [U(file_pool)], U(files)
    mov word [U(file_pool_end)], U(tmp_files)
    mov di, U(tmp_dir)
    push si
    call match_child
    pop si
    jc .home_parent
    mov word [U(file_pool)], U(tmp_files)
    mov word [U(file_pool_end)], U(files_end)
    jmp .parent
.home_parent:
    push si
    call identity
    mov di, [di+2]
    pop si
    push si
    call match_child
    pop si
    jc .error
.parent:
    push si
    mov bx, si
    inc bx
    mov di, bx
.last_sep:
    cmp byte [bx], '/'
    jne .check_end
    mov di, bx
.check_end:
    inc bx
    cmp byte [bx], 0
    jne .last_sep
    push di
    mov byte [di], 0
    call lookup_directory
    pop di
    mov byte [di], '/'
    pop si
    ret
.error:
    stc
    ret

mark_file_changed:
    cmp di, U(tmp_files)
    jb .home
    mov byte [U(tmp_dirty)], 1
    ret
.home:
    mov byte [U(home_dirty)], 1
    ret

lookup_directory:
    push bx
    call lookup_system
    jc .ram
%ifdef CF_COMMAND_OVERLAYS
    push dx
    system_kind di
    cmp dx, FS_DIR
    pop dx
%else
    cmp word [di+2], FS_DIR
%endif
    je .found
    jmp .missing
.ram:
    call lookup_ram
    jc .source
    cmp byte [di+FILE_KIND], FS_DIR
    je .found
    jmp .missing
.source:
%ifdef CF_ROOT
    call spool_stat
    jc .fat_dir
    test ax, ax
    jz .found
    jmp .missing
.fat_dir:
    call fat_stat
    jc .source_disk
    cmp ax, FS_DIR
    je .found
    jmp .missing
.source_disk:
%endif
    call source_find
    jc .missing
    cmp byte [U(src_record)], FS_DIR
    je .found
.missing:
    pop bx
    stc
    ret
.found:
    pop bx
    clc
    ret

%ifdef CF_COMMAND_OVERLAYS
%define ROOT_PATH_CACHE_NAME_BYTES 14
%define ROOT_PATH_CACHE_ENTRY (ROOT_PATH_CACHE_NAME_BYTES+2)
%endif
lookup_system:
    push bx
%ifdef CF_COMMAND_OVERLAYS
    push dx
    mov bx, U(root_path_cache)
    call root_path_cached
    jnc .file
    add bx, ROOT_PATH_CACHE_ENTRY
    call root_path_cached
    jnc .file
    mov bx, ROOT_LOOKUP_PATH
    mov dx, si
    sys SYS_ROOT_READ
    test ax, ax
    js .nonfiles
    ; Long paths can still use the kernel catalog lookup directly.
    mov dx, ax
    mov di, si
    push cx
    mov cx, ROOT_PATH_CACHE_NAME_BYTES
    xor al, al
    repne scasb
    pop cx
    mov ax, dx
    jne .file
    push ax
    push si
    mov di, [U(root_path_cache_next)]
    add di, U(root_path_cache)
    stosw
    call copy_string
    xor word [U(root_path_cache_next)], ROOT_PATH_CACHE_ENTRY
    pop si
    pop ax
.file:
    pop dx
    or ax, SYSTEM_FILE_TAG
    mov di, ax
    pop bx
    clc
    ret
.nonfiles:
    pop dx
%endif
    mov bx, U(system_files)
.next:
    mov di, [bx]
    test di, di
    jz .missing
    system_path di
    call same
    je .found
%ifdef CF_COMMAND_OVERLAYS
    call next_system_entry
%else
    add bx, 8
%endif
    jmp .next
.found:
    mov di, bx
    pop bx
    clc
    ret
.missing:
    pop bx
    stc
    ret

%ifdef CF_COMMAND_OVERLAYS
root_path_cached:
    lea di, [bx+2]
    cmp byte [di], 0
    je .missing
    call same
    jne .missing
    mov ax, [bx]
    clc
    ret
.missing:
    stc
    ret

root_path_cache_next dw 0
root_path_cache times 2*ROOT_PATH_CACHE_ENTRY db 0

; AX holds a catalogue entry. Return a pathname in AX and preserve the scan
; registers. A prefixed path stays in the buffer until the next lookup.
system_decode_path:
    push bx
    cmp ax, SYSTEM_FILE_TAG
    jae .catalog
    mov bx, ax
    and ax, SYSTEM_PATH_MASK
    add ax, U(rootfs_files)
    test bx, SYSTEM_PATH_PREFIX
    jz .done
    push si
    push di
    mov si, ax
    xor bx, bx
    lodsb
    mov bl, al
    and bl, 0x1f
    mov di, U(system_path_buf)
    cmp bl, 0x1f               ; An encoded absolute path has no prefix.
    je .suffix
    push ax
    push si
    xor ax, ax
    mov al, [U(system_prefixes)+bx]
    add ax, U(system_manual_prefix)
    mov si, ax
    call copy_string
    dec di
    pop si
    pop ax
.suffix:
    test al, 0x80
    jz .plain
    call system_unpack_name
    jmp .manual_suffix
.plain:
    call copy_string
.manual_suffix:
    cmp bl, system_manual_suffixes_end-system_manual_suffixes
    jae .decoded
    dec di
    mov al, '.'
    stosb
    mov al, [U(system_manual_suffixes)+bx]
    mov [U(system_path_buf)+system_manual_section], al
    stosb
    mov byte [di], 0
.decoded:
    mov ax, U(system_path_buf)
    pop di
    pop si
.done:
    pop bx
    ret
.catalog:
    push dx
    and ax, SYSTEM_PATH_MASK
    shl ax, 3
    mov bx, ax
    mov dx, U(system_path_buf)
    mov byte [U(system_path_buf)], 0
    sys SYS_ROOT_READ
    mov ax, dx
    pop dx
    jmp .done

; Five-bit codes are packed low bits first, starting in the prefix byte.
; Code 31 introduces an extended code. Zero terminates the name.
system_unpack_name:
    push bx
    push cx
    push dx
    mov cx, 2
    xor ah, ah
    and al, 0x60
    shr al, 5
    mov dx, ax
.decode:
    call .code
    cmp al, 31
    je .extended
    mov bx, U(system_path_alphabet)
    jmp .emit
.extended:
    call .code
    mov bx, U(system_path_extension)
.emit:
    xlatb
    stosb
    test al, al
    jnz .decode
    pop dx
    pop cx
    pop bx
    ret
.code:
    cmp cl, 5
    jae .available
    lodsb
    xor ah, ah
    shl ax, cl
    or dx, ax
    add cl, 8
.available:
    mov ax, dx
    and al, 31
    shr dx, 5
    sub cl, 5
    ret

; A payload reference is a tagged ordinal. Other references point to
; a directory, device or command in the shell's static tables.
system_entry_word:
    mov ax, bx
    cmp ax, SYSTEM_FILE_TAG
    jae .done
    mov ax, [bx]
.done:
    ret

system_entry_kind:
    cmp dx, SYSTEM_FILE_TAG
    jae .payload
    push bx
    mov bx, dx
    mov bx, [bx]
    shr bx, SYSTEM_PATH_BITS-1
    and bx, 14
    mov dx, [U(system_kinds)+bx]
    pop bx
    ret
.payload:
    cmp dx, system_payload_binary
    mov dx, FS_ROOT_TEXT
    jb .done
    mov dx, FS_BINARY
.done:
    ret

next_system_entry:
    cmp bx, SYSTEM_FILE_TAG
    jb .table
    inc bx
    cmp bx, system_payload_end
    jb .done
    mov bx, U(system_files)
    ret
.table:
    ; The generated command table precedes the file catalogue in memory.
    cmp bx, U(system_files)
    jb .next_command
    add bx, 2
    cmp bx, U(system_files_end)
    jne .done
    mov bx, U(commands)
    jmp short .check_command
.next_command:
    add bx, COMMAND_ENTRY_BYTES
.check_command:
    cmp word [bx], 0
    je .done
    test word [bx], COMMAND_PACKED_PATH
    jz .next_command
.done:
    ret

; The kernel takes an eight-byte record offset.
system_file_key:
    mov bx, di
    sub bx, SYSTEM_FILE_TAG
    shl bx, 3
    ret

system_payload_size:
    xor cx, cx
    cmp di, SYSTEM_FILE_TAG
    jb .done
    push bx
    push dx
    call system_file_key
    xor dx, dx
    sys SYS_ROOT_READ
    mov cx, ax
    pop dx
    pop bx
.done:
    ret
%endif

lookup_ram:
    mov di, U(files)
.next:
    cmp byte [di], 0
    je .skip
    call same
    je .found
.skip:
    add di, FILE_SIZE
    cmp di, U(files_end)
    jb .next
    stc
    ret
.found:
    clc
    ret

; Given an absolute parent in DI and candidate in SI, return SI at the child.
match_child:
    cmp word [di], '/'
    je .slash
.next:
    mov al, [di]
    test al, al
    jz .slash
    cmp al, [si]
    jne .missing
    inc di
    inc si
    jmp .next
.slash:
    cmp byte [si], '/'
    jne .missing
    inc si
    cmp byte [si], 0
    je .missing
    clc
    ret
.missing:
    stc
    ret

; Canonicalize an absolute or cwd-relative path, folding //, . and ...
resolve_path:
%ifdef CF_COMMAND_OVERLAYS
    cmp si, U(pipe_disk_name)
    je .pipe
    cmp si, U(descriptor_input_name)
    je .pipe
%endif
    push bx
    push cx
    push dx
    mov di, U(path_buf)
    cmp byte [si], '/'
    je .root
    push si
    mov si, U(cwd_path)
    call copy_string
    dec di
    pop si
    jmp .component
.root:
    mov al, '/'
    stosb
.component:
    path_components U(path_buf)
    pop dx
    pop cx
    pop bx
    ret
%ifdef CF_COMMAND_OVERLAYS
.pipe:
    clc
    ret
%endif

copy_string:
    lodsb
    stosb
    test al, al
    jnz copy_string
    ret

; Split the first whitespace-delimited argument and find its remainder.
split_argument:
    mov bx, si
    cmp byte [bx], 0
    je .missing
.next:
    cmp byte [bx], 0
    je .missing
    cmp byte [bx], ' '
    je .split
    inc bx
    jmp .next
.split:
    mov byte [bx], 0
    inc bx
    clc
    ret
.missing:
    stc
    ret

file_error:
%ifdef CF_COMMAND_OVERLAYS
    mov dx, U(no_file)
    mov cx, no_file_end-no_file-1
    jmp short file_error_stderr
write_error:
    mov dx, U(not_writable)
    mov cx, not_writable_end-not_writable-1
    jmp short file_error_stderr
not_directory:
    mov dx, U(not_dir)
    mov cx, not_dir_end-not_dir-1
file_error_stderr:
    call write_stderr_span
    mov ax, 1
    ret
%else
    say no_file
    mov ax, 1
    ret
write_error:
    say not_writable
    mov ax, 1
    ret
not_directory:
    say not_dir
    mov ax, 1
    ret
%endif
print_space:
    mov al, ' '
    jmp print_char

binary_name db "a.out",0
tmp_dir db "/tmp",0
null_path db "/dev/null",0
motd_path db "/etc/motd",0
syslog_path db "/var/log/messages",0
no_file db "No such file",13,10,0
no_file_end:
not_dir db "Not a directory",13,10,0
not_dir_end:
not_writable db "Read-only, bad path, or full",13,10,0
not_writable_end:
dir_nonempty db "Directory not empty",13,10,0
mode_readonly db "-r--r--r--  ",0
mode_text db "-rw-r--r--  ",0
mode_dir db "drwxr-xr-x  ",0
mode_command db "-r-xr-xr-x  ",0
%ifdef CF_COMMAND_OVERLAYS
mode_device db "crw-r--r--  ",0
mode_spool_exec db "-rwxr-xr-x  ",0

ls_entry_mode:
    mov si, U(mode_text)
    cmp dx, FS_SPOOL_EXECUTABLE
    ja .done
    push bx
    mov bx, dx
    mov bl, [U(ls_entry_modes)+bx]
    lea si, [bx+U(mode_readonly)]
    pop bx
.done:
    ret

; Byte offsets from mode_readonly, indexed by the FS_* constants.
ls_entry_modes db mode_text-mode_readonly, mode_dir-mode_readonly
               db mode_text-mode_readonly, mode_command-mode_readonly
               db mode_device-mode_readonly, mode_text-mode_readonly
               db mode_text-mode_readonly, mode_command-mode_readonly
               db mode_text-mode_readonly, mode_text-mode_readonly
               db 0, 0, 0, mode_spool_exec-mode_readonly
%endif
cwd_path times FILE_NAME db 0
path_buf times FILE_NAME db 0
executable_directory times FILE_NAME db 0
file_append dw 0
file_source dw 0
file_original dw 0
file_bytes dw 0
long_listing db 0

file_pool dw 0
file_pool_end dw 0
; refresh_files clears both dirty flags together.
tmp_dirty db 0
home_dirty db 0
tmp_revision dw 0
tmp_conflict db "/tmp: write conflict",13,10,0

