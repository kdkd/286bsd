; Walk the canonical paths already held by the ROM, RAM, and source volumes.
%macro find_kind 1
%ifdef CF_COMMAND_OVERLAYS
    mov dl, %1
%endif
%endmacro

%ifdef CF_COMMAND_OVERLAYS
; The compiler input is idle during find. Mark the stock names by hash
; so a source record needs an exact stock lookup only on a possible match.
%define FIND_STOCK_BYTES 512
%define FIND_BLOCK_BYTES 512
%define FIND_ROOT_COUNT 16
find_stock_names equ cc_source
find_output equ find_stock_names+FIND_STOCK_BYTES
find_roots equ find_output+FIND_BLOCK_BYTES
find_root_name equ find_roots+2*FIND_ROOT_COUNT
find_fat_alias_name equ find_root_name+FILE_NAME
%endif

cmd_find:
%ifdef CF_COMMAND_OVERLAYS
    mov word [U(find_pending)], 0
    call find_run
    push ax
    call find_flush
    pop ax
    ret

find_run:
    xor ax, ax
    mov [U(find_pattern)], ax
    mov [U(find_path_pattern)], ax
    mov [U(find_name_fold)], ax
    mov [U(find_type)], ax      ; Clear the following print action as well.
    mov [U(find_size_mode)], al
    mov [U(find_age_mode)], al
    mov [U(find_newer_date)], ax
    mov [U(find_min_depth)], ax
    mov [U(find_onefs)], al
    mov word [U(find_max_depth)], -1
    cmp word [si], '-x'
    jne .roots
    cmp byte [si+2], ' '
    ja .roots
    mov byte [U(find_onefs)], 1
    add si, 2
    call skip_spaces
.roots:
    mov bx, U(find_roots)
.root_argument:
    cmp byte [si], 0
    je .roots_end
    push bx
    call shell_path_word
    pop bx
    jc .usage
    mov di, dx
    cmp byte [di], '-'
    je .first_option
    cmp bx, U(find_roots)+2*FIND_ROOT_COUNT
    jae .usage
    mov [bx], dx
    add bx, 2
    jmp .root_argument
.first_option:
    push bx
    jmp .parsed_option
.roots_end:
    push bx
    jmp .pattern_end
.options:
    cmp byte [si], 0
    je .pattern_end
    call shell_path_word
    jc .bad_option
.parsed_option:
    push si
    mov si, dx
    mov bx, U(find_options)
.next_option:
    mov di, [bx]
    test di, di
    jz .unknown_option
    call same
    je .dispatch
    add bx, 4
    jmp .next_option
.dispatch:
    jmp [bx+2]
.unknown_option:
    pop si
    jmp .bad_option
.onefs_option:
    pop si
    mov byte [U(find_onefs)], 1
    jmp .options
.nul_option:
    pop si
    mov al, 2
    jmp .print_action
.text_option:
    pop si
    mov al, 1
.print_action:
    cmp byte [U(find_print_action)], 0
    je .set_action
    cmp [U(find_print_action)], al
    jne .bad_option
.set_action:
    mov [U(find_print_action)], al
    jmp .options
.iname_option:
    mov byte [U(find_name_fold)], 1
.name_option:
    mov di, U(find_pattern)
    jmp .pattern_option
.ipath_option:
    mov byte [U(find_path_fold)], 1
.path_option:
    mov di, U(find_path_pattern)
.pattern_option:
    pop si
    cmp word [di], 0
    jne .bad_option
    push di
    call shell_path_word
    pop di
    jc .bad_option
    mov [di], dx
    jmp .options
.bad_option:
    pop si
.usage:
    say find_usage
.failed:
    mov ax, 1
    ret
.type_option:
    pop si
    cmp byte [U(find_type)], 0
    jne .bad_option
    call shell_path_word
    jc .bad_option
    mov bx, dx
    mov ax, [bx]
    mov dl, FS_DIR
    cmp ax, 'd'
    je .type
    mov dl, FS_TEXT
    cmp ax, 'f'
    je .type
    mov dl, FS_DEVICE
    cmp ax, 'c'
    jne .bad_option
.type:
    mov [U(find_type)], dl
    jmp .options
.min_option:
    mov di, U(find_min_depth)
    jmp .depth_option
