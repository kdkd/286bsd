; Called with the executable in ES:SI and its byte length in CX.
exec_validate:
    cmp cx, EXEC_HEADER
    jb .bad
    cmp cx, EXEC_IMAGE_MAX
    ja .bad
    cmp word [es:si], EXEC_MAGIC
    jne .bad
    mov dx, [es:si+2]
    test dx, dx
    jz .bad
    cmp word [es:si+6], EXEC_TAG
    jne .bad
    cmp dx, EXEC_TEXT_BYTES
    ja .bad
    mov di, [es:si+4]
    cmp di, executable_end-literal_buffer
    ja .bad
    add dx, di
    add dx, EXEC_HEADER
    cmp dx, cx
    jne .bad
    clc
    ret
.bad:
    stc
    ret

; Deploy a validated DS:SI executable into the worker segment in ES.
; Literals and the shared runtime have fixed addresses.
exec_copy_image:
    mov cx, [si+2]
    mov dx, [si+4]
    mov di, worker_literals
    push di
    add si, EXEC_HEADER
    mov di, worker_text
    rep movsb
    pop di
    mov cx, dx
    rep movsb
    ret

; DX points at argument pointers in stack order, followed by the path.
; CX is the argument count, including argv[0]. Validate and stage first.
proc_execl:
    cmp bx, 2*TTY_COUNT
    jb .invalid
    mov cx, [bp+F_CX]
    dec cx
    cmp cx, EXEC_ARG_COUNT-1
    ja .invalid
    inc cx
    mov [execl_argc], cx
    mov es, [user_alias+bx]
    mov dx, [user_sizes+bx]
    mov [execl_limit], dx
    mov ax, cx
    shl ax, 1
    add ax, [bp+F_DX]
    jc .invalid
    sub dx, 2
    cmp ax, dx
    ja .invalid
    mov bx, ax
    mov di, EXEC_ARGS_OFFSET
.argument:
    sub bx, 2
    mov si, [es:bx]
    call execl_copy_arg
    jc .invalid
    loop .argument
    mov bx, [execl_argc]
    shl bx, 1
    add bx, [bp+F_DX]
    mov si, [es:bx]
    jmp execl_ready
.invalid:
    jmp syscall.invalid

; SI is the pathname and DX is a forward, null-terminated argv vector.
proc_execv:
    cmp bx, 2*TTY_COUNT
    jb .invalid
    mov es, [user_alias+bx]
    mov ax, [user_sizes+bx]
    mov [execl_limit], ax
    mov bx, [bp+F_DX]
    test bx, bx
    jz .invalid
    mov dx, EXEC_ARG_COUNT+1
    mov ax, bx
    sub ax, worker_argv
    cmp ax, (EXEC_ARG_COUNT-1)*2
    ja .prepare
    ; The startup vector predates execv and pads unused entries with "".
    ; Use argc when a caller forwards all or part of that vector.
    test al, 1
    jnz .invalid
    shr ax, 1
    mov dx, [es:worker_argc]
    sub dx, ax
    jbe .invalid
.prepare:
    xor cx, cx
    mov di, EXEC_ARGS_OFFSET
.argument:
    mov ax, [execl_limit]
    sub ax, 2
    cmp bx, ax
    ja .invalid
    mov si, [es:bx]
    test si, si
    jz .finish
    cmp cx, EXEC_ARG_COUNT
    jae .invalid
    call execl_copy_arg
    jc .invalid
    inc cx
    add bx, 2
    dec dx
    jnz .argument
.finish:
    jcxz .invalid
    mov [execl_argc], cx
    mov si, [bp+F_SI]
    jmp execl_ready
.invalid:
    jmp syscall.invalid

; Append ES:SI to the staged string table. Leave its length bounded.
execl_copy_arg:
    test si, si
    jz .invalid
.byte:
    cmp si, [execl_limit]
    jae .invalid
    cmp di, EXEC_ARGS_OFFSET+EXEC_ARG_BYTES
    jae .invalid
    mov al, [es:si]
    mov [ss:di], al
    inc si
    inc di
    test al, al
    jnz .byte
    ret
.invalid:
    stc
    ret

execl_ready:
    sub di, EXEC_ARGS_OFFSET
    mov [execl_arg_bytes], di
    test si, si
    jz proc_execv.invalid
    mov bx, [current]
    cmp word [bp+F_AX], SYS_EXECVP
    je .search
    call exec_stage_path
    jmp .staged
.search:
    call execvp_stage
