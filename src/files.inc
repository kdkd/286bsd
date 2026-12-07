; Only entries for files with payloads have the extra root key and size.
%ifdef CF_COMMAND_OVERLAYS
    %define SYSTEM_FILE_KEY 2
    %define SYSTEM_FILE_LENGTH 4
%else
    %define SYSTEM_FILE_KEY 4
    %define SYSTEM_FILE_LENGTH 6
%endif

%macro system_path 1
%ifdef CF_COMMAND_OVERLAYS
    mov ax, %1
    call system_decode_path
    mov %1, ax
%endif
%endmacro

%macro system_kind 1
%ifdef CF_COMMAND_OVERLAYS
    mov dx, [%1]
    call system_decode_kind
%else
    mov dx, [%1+2]
%endif
%endmacro

%macro system_size 1
%ifdef CF_COMMAND_OVERLAYS
    xor cx, cx
    cmp word [%1], SYSTEM_FILE_TAG
    jb %%done
%endif
    mov cx, [%1+SYSTEM_FILE_LENGTH]
%%done:
%endmacro

init_home:
    call identity
    mov si, [di+2]
    mov di, U(cwd_path)
    jmp copy_string

cmd_pwd:
    say cwd_path
    say newline
    jmp ok

cmd_cd:
    cmp byte [si], 0
    je .home
    cmp word [si], '~'
    jne .resolve
.home:
    call init_home
    jmp ok
.resolve:
    call resolve_path
    jc file_error
    call lookup_directory
    jc not_directory
    mov di, U(cwd_path)
    call copy_string
    jmp ok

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
    jc file_error
%ifdef CF_ROOT
    call spool_stat
    jnc spool_ls
%ifdef CF_COMMAND_OVERLAYS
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
    jc file_error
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
    jc file_error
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
    mov bx, U(system_files)
.system:
    mov si, [bx]
    test si, si
    jz .ram_start
    system_kind bx
    system_size bx
    system_path si
    call kernel_entry_size
    jc .next_system
    call ls_child
.next_system:
%ifdef CF_COMMAND_OVERLAYS
    call next_system_entry
%else
    add bx, 8
%endif
    jmp .system
.ram_start:
%ifdef CF_ROOT
    cmp word [U(path_buf)], '/'
    jne .ram_entries
    mov si, U(fat_root_path)
    call fat_stat
    jc .spool_root
    inc si
    mov dx, FS_DIR
    xor cx, cx
    call show_entry
.spool_root:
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
    je ok
    mov si, U(executable_directory)
    mov di, U(path_buf)
    call same
    jne ok
    mov si, U(binary_name)
    mov cx, [U(executable_length)]
    mov dx, FS_COMMAND
    call show_entry
    jmp ok

%ifdef CF_COMMAND_OVERLAYS
ls_directory_mode:
    mov byte [U(ls_is_directory)], 1
    cmp byte [U(ls_directory_only)], 0
    ret

ls_report_directory:
    mov dx, FS_DIR
    xor cx, cx
    jmp show_entry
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
    call show_entry
.skip:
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
    call print
    say newline
    popa
    xor ax, ax
    ret

cmd_cat:
%ifdef CF_COMMAND_OVERLAYS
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
    cmp word [di], SYSTEM_FILE_TAG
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
    mov bx, [di+SYSTEM_FILE_KEY]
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

cmd_append:
    mov dx, 1
    jmp store_line
cmd_write:
    xor dx, dx
store_line:
    call split_argument
    jc .usage
    mov [U(file_source)], bx
    mov [U(file_append)], dx
%ifdef CF_ROOT
    push si
    call spool_target_path
    pop si
    jnc .spool
%endif
    call update_file
    jc write_error
    xor ax, ax
    cmp word [U(file_append)], 0
    je .offset
    cmp byte [di+FILE_KIND], FS_EXECUTABLE
    je write_error
    mov ax, [di+FILE_LENGTH]
.offset:
    mov si, [U(file_source)]
    xor cx, cx
.measure:
    cmp byte [si], 0
    je .length
    inc si
    inc cx
    jmp .measure
