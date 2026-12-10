; Called with the executable in ES:SI and its byte length in CX.
exec_validate:
    push ax
    cmp cx, EXEC_HEADER
    jb .bad
    cmp cx, EXEC_IMAGE_MAX
    ja .bad
    cmp word [es:si], EXEC_MAGIC
    jne .bad
    mov dx, [es:si+2]
    test dx, dx
    jz .bad
    mov ax, [es:si+6]
    mov di, EXEC_TEXT_BYTES
    cmp ax, EXEC_TAG
    je .size
    cmp ax, EXEC_CF_V8_TAG
    je .size
    cmp ax, EXEC_CF_V7_TAG
    je .size
    mov di, EXEC_CF_V6_TEXT_BYTES
    cmp ax, EXEC_CF_V6_TAG
    je .size
    mov di, EXEC_CF_V5_TEXT_BYTES
    cmp ax, EXEC_CF_V5_TAG
    je .size
    mov di, EXEC_PREVIOUS_TEXT_BYTES
    cmp ax, EXEC_PREVIOUS_TAG
    je .size
    mov di, EXEC_LEGACY_TEXT_BYTES
    cmp ax, EXEC_LEGACY_TAG
    jne .bad
.size:
    cmp dx, di
    ja .bad
    mov di, [es:si+4]
    cmp di, executable_end-literal_buffer
    ja .bad
    add dx, di
    add dx, EXEC_HEADER
    cmp dx, cx
    jne .bad
    pop ax
    clc
    ret
.bad:
    pop ax
    stc
    ret

; Deploy a validated DS:SI executable into the worker segment in ES.
exec_copy_image:
    mov cx, [si+2]
    mov dx, [si+4]
    mov di, worker_literals
    cmp word [si+6], EXEC_TAG
    je .copy
    cmp word [si+6], EXEC_CF_V8_TAG
    je .copy
    cmp word [si+6], EXEC_CF_V7_TAG
    je .copy
    ; Install libc at the original address, then clear the literal sector.
    ; A v6 literal sector covers the current address of the libc extension.
    mov di, EXEC_CF_V5_EXT
    cmp word [si+6], EXEC_CF_V6_TAG
    jne .restore_libc
    mov di, EXEC_CF_V6_EXT
.restore_libc:
    pusha
    push ds
    mov ax, STORE_SEG
    mov ds, ax
    mov si, VFS_WORKER_EXT
    lea ax, [di+worker_getchar_dispatch_offset]
    mov [es:worker_getchar_operand], ax
    mov cx, worker_extensions_bytes
    rep movsb
    add di, 512-worker_extensions_bytes
    xor ax, ax
    mov cx, 256
    rep stosw
    pop ds
    popa
    add di, 512
    cmp word [si+6], EXEC_CF_V6_TAG
    je .copy
    cmp word [si+6], EXEC_CF_V5_TAG
    je .copy
    mov di, worker_text+EXEC_PREVIOUS_TEXT_BYTES
    cmp word [si+6], EXEC_LEGACY_TAG
    jne .copy
    sub di, EXEC_PREVIOUS_TEXT_BYTES-EXEC_LEGACY_TEXT_BYTES
.copy:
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
    jb syscall.invalid
    mov cx, [bp+F_CX]
    dec cx
    cmp cx, EXEC_ARG_COUNT-1
    ja syscall.invalid
    inc cx
    mov [execl_argc], cx
    mov es, [user_alias+bx]
    mov dx, [user_sizes+bx]
    mov [execl_limit], dx
    mov ax, cx
    shl ax, 1
    add ax, [bp+F_DX]
    jc syscall.invalid
    sub dx, 2
    cmp ax, dx
    ja syscall.invalid
    mov bx, ax
    mov di, EXEC_ARGS_OFFSET
.argument:
    sub bx, 2
    mov si, [es:bx]
    call execl_copy_arg
    jc syscall.invalid
    loop .argument
    mov bx, [execl_argc]
    shl bx, 1
    add bx, [bp+F_DX]
    mov si, [es:bx]
    jmp execl_ready