.staged:
    jc proc_execv.invalid

    ; Validation and disk I/O are complete. Keep the PID, cwd, and file
    ; descriptors. The built-in stdin buffer also belongs to the process.
    mov bx, [current]
    cmp word [bp+F_AX], SYS_EXECVE
    jne .keep_environment
    ; Install the new environment only after the executable is ready.
    mov di, [bp+F_DI]
    mov cx, WORKER_ENV_BYTES
    call vfs_user_span.address
    jc proc_execv.invalid
    push ds
    push es
    pop ds
    mov si, di
    mov di, worker_environment
    shr cx, 1
    rep movsw
    pop ds
.keep_environment:
    call vga_drop_owner
    call spool_exec_release
    mov si, [execl_record]
    test si, si
    jz .arena
    mov [ss:EXEC_SPOOL+bx-2*TTY_COUNT], si
    mov ax, [execl_text_sum]
    mov [ss:SWAP_TEXT_SUM+bx-2*TTY_COUNT], ax
    js .arena
    shr si, 6
    inc byte [ss:SPOOL_REFS+si-1]
.arena:
%ifdef CF_SPLIT_EXEC
    call worker_code_shared
%endif
    cmp word [execl_large_break], 0
    jne .large_arena
    mov ax, WORKER_BYTES-1
    call worker_code_limit
    cmp word [ss:WORKER_BREAKS+bx-2*TTY_COUNT], 0
    je .load_template
    push ds
    pop es
    mov dx, WORKER_BYTES
    mov [ss:WORKER_BREAKS+bx-2*TTY_COUNT], dx
    call worker_data_limit
    jmp .load_template
.large_arena:
    push ds
    pop es
    mov dx, [execl_large_break]
    cmp word [ss:WORKER_BREAKS+bx-2*TTY_COUNT], 0
    jne .large_limit
    call worker_promote
    jmp .large_ready
.large_limit:
    call worker_data_limit
.large_ready:
    mov [ss:WORKER_BREAKS+bx-2*TTY_COUNT], dx
.load_template:
    mov es, [user_alias+bx]
    push word [es:worker_input_size]
    push word [es:worker_input_next]
    xor ax, ax
    xor di, di
    mov cx, worker_input
    rep stosb
    mov di, worker_environment+WORKER_ENV_BYTES
    mov cx, WORKER_BYTES-worker_environment-WORKER_ENV_BYTES
    rep stosb
    xor di, di
    call restore_worker_template.copy
    pop word [es:worker_input_next]
    pop word [es:worker_input_size]
    push ds
    mov dx, [execl_large_break]
    test dx, dx
    jz .copy_small
    call exec_copy_large
    jmp .image_ready
.copy_small:
    mov ax, STORE_SEG
    mov ds, ax
    mov si, SRC_CACHE_STORE
    call exec_copy_image
.image_ready:
    pop ds
    mov ax, [execl_argc]
    mov [es:worker_argc], ax
    mov si, EXEC_ARGS_OFFSET
    mov di, worker_args
    mov cx, [execl_arg_bytes]
    push ds
    push ss
    pop ds
    rep movsb
    pop ds
    call record_worker_command
    mov word [ss:WORKER_KIND_OFFSET+bx], 3
    mov word [bp+F_IP], run_entry
    mov word [bp+F_SP], WORKER_BYTES-2
    mov word [bp+F_FLAGS], 0x202
    jmp vfs_empty

exec_stage_path:
    call vfs_copy_path_from_si
    jmp exec_stage_folded

exec_stage_input:
    call vfs_copy_path_from_si.fold_input
exec_stage_folded:
    jc .done
    mov word [execl_large_break], 0
    call execl_stage_file
    jc .done
    cmp word [execl_large_break], 0
    jne .done
    mov si, SRC_CACHE_STORE
    cmp word [es:si+6], EXEC_HEAP_TAG
    je exec_validate_large
    jmp exec_validate
.done:
    ret

; Search the worker's inherited PATH for a bare name. Scan each component
; in the caller's arena, since the candidate buffer is reused for disk I/O.
execvp_stage:
    mov es, [user_alias+bx]
    mov di, vfs_input
    mov dx, [user_sizes+bx]
    call copy_user_path
    jc .missing
    mov di, vfs_input
    cmp byte [di], 0
    je .missing
.name_byte:
    mov al, [di]
    inc di
    cmp al, '/'
    je .direct
    test al, al
    jnz .name_byte

    ; PATH can move when the worker changes its private environment.
    mov si, worker_environment