.max_option:
    mov di, U(find_max_depth)
.depth_option:
    pop si
    push di
    call shell_path_word
    pop di
    jc .bad_option
    push si
    mov si, dx
    call parse_line_count.number
    jc .bad_depth
    cmp byte [si], 0
    jne .bad_depth
    pop si
    mov [di], ax
    jmp .options
.bad_depth:
    pop si
    jmp .bad_option
.size_option:
    pop si
    cmp byte [U(find_size_mode)], 0
    jne .bad_option
    call shell_path_word
    jc .bad_option
    push si
    mov si, dx
    call find_number_mode
    mov [U(find_size_mode)], al
    call parse_decimal_count
    jc .bad_depth
    xor bx, bx
    cmp byte [si], 'c'
    jne .size_end
    inc bx
    inc si
.size_end:
    cmp byte [si], 0
    jne .bad_depth
    mov [U(find_size_bytes)], bl
    mov [U(find_size)], ax
    mov [U(find_size)+2], dx
    pop si
    jmp .options
.newer_option:
    pop si
    cmp word [U(find_newer_date)], 0
    jne .bad_option
    call shell_path_word
    jc .bad_option
    push si
    mov si, dx
    call file_mtime
    pop si
    jc .bad_reference
    mov [U(find_newer_time)], ax
    mov [U(find_newer_date)], dx
    jmp .options
.bad_reference:
    pop si
    say find_ref_error
    jmp .failed
.mtime_option:
    pop si
    cmp byte [U(find_age_mode)], 0
    jne .bad_option
    call shell_path_word
    jc .bad_option
    push si
    mov si, dx
    call find_number_mode
    mov [U(find_age_mode)], al
    call parse_decimal_count
    jc .bad_depth
    cmp byte [si], 0
    jne .bad_depth
    mov [U(find_age_limit)], ax
    mov [U(find_age_limit)+2], dx
    call find_age_snapshot
    pop si
    jnc .options
    pop si
    say find_clock_error
    jmp .failed
%else
    mov word [U(find_pattern)], 0
    call split_argument
    jc .path
    push si
    mov si, bx
    call skip_spaces
    mov bx, U(find_name_option)
    call asm_prefix
    jc .bad_option
    call skip_spaces
    cmp byte [si], 0
    je .bad_option
    mov [U(find_pattern)], si
    call split_argument
    jc .pattern_end
    mov si, bx
    call skip_spaces
    cmp byte [si], 0
    jne .bad_option
%endif
.pattern_end:
%ifdef CF_COMMAND_OVERLAYS
    pop cx
    mov bx, U(find_roots)
    sub cx, bx
    shr cx, 1
    jcxz .default_path
    xor dx, dx
.next_root:
    mov si, [bx]
    push bx
    push cx
    push dx
    call .path
    pop dx
    pop cx
    pop bx
    cmp ax, 130
    je .return_status
    or dx, ax
    add bx, 2
    loop .next_root
    mov ax, dx
.return_status:
    ret
.default_path:
    mov si, U(empty_string)
%else
    pop si
%endif
.path:
%ifdef CF_COMMAND_OVERLAYS
    call find_poll_break
    je find_interrupted
    mov [U(find_root_input)], si
    call resolve_path
    jc .root_error
%else
    call resolve_path
    jc file_error
%endif
    mov [U(find_root)], si
%ifdef CF_COMMAND_OVERLAYS
    mov di, si
.root_length:
    cmp byte [di], 0
    je .root_ready
    inc di
    jmp .root_length
.root_ready:
    sub di, si
    mov [U(find_root_length)], di
    mov di, U(find_root_name)
    call copy_string
    mov si, [U(find_root)]
    mov word [U(find_root)], U(find_root_name)
    mov word [U(find_mount_filter)], 0
    cmp byte [U(find_onefs)], 0
    je .root_resolved
    cmp word [si], '/'
    jne .source_boundary
    mov si, U(find_usr_path)
    call spool_stat
    jmp .mount_filter
.source_boundary:
    call spool_is_usr_root
    jne .root_resolved
    mov si, U(find_src_path)
    call source_children_start
.mount_filter:
    jc .root_resolved
    mov [U(find_mount_filter)], si
.root_resolved:
    mov si, U(path_buf)