.length:
    mov dx, ax
    add dx, cx
    add dx, 2
    cmp dx, FILE_CAPACITY
    ja write_error
    call mark_file_changed
    mov byte [di+FILE_KIND], FS_TEXT
    mov [di+FILE_LENGTH], dx
    add di, ax
    add di, FILE_DATA
    mov si, [U(file_source)]
    rep movsb
    mov ax, 0x0a0d
    stosw
    xor al, al
    stosb
    jmp ok
%ifdef CF_ROOT
.spool:
    mov si, [U(file_source)]
    mov di, U(root_buffer_a)
    call copy_string
    dec di
    mov ax, 0x0a0d
    stosw
    mov bx, di
    sub bx, U(root_buffer_a)
    mov cx, SPOOL_REPLACE
    add cx, [U(file_append)]
    mov si, U(root_buffer_a)
    call spool_write_buffer
    jmp spool_path_result
%endif
.usage:
    say write_usage
    mov ax, 1
    ret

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

cmd_rmdir:
    call resolve_path
    jc write_error
%ifdef CF_ROOT
    mov cx, SPOOL_RMDIR
    call spool_directory_edit
    jnc spool_path_result
%endif
    call lookup_ram
    jc write_error
    cmp byte [di+FILE_KIND], FS_DIR
    jne not_directory
    push di
    mov bx, U(files)
.children:
    mov si, bx
    mov di, U(path_buf)
    call match_child
    jnc .nonempty
    add bx, FILE_SIZE
    cmp bx, U(files_end)
    jb .children
    pop di
    call mark_file_changed
    mov byte [di], 0
    jmp ok
.nonempty:
    pop di
    say dir_nonempty
    mov ax, 1
    ret

cmd_rm:
    call resolve_path
    jc file_error
%ifdef CF_ROOT
    call spool_stat
    jc .ram
    mov dx, si
    mov cx, 2
    sys SYS_SPOOL_DIRECTORY
    jmp spool_path_result
.ram:
%endif
    call lookup_ram
    jc .program
    cmp byte [di+FILE_KIND], FS_DIR
    je write_error
    call mark_file_changed
    mov byte [di], 0
    jmp ok
.program:
    mov di, U(executable_directory)
    call match_child
    jc file_error
    mov di, U(binary_name)
    call same
    jne file_error
    cmp byte [U(executable_ready)], 0
    je file_error
    mov byte [U(executable_ready)], 0
    jmp ok

cmd_cp:
    xor dx, dx
    jmp copy_file
cmd_mv:
    mov dx, 1
copy_file:
    call split_argument
    jc .usage
    mov [U(file_append)], dx
    push si
    mov si, bx
    call skip_spaces
    call resolve_path
    jc .bad_target
    call lookup_directory
    pushf
    mov si, U(path_buf)
    mov di, U(file_target_path)
    call copy_string
    popf
    pop si
    jc .target_ready
    push si
    call copy_into_directory
    pop si
    jc write_error
.target_ready:
%ifdef CF_EXTENDED_IO
    cmp word [U(file_append)], 0
    jnz .resolve
    push si
    mov si, U(file_target_path)
    mov di, U(spool_root_path)
    call match_child
    pop si
    jnc spool_copy_file
.resolve:
%endif
    call resolve_path
    jc file_error
%ifdef CF_ROOT
    cmp word [U(file_append)], 0
    je .ram
    call spool_stat
    jnc spool_move
.ram:
%endif
    call lookup_ram
    mov ax, di
    jnc .source
    xor ax, ax
.source:
    mov [U(file_original)], ax
    cmp word [U(file_append)], 0
    je .open
    test ax, ax
    jz write_error
.open:
    call open_resolved
    jc file_error
    cmp cx, FILE_CAPACITY
    ja write_error
    mov [U(file_source)], si
    mov [U(file_bytes)], cx
    mov si, U(file_target_path)
    cmp word [U(file_append)], 0
    je .target
    push si
    call resolve_path
    jc .bad_target
    mov di, U(tmp_dir)
    call match_child
    mov ax, [U(file_original)]
    jc .destination_private
    cmp ax, U(tmp_files)
    jb .cross_device
    jmp .same_device