.record:
    mov ax, [es:si]
    and ah, SHELL_VAR_LENGTH_HIGH
    cmp ax, 5
    jb .no_path
    mov di, si
    add di, ax
    cmp di, worker_environment+WORKER_ENV_BYTES-1
    jae .no_path
    cmp ax, 8
    jb .next_record
    cmp word [es:si+2], 'PA'
    jne .next_record
    cmp word [es:si+4], 'TH'
    jne .next_record
    cmp byte [es:si+6], 0
    jne .next_record
    cmp byte [es:di-1], 0
    jne .no_path
    add si, 7
    jmp .component
.next_record:
    mov si, di
    jmp .record
.no_path:
    jmp .direct
.component:
    mov di, vfs_input
.path_byte:
    es lodsb
    test al, al
    jz .candidate
    cmp al, ':'
    je .candidate
    cmp di, vfs_input+FILE_NAME-1
    jae .skip_component
    mov [di], al
    inc di
    jmp .path_byte
.candidate:
    dec si
    push si
    cmp di, vfs_input
    je .basename
    cmp byte [di-1], '/'
    je .basename
    mov byte [di], '/'
    inc di
.basename:
    mov cx, vfs_input+FILE_NAME
    sub cx, di
    jz .next
    mov si, [bp+F_SI]
    mov bx, [current]
    mov dx, [user_sizes+bx]
    call copy_user_path_bounded
    jc .next
    call exec_stage_input
    pop si
    jnc .found
    mov bx, [current]
    mov es, [user_alias+bx]
    jmp .separator
.next:
    pop si
.separator:
    es lodsb
    test al, al
    jnz .component
.missing:
    stc
.found:
    ret
.skip_component:
    es lodsb
    cmp al, ':'
    je .component
    test al, al
    jnz .skip_component
    jmp .missing
.direct:
    mov si, [bp+F_SI]
    jmp exec_stage_path

; Stage a native file in the shared executable cache. Only pin a spool
; record if it is already pinned for text or lacks other open references.
execl_stage_file:
    mov word [execl_record], 0
    call spool_path
    jc .ram
    call vfs_find_spool_file
    jc .done
    call spool_is_directory
    jne .bad
    call spool_read_exec_mode
    cmp al, SPOOL_EXEC_DENY
    je .bad
    mov cx, [es:di+SPOOL_LENGTH]
    cmp cx, EXEC_IMAGE_MAX
    ja execl_stage_large_spool
    call spool_exec_stage
    jc .done
    mov [execl_text_sum], ax
    mov si, bx
    shr si, 6
    cmp byte [ss:SPOOL_REFS+si-1], 0
    je .pin
    call spool_exec_busy
    jnc .ready
.pin:
    mov [execl_record], bx
.ready:
    clc
.done:
    ret
.ram:
    call fat_owns_path
    jnc execl_stage_fat
    call vfs_find_mutable_ram
    jc execl_stage_source
    cmp byte [es:di+FILE_KIND], FS_EXECUTABLE
    jne .bad
    mov cx, [es:di+FILE_LENGTH]
    cmp cx, FILE_CAPACITY
    ja .bad
    mov word [src_cache_lba], 0
    push ds
    push cx
    push es
    pop ds
    lea si, [di+FILE_DATA]
    mov di, SRC_CACHE_STORE
    rep movsb
    pop cx
    pop ds
    clc
    ret
.bad:
    stc
    ret

; Decode the packed extent before staging it. Small images use the
; storage shared by the source index, FAT, and CF data caches.
execl_stage_source:
    mov si, vfs_path
    call src_lookup_record
    jc .done
    cmp word [es:di+SRC_LENGTH], EXEC_IMAGE_MAX
    ja .record
    or bx, EXEC_SOURCE_BACKING
    mov [execl_record], bx
    call source_exec_stage
    mov [execl_text_sum], ax
    ret
.record:
    cmp byte [es:di], FS_EXECUTABLE
    jne .bad
    mov si, di
    call src_extent_fields
    jc .done
    cmp cx, EXEC_HEADER
    jb .bad
    mov si, di
    cmp cx, EXEC_IMAGE_MAX
    ja .large
    push word STORE_SEG
    pop es
    mov di, SRC_CACHE_STORE
    call cf_clear_read_caches
    jmp short .copy
.large:
    call exec_large_window
    jc .done
    xor di, di