%endif
%ifdef CF_ROOT
%ifdef CF_COMMAND_OVERLAYS
    call spool_is_usr_root
    je .ordinary
%endif
    call spool_stat
    jc .ordinary
    test ax, ax
    jz find_spool_walk
    find_kind FS_TEXT
%ifdef CF_COMMAND_OVERLAYS
    jmp .single_word
%else
    jmp .single
%endif
.ordinary:
%endif
%ifdef CF_COMMAND_OVERLAYS
    call fat_stat
    jnc find_fat_walk
%endif
    call lookup_directory
    jnc .directory
    call lookup_system
%ifdef CF_COMMAND_OVERLAYS
    jc .ram_lookup
    system_kind di
    call find_system_size
    jmp .single_word
.ram_lookup:
    call lookup_ram
    jc .source_lookup
    find_kind [di+FILE_KIND]
    mov cx, [di+FILE_LENGTH]
    jmp .single_word
.source_lookup:
%else
    jnc .single
    call lookup_ram
    jnc .single
%endif
    call source_find
%ifdef CF_COMMAND_OVERLAYS
    jc .root_error
%else
    jc file_error
%endif
    find_kind [U(src_record)]
%ifdef CF_COMMAND_OVERLAYS
    mov cx, [U(src_record)+SRC_LENGTH]
.single_word:
    xor ax, ax
%else
.single:
%endif
    call find_print
    jmp ok
.directory:
    find_kind FS_DIR
    call find_print
%ifdef CF_COMMAND_OVERLAYS
    cmp word [U(find_max_depth)], 0
    je ok
    mov di, U(find_stock_names)
    xor ax, ax
    mov cx, FIND_STOCK_BYTES/2
    rep stosw
%endif
%ifdef CF_COMMAND_OVERLAYS
    mov bx, SYSTEM_FILE_TAG
%else
    mov bx, U(system_files)
%endif
.rom:
%ifdef CF_COMMAND_OVERLAYS
    call system_entry_word
    mov si, ax
%else
    mov si, [bx]
%endif
    test si, si
    jz .ram_start
%ifdef CF_COMMAND_OVERLAYS
    system_path si
    call find_stock_bit
    or [di], al
    system_kind bx
    mov di, bx
    call find_system_size
    xor ax, ax
%endif
    call find_child
%ifdef CF_COMMAND_OVERLAYS
    call next_system_entry
%else
    add bx, 8
%endif
    jmp .rom
.ram_start:
    mov bx, U(files)
.ram:
    mov si, bx
    cmp byte [si], 0
    je .next_record
    find_kind [bx+FILE_KIND]
%ifdef CF_COMMAND_OVERLAYS
    mov cx, [bx+FILE_LENGTH]
    xor ax, ax
%endif
    call find_child
.next_record:
    add bx, FILE_SIZE
    cmp bx, U(files_end)
    jb .ram
%ifdef CF_COMMAND_OVERLAYS
    mov si, [U(find_root)]
    call source_children_start
    jc .source_done
%else
    xor bx, bx
%endif
.disk:
%ifdef CF_COMMAND_OVERLAYS
    call find_poll_break
    je find_interrupted
%endif
    call source_entry
    jc .source_done
    mov si, U(src_record)+1
%ifdef CF_COMMAND_OVERLAYS
    push si
    mov di, [U(find_root)]
    call match_child
    pop si
    jc .source_done
    call find_stock_bit
    test [di], al
    jz .source_visible
%endif
    call lookup_system
    jnc .next_source
.source_visible:
    find_kind [U(src_record)]
%ifdef CF_COMMAND_OVERLAYS
    mov cx, [U(src_record)+SRC_LENGTH]
    xor ax, ax
    call find_print
%else
    call find_child
%endif
.next_source:
    inc bx
    jmp .disk
.source_done:
%ifdef CF_COMMAND_OVERLAYS
    call find_dos_mount
    cmp ax, 130
    je .return_status
    push ax
    mov si, [U(find_root)]
    call spool_is_usr_root
    je .usr_mount
    cmp word [si], '/'
    jne .mount_done
    cmp byte [U(find_onefs)], 0
    jne .mount_done