; SI is the pathname and DX is a forward, null-terminated argv vector.
proc_execv:
    cmp bx, 2*TTY_COUNT
    jb syscall.invalid
    mov es, [user_alias+bx]
    mov ax, [user_sizes+bx]
    mov [execl_limit], ax
    mov bx, [bp+F_DX]
    test bx, bx
    jz syscall.invalid
    mov dx, EXEC_ARG_COUNT+1
    mov ax, bx
    sub ax, worker_argv
    cmp ax, (EXEC_ARG_COUNT-1)*2
    ja .prepare
    ; The startup vector predates execv and pads unused entries with "".
    ; Use argc when a caller forwards all or part of that vector.
    test al, 1
    jnz syscall.invalid
    shr ax, 1
    mov dx, [es:worker_argc]
    sub dx, ax
    jbe syscall.invalid
.prepare:
    xor cx, cx
    mov di, EXEC_ARGS_OFFSET
.argument:
    mov ax, [execl_limit]
    sub ax, 2
    cmp bx, ax
    ja syscall.invalid
    mov si, [es:bx]
    test si, si
    jz .finish
    cmp cx, EXEC_ARG_COUNT
    jae syscall.invalid
    call execl_copy_arg
    jc syscall.invalid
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
    jz syscall.invalid
    mov bx, [current]
    cmp word [bp+F_AX], SYS_EXECVP
    je .search
    call exec_stage_path
    jmp .staged
.search:
    call execvp_stage
.staged:
    jc syscall.invalid

    ; Validation and disk I/O are complete. Keep the PID, cwd, and file
    ; descriptors. The built-in stdin buffer also belongs to the process.
    mov bx, [current]
    call vga_drop_owner
    call spool_exec_release
    mov si, [execl_record]
    test si, si
    jz .arena
    mov [ss:EXEC_SPOOL+bx-2*TTY_COUNT], si
    mov ax, [execl_text_sum]
    mov [ss:SWAP_TEXT_SUM+bx-2*TTY_COUNT], ax
    shr si, 6
    inc byte [ss:SPOOL_REFS+si-1]
.arena:
    cmp word [ss:WORKER_BREAKS+bx-2*TTY_COUNT], 0
    je .load_template
    push ds
    pop es
    mov dx, WORKER_BYTES
    mov [ss:WORKER_BREAKS+bx-2*TTY_COUNT], dx
    call worker_data_limit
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
    mov ax, STORE_SEG
    mov ds, ax
    mov si, SRC_CACHE_STORE
    call exec_copy_image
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
    call execl_stage_file
    jc .done
    mov si, SRC_CACHE_STORE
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

    ; HOME and PATH are the first two environment records. Verify the
    ; second record's name and bounds before reading its value.
    xor ax, ax
    mov al, [es:worker_environment]
    cmp al, 8
    jb .direct
    mov si, ax
    add si, worker_environment
    mov al, [es:si]
    cmp al, 8
    jb .direct
    add ax, si
    cmp ax, worker_environment+WORKER_ENV_BYTES
    jae .direct
    mov di, ax
    cmp byte [es:di-1], 0
    jne .direct
    cmp word [es:si+2], 'PA'
    jne .direct
    cmp word [es:si+4], 'TH'
    jne .direct
    cmp byte [es:si+6], 0
    jne .direct
    add si, 7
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
    mov cx, [es:di+SPOOL_LENGTH]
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
    jc .done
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
    ja .bad
    ; The executable staging area covers the FAT and CF caches.
    ; Read FAT sectors directly into the kernel bounce buffer.
    mov byte [fat_cache_bypass], 1
    mov word [src_cache_lba], 0
    xor si, si
.invalidate:
    mov word [cf_cache_lba+si], 0
    add si, 2
    cmp si, CF_DATA_CACHE_SLOTS*2
    jb .invalidate
    push bp
    push cx
    mov bp, bx
    add cx, 511
    shr cx, 9
    mov ax, STORE_SEG
    mov es, ax
    mov di, SRC_CACHE_STORE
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
.done:
    ret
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
%endmacro