.copy:
    mov ax, VFS_SOURCE
    call vfs_read_all
    jc .done
    mov cx, ax
    cmp cx, EXEC_IMAGE_MAX
    jbe .ready
    xor si, si
    jmp exec_validate_large
.ready:
    clc
.done:
    ret
.bad:
    stc
    ret

; Return the checksum and size of a small catalog executable in AX and CX.
source_exec_stage:
    push es
    push bx
    push dx
    push si
    push di
    mov si, bx
    and si, ~EXEC_SOURCE_BACKING
    cmp si, [src_count]
    jae .bad
    call src_record_address
    jc .done
    mov di, si
    cmp word [es:di+SRC_LENGTH], EXEC_IMAGE_MAX
    ja .bad
    call execl_stage_source.record
    jc .done
    test cl, 1
    jz .checksum
    mov byte [es:di], 0
.checksum:
    inc cx
    mov si, SRC_CACHE_STORE
    call disk_checksum_at
    dec cx
    clc
.done:
    pop di
    pop si
    pop dx
    pop bx
    pop es
    ret
.bad:
    stc
    jmp .done

cf_clear_read_caches:
    mov word [src_cache_lba], 0
    mov byte [fat_cache_valid], 0
    push cx
    push si
    xor si, si
    mov cx, CF_DATA_CACHE_SLOTS
.clear:
    mov word [cf_cache_lba+si], 0
    add si, 2
    loop .clear
    pop si
    pop cx
    ret

; Stage after the assembler work extents when they fit in RAM. Otherwise
; the assembler uses disk extents and the first work bank is available.
%if EXEC_HEAP_STAGE_BANK >= 0x100
    %error Extended native staging bank outside 286 memory
%endif
exec_large_window:
    cmp cx, EXEC_HEAP_IMAGE_MAX
%ifdef CF_SPLIT_EXEC
    jbe .size_ready
    cmp cx, SPLIT_EXEC_IMAGE_MAX
    ja .bad
    cmp word [boot_extended], SPLIT_EXEC_MIN_KIB
    jb .bad
.size_ready:
%else
    ja .bad
%endif
    cmp word [boot_high], 0
    je .bad
    mov al, EXEC_HEAP_STAGE_BANK
%ifdef CF_SPLIT_EXEC
    cmp word [boot_extended], (EXEC_HEAP_STAGE_BANK+1-0x10)*64
%else
    cmp word [boot_extended], EXEC_HEAP_STAGE_KIB
%endif
    jae .map
    mov al, SPOOL_WORK_RAM_BANK
    cmp word [boot_extended], EXEC_HEAP_STAGE_MIN_KIB
    jb .bad
.map:
    mov [GDT_DS:gdt+SPOOL_WORK_SEG+4], al
    push word SPOOL_WORK_SEG
    pop es
    clc
    ret
.bad:
    stc
    ret

execl_stage_large_spool:
    call exec_large_window
    jc .done
    push cx
    dec cx                       ; Round up without overflowing a full file.
    shr cx, 9
    inc cx
    call spool_data_lba
    xor di, di
    mov al, 0x20
    call ata_transfer
    pop cx
    jc .done
    xor si, si
    jmp exec_validate_large
.done:
    ret

exec_validate_large:
    push es
    call exec_large_window
    pop es
    jc .bad
    cmp word [es:si], EXEC_MAGIC
    jne .bad
    cmp word [es:si+6], EXEC_HEAP_TAG
    jne .bad
    mov ax, [es:si+2]
    test ax, ax
    jz .bad
    mov dx, cx
    sub dx, EXEC_HEADER
    jb .bad
    sub dx, ax
    jb .bad
%ifdef CF_SPLIT_EXEC
    test byte [es:si+5], SPLIT_EXEC_DATA_FLAG >> 8
    jnz .split
    cmp cx, EXEC_HEAP_IMAGE_MAX
    ja .bad
%endif
    cmp dx, FILE_CAPACITY+1
    ja .bad
    cmp dx, [es:si+4]
    jne .bad
    add ax, EXEC_HEAP_ORIGIN+1
.limit:
    and ax, -2
    cmp ax, [boot_worker_heap_limit]
    ja .bad
    mov word [execl_record], 0
    mov [execl_large_segment], es
    mov [execl_large_offset], si
    mov [execl_large_break], ax
    clc
    ret
.bad:
    stc
    ret