.usr_mount:
    mov si, U(find_usr_path)
    call spool_stat
    jc .mount_done
    call find_spool_walk.entries
    pop dx
    cmp ax, 130
    je .return_status
    or ax, dx
    ret
.mount_done:
    pop ax
    ret
%else
    jmp ok
%endif
%ifdef CF_COMMAND_OVERLAYS
.root_error:
    call find_flush
    mov si, U(find_error_prefix)
    call print_stderr
    mov si, [U(find_root_input)]
    call print_stderr
    mov si, U(find_error_separator)
    call print_stderr
    jmp file_error
%else
.bad_option:
    pop si
.usage:
    say find_usage
    mov ax, 1
    ret
%endif

%ifdef CF_COMMAND_OVERLAYS
; Keep iterator registers intact across the nonblocking terminal check.
find_poll_break:
    push ax
    sys SYS_TTY_BREAK
    cmp al, 3
    pop ax
    ret

find_interrupted:
    mov byte [U(script_stop)], 1
    mov ax, 130
    ret

; SI is an absolute path. Return its bitmap byte in DI and bit in AL.
find_stock_bit:
    push si
    xor dx, dx
.hash:
    lodsb
    test al, al
    jz .slot
    rol dx, 5
    xor dl, al
    jmp .hash
.slot:
    pop si
    mov di, dx
    shr di, 3
    and di, FIND_STOCK_BYTES-1
    add di, U(find_stock_names)
    mov cl, dl
    and cl, 7
    mov al, 1
    shl al, cl
    ret

; Use the same size query as ls for files represented by catalogue keys.
find_system_size:
    cmp byte [U(find_size_mode)], 0
    je .done
    call system_payload_size
    jmp kernel_entry_size
.done:
    ret

%endif

%ifdef CF_ROOT
find_spool_walk:
    find_kind FS_DIR
    call find_print
%ifdef CF_COMMAND_OVERLAYS
    cmp word [U(find_max_depth)], 0
    je ok
%endif
.entries:
    xor bx, bx
.next:
%ifdef CF_COMMAND_OVERLAYS
    call find_poll_break
    je find_interrupted
%endif
    call find_spool_entry
    jnz file_error
    cmp byte [U(src_record)], 0
    je .advance
%ifdef CF_COMMAND_OVERLAYS
    mov dl, FS_TEXT
    test byte [U(src_record)+SPOOL_PARENT_SLOT], SPOOL_DIR
    jz .entry_type
    mov dl, FS_DIR
.entry_type:
    push dx
    push word [U(src_record)+SPOOL_LENGTH]
%endif
    push bx
    call find_spool_path
    pop bx
%ifdef CF_COMMAND_OVERLAYS
    pop cx
    pop dx
    mov ax, 0
%endif
    jc .advance
    call find_child
.advance:
    inc bx
    cmp bx, SPOOL_COUNT
    jb .next
    jmp ok

; Follow the parent slots, placing each name before the previous one.
; The pathname limit also bounds the walk if the directory is damaged.
find_spool_path:
    mov di, U(root_buffer_a)+FILE_NAME-1
    mov byte [di], 0
.component:
    mov si, U(src_record)
.end:
    cmp byte [si], 0
    je .copy
    inc si
    jmp .end
.copy:
    cmp si, U(src_record)
    je .slash
    dec si
    dec di
    cmp di, U(root_buffer_a)+7
    jb .bad
    mov al, [si]
    mov [di], al
    jmp .copy
.slash:
    dec di
    mov byte [di], '/'
    xor bx, bx
    mov bl, [U(src_record)+SPOOL_PARENT_SLOT]
    and bl, SPOOL_SLOT_MASK
    jz .root
    test bl, 7
    jz .bad
    mov ax, bx
    shr ax, 3
    sub bx, ax
    dec bx
    push word [U(src_record)+SPOOL_PARENT_ID]
    call find_spool_entry
    pop dx
    jnz .bad
    cmp byte [U(src_record)], 0
    je .bad
    test byte [U(src_record)+SPOOL_PARENT_SLOT], SPOOL_DIR
    jz .bad
    cmp dx, [U(src_record)+SPOOL_ID]
    jne .bad
    jmp .component
.root:
    cmp word [U(src_record)+SPOOL_PARENT_ID], 0
    jne .bad