.destination_private:
    cmp ax, U(tmp_files)
    jae .cross_device
.same_device:
    add sp, 2
    mov si, U(path_buf)
    call lookup_ram
    jc .new_name
    cmp di, [U(file_original)]
    je ok
    cmp byte [di+FILE_KIND], FS_DIR
    je write_error
    mov byte [di], 0
    jmp .rename
.new_name:
    call check_new_path
    jc write_error
.rename:
    mov di, [U(file_original)]
    call mark_file_changed
    call copy_string
    jmp ok
.target:
    call update_file
    jc write_error
    cmp di, [U(file_original)]
    je ok
    call mark_file_changed
    mov cx, [U(file_bytes)]
    mov si, [U(file_original)]
    mov ax, FS_TEXT
    test si, si
    jz .copy_kind
    mov al, [si+FILE_KIND]
.copy_kind:
    mov [di+FILE_KIND], al
    mov [di+FILE_LENGTH], cx
    lea di, [di+FILE_DATA]
    mov si, [U(file_source)]
    rep movsb
    xor al, al
    stosb
    jmp ok
.bad_target:
    pop si
    jmp write_error
.cross_device:
    pop si
    say cross_device_msg
    mov ax, 1
    ret
.usage:
    say copy_usage
    mov ax, 1
    ret

; Append the source basename to a saved canonical directory.
copy_into_directory:
    push di
    call resolve_path
    jc .bad_source
    mov di, si
.end:
    cmp byte [di], 0
    je .basename
    inc di
    jmp .end
.basename:
    mov dx, di
    call bsd_last_slash
    mov si, di
    sub dx, si
    pop di
    jz .bad
    dec di
    cmp byte [di-1], '/'
    je .room
    mov byte [di], '/'
    inc di
.room:
    add dx, di
    cmp dx, U(file_target_path)+FILE_NAME-1
    ja .bad
    call copy_string
    clc
    ret
.bad_source:
    pop di
.bad:
    stc
    ret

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

lookup_system:
    push bx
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
; AX holds a catalogue entry. Return a pathname in AX and preserve the scan
; registers. A prefixed path stays in the buffer until the next lookup.
system_decode_path:
    push bx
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
    shl bx, 1
    push si
    mov si, [U(system_prefixes)+bx]
    mov di, U(system_path_buf)
    call copy_string
    dec di
    pop si
    call copy_string
    mov ax, U(system_path_buf)
    pop di
    pop si
.done:
    pop bx
    ret

system_decode_kind:
    push bx
    mov bx, dx
    shr bx, SYSTEM_PATH_BITS-1
    and bx, 14
    mov dx, [U(system_kinds)+bx]
    pop bx
    ret

next_system_entry:
    cmp word [bx], SYSTEM_FILE_TAG
    jb .header
    add bx, 4
.header:
    add bx, 2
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
print_space:
    mov al, ' '
    jmp print_char

binary_name db "a.out",0
tmp_dir db "/tmp",0
null_path db "/dev/null",0
motd_path db "/etc/motd",0
syslog_path db "/var/log/messages",0
no_file db "No such file",13,10,0
not_dir db "Not a directory",13,10,0
not_writable db "Read-only filesystem, invalid path, or RAM filesystem full",13,10,0
dir_nonempty db "Directory not empty",13,10,0
write_usage db "usage: write or append PATH text",13,10,0
cross_device_msg db "mv: cross-device move requires cp and rm",13,10,0
copy_usage db "usage: cp or mv SOURCE DESTINATION",13,10,0
mode_readonly db "-r--r--r--  ",0
mode_text db "-rw-r--r--  ",0
mode_dir db "drwxr-xr-x  ",0
mode_command db "-r-xr-xr-x  ",0
cwd_path times FILE_NAME db 0
path_buf times FILE_NAME db 0
executable_directory times FILE_NAME db 0
file_append dw 0
file_source dw 0
file_target_path equ man_path
file_original dw 0
file_bytes dw 0
long_listing db 0

file_pool dw 0
file_pool_end dw 0
tmp_dirty db 0
tmp_revision dw 0
tmp_conflict db "tmp: another session updated the directory; repeat the command",13,10,0