%ifdef CF_SPLIT_EXEC
exec_validate_large.split:
    cmp word [boot_extended], SPLIT_EXEC_MIN_KIB
    jb exec_validate_large.bad
    add ax, EXEC_HEAP_ORIGIN
    jc exec_validate_large.bad
    mov ax, [es:si+4]
    and ah, (SPLIT_EXEC_DATA_FLAG >> 8) - 1
    cmp ax, dx
    jb exec_validate_large.bad
    mov [execl_split_data], dx
    add ax, EXEC_HEAP_ORIGIN+1
    jmp exec_validate_large.limit
%endif

; DX is the reserved end of the first heap block, and ES is the worker.
exec_copy_large:
    mov cx, dx
    mov di, WORKER_BYTES
    sub cx, di
    xor ax, ax
    shr cx, 1
    rep stosw
    mov ax, [cs:execl_large_segment]
    mov ds, ax
    mov si, [cs:execl_large_offset]
%ifdef CF_SPLIT_EXEC
    test byte [si+5], SPLIT_EXEC_DATA_FLAG >> 8
    jnz exec_copy_split
%endif
    mov cx, [si+2]
    push word [si+4]
    add si, EXEC_HEADER
    mov di, EXEC_HEAP_ORIGIN
    rep movsb
    mov ax, di
    dec ax
    call worker_code_limit
    pop cx
    mov di, worker_literals
    rep movsb
.commit:
    mov [es:WORKER_ALLOC_END], dx
    sub dx, WORKER_BYTES
    or dx, 1
    mov [es:WORKER_BYTES], dx
    mov byte [es:worker_text], 0xe9
    mov word [es:worker_text+1], EXEC_HEAP_ORIGIN-worker_text-3
    ret

%ifdef CF_SPLIT_EXEC
exec_copy_split:
    push es
    push dx
    push si
    push ds
    mov ax, es
    mov ds, ax
    call worker_code_private
    xor si, si
    xor di, di
    mov cx, WORKER_BYTES/2
    rep movsw
    mov byte [es:worker_text], 0xe9
    mov word [es:worker_text+1], EXEC_HEAP_ORIGIN-worker_text-3
    pop ds
    pop si
    mov cx, [si+2]
    add si, EXEC_HEADER
    mov di, EXEC_HEAP_ORIGIN
    rep movsb
    mov ax, di
    dec ax
    call worker_code_limit
    mov cx, [cs:execl_split_data]
    pop dx
    pop es
    mov ax, dx
    dec ax
    mov [ss:WORKER_SPLIT_FLOOR+bx-2*TTY_COUNT], ax
    mov di, EXEC_HEAP_ORIGIN
    rep movsb
    jmp exec_copy_large.commit
%endif

execl_stage_fat:
    call fat_lookup
    jc .done
    cmp ax, FS_FAT
    jne .bad
    test si, si
    jnz .bad
    cmp cx, EXEC_HEADER
    jb .bad
    cmp cx, EXEC_IMAGE_MAX
    jbe .cached
    call exec_large_window
    jc .done
    xor di, di
    jmp .load
.cached:
    mov ax, STORE_SEG
    mov es, ax
    mov di, SRC_CACHE_STORE
.load:
    ; The executable staging area covers the FAT and CF caches.
    ; Read FAT sectors directly into the kernel bounce buffer.
    mov byte [fat_cache_bypass], 1
    call cf_clear_read_caches
    push bp
    push cx
    mov bp, bx
    dec cx
    shr cx, 9
    inc cx
    xor si, si
.sector:
    push cx
    push si
    push di
    mov bx, bp
    mov ax, si
    xor dx, dx
    call fat_load_sector
    pop di
    jc .unreadable
    test ax, ax
    jz .unreadable
    mov si, fat_buffer
    mov cx, 256
    rep movsw
    pop si
    inc si
    pop cx
    loop .sector
    clc
.restore:
    pop cx
    pop bp
    mov byte [fat_cache_bypass], 0
    jc .done
    cmp cx, EXEC_IMAGE_MAX
    ja .extended
    clc
.done:
    ret
.extended:
    xor si, si
    jmp exec_validate_large
.unreadable:
    pop si
    pop cx
    stc
    jmp .restore
.bad:
    stc
    ret

%macro execl_bss 0
execl_argc resw 1
execl_limit resw 1
execl_arg_bytes resw 1
execl_record resw 1
execl_text_sum resw 1
%ifdef CF_SPLIT_EXEC
execl_split_data resw 1
%endif
execl_large_break resw 1
; Large images do not pin a spool checksum. Argument validation has
; already finished before a staged image records its source offset.
execl_large_segment equ execl_text_sum
execl_large_offset equ execl_limit
%endmacro