%ifdef CF_COMMAND_OVERLAYS
    mov si, [U(find_root)]
    cmp byte [si+1], 's'
    je .legacy
    sub di, 4
    mov word [di], '/u'
    mov word [di+2], 'sr'
    mov si, di
    jmp spool_child_path
.legacy:
%endif
    sub di, 6
    push di
    mov si, U(spool_root_path)
    mov cx, 6
    rep movsb
    pop si
    clc
    ret
.bad:
    stc
    ret

find_spool_entry:
    mov dx, U(src_record)
    mov cx, 1
    sys SYS_SPOOL_DIRECTORY
    test ax, ax
    ret
%endif

%ifdef CF_COMMAND_OVERLAYS
; Search the DOS mount when the starting directory contains it.
find_dos_mount:
    mov si, U(find_dos_path)
    mov di, [U(find_root)]
    call match_child
    jc ok
    mov si, U(find_dos_path)
    mov di, U(path_buf)
    call copy_string
    mov si, U(path_buf)
    call fat_stat
    jc ok
    cmp byte [U(find_onefs)], 0
    je find_fat_walk
    mov dx, ax
    xor ax, ax
    call find_print
    jmp ok

find_fat_walk:
    mov dx, ax
    push ax
    mov ax, [U(fat_length)+2]
    call find_print
    pop ax
    cmp ax, FS_DIR
    jne ok
    call find_depth
    cmp ax, [U(find_max_depth)]
    jae ok
    mov bp, si
.end:
    cmp byte [ds:bp], 0
    je .ready
    inc bp
    jmp .end
.ready:
    mov byte [U(find_fat_path_limit)], 0
    call fat_rewind
    call find_fat_children
    jc .walk_error
    cmp byte [U(find_fat_path_limit)], 0
    je ok
    mov si, U(find_fat_path_error)
    jmp .report
.walk_error:
    cmp ax, 130
    je find_interrupted
    mov si, U(find_fat_error)
.report:
    push si
    call find_flush
    pop si
    call print_stderr
    mov ax, 1
    ret

; BP locates the end of the parent path. The path limit also bounds depth.
find_fat_children:
.next:
    call find_poll_break
    je .interrupt
    xor cx, cx
    call fat_dir_step
    test ax, ax
    jz .done
    cmp ax, -1
    je .error
    push dx
    push cx
    mov dx, ax
.measure:
    mov di, si
    xor al, al
    mov cx, FILE_NAME
    repne scasb
    mov ax, di
    sub ax, si
    add ax, bp
    cmp ax, U(path_buf)+FILE_NAME
    jae .try_alias
    mov di, bp
    mov al, '/'
    stosb
    call copy_string
    mov si, U(path_buf)
    pop cx
    pop ax
    call find_print
    cmp dl, FS_DIR
    jne .parent
    cmp word [U(find_max_depth)], -1
    je .descend
    call find_depth
    cmp ax, [U(find_max_depth)]
    jae .parent
.descend:
    cmp bx, 2
    jb .error
    ; Leave room for a child name if a directory has a shorter alias.
    cmp di, U(path_buf)+FILE_NAME-13
    jbe .enter
    mov ax, di
    sub ax, bp
    cmp ax, 14                 ; Slash, up to twelve name bytes and NUL.
    jbe .enter
    call find_fat_alias
    jc .error
    lea di, [bp+1]
    call copy_string
.enter:
    push bp
    push word [U(fat_cluster)]
    push word [U(fat_block_index)]
    push word [U(fat_block_index)+2]
    lea bp, [di-1]
    mov [U(fat_cluster)], bx
    call fat_rewind
    call find_fat_children
    pop word [U(fat_block_index)+2]
    pop word [U(fat_block_index)]
    pop word [U(fat_cluster)]
    pop bp
    mov byte [ds:bp], 0
    jc .error
    jmp .next
.parent:
    mov byte [ds:bp], 0
    jmp .next
.try_alias:
    cmp si, U(fat_short_name)
    jne .path_error
    call find_fat_alias
    jnc .measure
    add sp, 4
    jmp .error
.path_error:
    add sp, 4
    mov byte [U(find_fat_path_limit)], 1
    jmp .next
.interrupt:
    mov ax, 130
.error:
    stc
    ret
.done:
    clc
    ret

find_fat_error db "find: FAT walk failed",13,10,0
find_fat_path_error db "find: skipped FAT paths longer than 63 bytes",13,10,0
find_fat_path_limit db 0

; The iterator advanced one raw slot past the entry's short name.
; Read that sector without changing the walker position.
find_fat_alias:
    pusha
    mov si, [U(fat_block_index)]
    mov di, [U(fat_block_index)+2]
    sub si, 1
    sbb di, 0
    mov ax, si
    and ax, 15
    shl ax, 5
    push ax
    %rep 4
        shr di, 1
        rcr si, 1
    %endrep
    mov bx, [U(fat_cluster)]
    mov dx, U(root_buffer_a)
    sys SYS_FAT_SECTOR
    pop si
    cmp ax, 512
    jne .bad
    add si, U(root_buffer_a)
    mov di, U(find_fat_alias_name)
    mov cx, 8
    call .field
    add si, cx
    cmp byte [si], ' '
    je .end
    mov al, '.'
    stosb
    mov cx, 3
    call .field
.end:
    xor al, al
    stosb
    popa
    mov si, U(find_fat_alias_name)
    clc
    ret
.field:
    cmp byte [si], ' '
    je .done
    lodsb
    cmp al, 33
    jb .replace
    cmp al, 126
    jbe .copy
.replace:
    mov al, '?'
.copy:
    stosb
    loop .field
.done:
    ret
.bad:
    popa
    stc
    ret

; Count the components after the starting path. Its length stays fixed
; when the FAT reader extends the pathname in place.
find_depth:
    push di
    mov di, si
    add di, [U(find_root_length)]
    xor ax, ax
    cmp byte [di], 0
    je .done
    cmp byte [di], '/'
    jne .component
    inc di
.component:
    inc ax
.scan:
    cmp byte [di], 0
    je .done
    inc di
    cmp byte [di-1], '/'
    je .component
    jmp .scan
.done:
    pop di
    ret
%endif

find_child:
%ifdef CF_COMMAND_OVERLAYS
    push ax
%endif
    push si
    mov di, [U(find_root)]
    call match_child
    pop si
%ifdef CF_COMMAND_OVERLAYS
    pop ax
%endif
    jc find_skip

find_print:
    pusha
    push si
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [U(find_onefs)], 0
    jz .volume_match
    call find_mount_child
    jnc .filtered
.volume_match:
    cmp byte [U(find_size_mode)], 0
    je .depth_filter
    call find_size_matches
    jne .filtered
.depth_filter:
    cmp word [U(find_min_depth)], 0
    jne .depth
    cmp word [U(find_max_depth)], -1
    je .type
.depth:
    call find_depth
    cmp ax, [U(find_min_depth)]
    jb .filtered
    cmp ax, [U(find_max_depth)]
    ja .filtered
.type:
    cmp byte [U(find_type)], 0
    je .name
    cmp dl, FS_DIR
    je .typed
    cmp dl, FS_DEVICE
    je .typed
    mov dl, FS_TEXT
.typed:
    cmp dl, [U(find_type)]
    jne .filtered
.name:
%endif
    cmp word [U(find_pattern)], 0
    je .path_match
    mov di, si
.basename:
    lodsb
    test al, al
    jz .match
    cmp al, '/'
    jne .basename
    mov di, si
    jmp .basename
.match:
    mov si, di
    mov di, [U(find_pattern)]
%ifdef CF_COMMAND_OVERLAYS
    mov cl, [U(find_name_fold)]
%endif
    call find_glob_match
    jc .filtered
.path_match:
%ifdef CF_COMMAND_OVERLAYS
    mov di, [U(find_path_pattern)]
    test di, di
    jz .show
    pop si
    push si
    mov cl, [U(find_path_fold)]
    call find_glob_match
    jc .filtered
%endif
.show:
    pop si
%ifdef CF_COMMAND_OVERLAYS
    cmp word [U(find_newer_date)], 0
    jne .read_stamp
    cmp byte [U(find_age_mode)], 0
    je .output
.read_stamp:
    ; A FAT pathname lookup updates fat_cluster, which the walk still needs.
    push word [U(fat_cluster)]
    call file_mtime.canonical
    pop word [U(fat_cluster)]
    jc .done
    cmp word [U(find_newer_date)], 0
    je .mtime
    cmp dx, [U(find_newer_date)]
    ja .mtime
    jb .done
    cmp ax, [U(find_newer_time)]
    jbe .done
.mtime:
    cmp byte [U(find_age_mode)], 0
    je .output
    call find_age_matches
    jne .done
.output:
    cmp byte [U(stdout_descriptor)], 0
    je .direct
    call find_buffer_path
    jmp .done
.direct:
%endif
    call print
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [U(find_print_action)], 2
    je .print_nul
%endif
    say newline
%ifdef CF_COMMAND_OVERLAYS
    jmp .done
.print_nul:
    xor ax, ax
    call print_char
.done:
%endif
    popa
    ret
.filtered:
    pop si
    popa
find_skip:
    ret

%ifdef CF_COMMAND_OVERLAYS
; A mount point itself matches. Only paths below it cross the boundary.
find_mount_child:
    pusha
    mov di, [U(find_mount_filter)]
    test di, di
    jz .ram
    push si
    call match_child
    pop si
    jnc .done
.ram:
    cmp word [U(find_root_length)], 1
    jne .same_volume
    mov bx, U(find_ram_mounts)
.next:
    mov di, [bx]
    test di, di
    jz .same_volume
    push si
    call match_child
    pop si
    jnc .done
    add bx, 2
    jmp .next
.same_volume:
    stc
.done:
    popa
    ret

; Leave room for a complete pathname and its terminator after each copy.
find_buffer_path:
    mov di, U(find_output)
    add di, [U(find_pending)]
    call copy_string
    dec di
    xor ax, ax
    cmp byte [U(find_print_action)], 2
    je .end
    mov al, 13
    stosb
    mov al, 10
.end:
    stosb
    sub di, U(find_output)
    mov [U(find_pending)], di
    cmp di, FIND_BLOCK_BYTES-FILE_NAME-2
    jb find_skip
find_flush:
    mov bx, [U(find_pending)]
    mov word [U(find_pending)], 0
    mov dx, U(find_output)
    jmp write_bytes

; Compare logical bytes or rounded 512-byte blocks. Directories have
; a logical size of zero. Use a separate remainder to avoid overflow.
find_size_matches:
    pusha
    cmp dl, FS_DIR
    jne .unit
    xor cx, cx
    xor ax, ax
.unit:
    cmp byte [U(find_size_bytes)], 0
    jne .compare
    test cx, 511
    pushf
    mov bx, ax
    shl bx, 7
    shr cx, 9
    or cx, bx
    shr ax, 9
    popf
    jz .compare
    add cx, 1
    adc ax, 0
.compare:
    cmp ax, [U(find_size)+2]
    jne .relation
    cmp cx, [U(find_size)]
.relation:
    call find_relation
    cmp al, [U(find_size_mode)]
    popa
    ret

find_number_mode:
    mov al, [si]
    cmp al, '+'
    je .sign
    cmp al, '-'
    je .sign
    mov al, '='
    ret
.sign:
    inc si
    ret

find_relation:
    mov al, '='
    je .done
    mov al, '+'
    ja .done
    mov al, '-'
.done:
    ret

; Keep a single UTC clock sample for the entire walk.
find_age_snapshot:
    pusha
    mov dx, U(find_clock)
    rtc_read_retry SYS_RTCGET
    test ax, ax
    jnz .bad
    xor ax, ax
    mov al, [U(find_clock)+6]
    add ax, 1900
    mov bp, ax
    xor ax, ax
    mov al, [U(find_clock)+4]
    dec ax
    mov si, ax
    xor bx, bx
    mov bl, [U(find_clock)+3]
    call find_calendar
    jc .bad
    mov [U(find_age_day)], ax
    xor ax, ax
    mov al, [U(find_clock)+2]
    shl ax, 11
    xor dx, dx
    mov dl, [U(find_clock)+1]
    shl dx, 5
    or ax, dx
    mov dl, [U(find_clock)]
    xor dh, dh
    shr dx, 1
    or ax, dx
    mov [U(find_age_time)], ax
    popa
    clc
    ret
.bad:
    popa
    stc
    ret

; Match BSD's (now - mtime + 86399) / 86400 without a 32-bit multiply.
; AX and DX hold the file's FAT-format time and date.
find_age_matches:
    pusha
    push ax
    mov bx, dx
    and bx, 31
    mov ax, dx
    shr ax, 5
    and ax, 15
    dec ax
    mov si, ax
    mov ax, dx
    shr ax, 9
    add ax, 1980
    mov bp, ax
    call find_calendar
    pop dx
    jc .invalid
    mov cx, [U(find_age_day)]
    sub cx, ax
    jc .future
    mov ax, [U(find_age_time)]
    test byte [U(find_clock)], 1
    jz .same_resolution
    inc ax
.same_resolution:
    cmp dx, ax
    adc cx, 0
    jmp .compare
.future:
    ; Any time on the next date produces a zero quotient. Two dates
    ; ahead also give zero if the file's packed time is earlier.
    cmp cx, -1
    je .zero
    cmp cx, -2
    jne .less
    cmp dx, [U(find_age_time)]
    jae .less
.zero:
    xor cx, cx
.compare:
    cmp word [U(find_age_limit)+2], 0
    jne .less
    cmp cx, [U(find_age_limit)]
    call find_relation
    jmp .result
.less:
    mov al, '-'
.result:
    cmp al, [U(find_age_mode)]
    popa
    ret
.invalid:
    mov ax, 1
    test ax, ax
    popa
    ret

find_calendar:
%include "calendar.inc"
%endif

%include "glob.inc"
%ifdef CF_COMMAND_OVERLAYS
shell_glob find_glob_match, 0, 1
%else
shell_glob find_glob_match, 0, 0
%endif
%unmacro shell_glob 3

find_root dw 0
find_pattern dw 0
%ifdef CF_COMMAND_OVERLAYS
find_root_input dw 0
find_path_pattern dw 0
find_name_fold db 0
find_path_fold db 0
find_type db 0
find_print_action db 0
find_pending dw 0
find_size_mode db 0
find_size_bytes db 0
find_size dd 0
find_age_mode db 0
find_age_limit dd 0
find_age_day dw 0
find_age_time dw 0
find_clock times 7 db 0
find_newer_date dw 0
find_newer_time dw 0
find_root_length dw 0
find_min_depth dw 0
find_max_depth dw 0
find_mount_filter dw 0
find_onefs db 0
find_usr_path db "/usr",0
find_src_path db "/usr/src",0
find_dos_path db "/mnt/dos",0
find_tmp_path db "/tmp",0
find_private_root db "/root",0
find_private_homes db "/home",0
find_ram_mounts dw U(find_tmp_path), U(find_private_root), U(find_private_homes), 0
find_name_option db "-name",0
find_path_option db "-path",0
find_iname_option db "-iname",0
find_ipath_option db "-ipath",0
find_type_option db "-type",0
find_min_option db "-mindepth",0
find_max_option db "-maxdepth",0
find_size_option db "-size",0
find_mtime_option db "-mtime",0
find_newer_option db "-newer",0
find_onefs_option db "-xdev",0
find_print_option db "-print",0
find_print0_option db "-print0",0
find_options:
    dw U(find_name_option), U(find_run.name_option)
    dw U(find_path_option), U(find_run.path_option)
    dw U(find_iname_option), U(find_run.iname_option)
    dw U(find_ipath_option), U(find_run.ipath_option)
    dw U(find_type_option), U(find_run.type_option)
    dw U(find_min_option), U(find_run.min_option)
    dw U(find_max_option), U(find_run.max_option)
    dw U(find_size_option), U(find_run.size_option)
    dw U(find_mtime_option), U(find_run.mtime_option)
    dw U(find_newer_option), U(find_run.newer_option)
    dw U(find_onefs_option), U(find_run.onefs_option)
    dw U(find_print_option), U(find_run.text_option)
    dw U(find_print0_option), U(find_run.nul_option)
    dw 0
find_usage db "usage: find [-x] [PATH ...] [TESTS]",13,10,0
find_error_prefix db "find: ",0
find_error_separator db ": ",0
find_ref_error db "find: missing mtime",13,10,0
find_clock_error db "find: RTC unavailable",13,10,0
%else
find_name_option db "-name ",0
find_usage db "usage: find [PATH [-name PATTERN]]",13,10,0
%endif
%unmacro find_kind 1
