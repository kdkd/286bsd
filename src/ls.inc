%define LS_ALL 1
%define LS_DOTS 2
%define LS_MARK 4
%define LS_LONG 8
%define LS_COLUMNS 16
%define LS_REVERSE 32
%define LS_MTIME 64
%define LS_SIZE 128
%define LS_FULL_TIME 1
%define LS_NO_SORT 2
%define LS_RECURSIVE 4
%define LS_HUMAN_SIZE 8
%define LS_DEPTH_LIMIT 16
%define LS_DIR_SUFFIX 32
%define LS_ACROSS 64
%define LS_COMMAS 128
%define LS_COLOR 1
%define LS_PRINTABLE 2
%define LS_BLOCKS 4
%define LS_KIB 8
%define LS_OCTAL 16
%define LS_C_ESCAPE 32
%define LS_NO_AUTO_DOTS 64
%define LS_ESCAPE_MASK (LS_OCTAL | LS_C_ESCAPE)
%define LS_NAME_MASK (LS_PRINTABLE | LS_ESCAPE_MASK)
%define LS_BLOCK_WIDTH 8
%define LS_RECENT_DAYS 182
%define LSE_LOW 2
%define LSE_HIGH 4
%define LSE_KIND 6
%define LSE_TIME 7
%define LSE_DATE 9
%define LSE_NAME 11

cmd_ls:
    mov ax, 1
    call shell_terminal_descriptor
    xor bx, bx
    mov [U(ls_output_kind)], al
    mov byte [U(ls_name_flags)], 0
    test al, al
    jne .flags
    or bl, LS_COLUMNS
    mov byte [U(ls_name_flags)], LS_PRINTABLE
.flags:
    mov [U(ls_flags)], bl
    mov byte [U(ls_extended_flags)], 0
    mov byte [U(ls_directory_only)], 0
    mov word [U(ls_arena_base)], U(cc_source)
    mov byte [U(ls_depth)], 0
    mov byte [U(ls_result)], 0
.operand:
    cmp byte [si], '-'
    jne .end_flags
    cmp byte [si+1], ' '
    ja .option_start
.end_flags:
    jmp near .path
.option_start:
    inc si
    cmp byte [si], '-'
    jne .flag
    cmp byte [si+1], ' '
    ja .flag
    inc si
    jmp .end_flags
.flag:
    lodsb
    cmp al, ' '
    jbe .next_operand
    cmp al, 'd'
    je .directory
    cmp al, 'G'
    je .color
    cmp al, 'q'
    je .printable
    cmp al, 'B'
    je .octal
    cmp al, 'b'
    je .c_escape
    cmp al, 'w'
    je .raw
    cmp al, 'I'
    je .no_auto_dots
    cmp al, 's'
    je .blocks
    cmp al, 'k'
    je .kib
    mov bx, U(ls_options)
.option:
    cmp al, [bx]
    je .apply
    add bx, 5
    cmp byte [bx], 0
    jne .option
    jmp ls_bad_usage
.apply:
    mov ax, [bx+1]
    and [U(ls_flags)], ax
    mov ax, [bx+3]
    or [U(ls_flags)], ax
    jmp .flag
.directory:
    mov byte [U(ls_directory_only)], 1
    jmp .flag
.color:
    cmp byte [U(ls_output_kind)], 0
    jne .flag
    or byte [U(ls_name_flags)], LS_COLOR
    jmp .flag
.printable:
    mov al, LS_PRINTABLE
    jmp short .name_style
.octal:
    mov al, LS_OCTAL
    jmp short .name_style
.c_escape:
    mov al, LS_C_ESCAPE
    jmp short .name_style
.raw:
    xor al, al
.name_style:
    and byte [U(ls_name_flags)], ~LS_NAME_MASK
    or [U(ls_name_flags)], al
    jmp .flag
.no_auto_dots:
    or byte [U(ls_name_flags)], LS_NO_AUTO_DOTS
    jmp .flag
.blocks:
    or byte [U(ls_name_flags)], LS_BLOCKS
    jmp .flag
.kib:
    or byte [U(ls_name_flags)], LS_KIB
    and byte [U(ls_extended_flags)], 0xff ^ LS_HUMAN_SIZE
    jmp .flag
.next_operand:
    test al, al
    jnz .whitespace
    dec si
.whitespace:
    call skip_spaces
    jmp .operand
.path:
    test byte [U(ls_name_flags)], LS_NO_AUTO_DOTS
    jnz .layout
    xor bx, bx
    sys SYS_IDENTITY
    cmp ax, 1
    jne .layout
    or byte [U(ls_flags)], LS_ALL
.layout:
    test byte [U(ls_extended_flags)], LS_COMMAS
    jz .ordinary
    sys SYS_TERMSIZE
    mov [U(ls_comma_width)], ax
.ordinary:
%ifdef CF_COMMAND_OVERLAYS
    call ls_clock_snapshot
%endif
    call skip_spaces
    cmp byte [si], 0
    je ls_single
    call shell_path_quoted
    jc .word
    mov di, si
.plain:
    mov al, [di]
    test al, al
    jz ls_single
    inc di
    cmp al, ' '
    ja .plain
    ; Preserve the shell's unquoted spelling of an existing path with spaces.
    push si
    mov al, 1
    xchg al, [U(ls_directory_only)]
    push ax
    mov word [U(listing_consumer)], U(ok)
    call ls_scan
    pop dx
    mov [U(ls_directory_only)], dl
    pop si
    test ax, ax
    jz ls_single
.word:
    call shell_path_word
    jc ls_bad_usage
    cmp byte [si], 0
    jne ls_batch
    mov si, dx
    jmp ls_single
ls_bad_usage:
    mov si, U(ls_usage)
    call ls_print_error
    mov ax, 2
    ret

; Collect metadata for each operand with directory traversal disabled.
ls_batch:
    call ls_reset
    mov al, 1
    xchg al, [U(ls_directory_only)]
    push ax
.operand:
    push si
    mov [U(ls_operand)], dx
    mov si, dx
    mov word [U(listing_consumer)], U(ls_collect_operand)
    call ls_scan
    test ax, ax
    jz .next
    call ls_path_error
    mov [U(ls_result)], al
.next:
    pop si
    cmp byte [si], 0
    je .collected
    call shell_path_word
    jnc .operand
    pop ax
    mov [U(ls_directory_only)], al
    jmp ls_bad_usage
.collected:
    pop ax
    mov [U(ls_directory_only)], al
    test al, al
    jnz .files
    call ls_split_directories
.files:
    call ls_emit
    cmp byte [U(ls_directory_only)], 0
    jne .done
    mov si, U(ls_directories)
    cmp byte [si], 0
    je .done
    cmp word [U(ls_count)], 0
    je .directory
    say newline
    mov si, U(ls_directories)
.directory:
    test byte [U(ls_extended_flags)], LS_RECURSIVE
    jnz .list_directory
    call ls_print_heading
.list_directory:
    push si
    call ls_single
    test ax, ax
    jz .advance
    mov [U(ls_result)], al
.advance:
    pop si
.skip_name:
    lodsb
    test al, al
    jnz .skip_name
    cmp byte [si], 0
    je .done
    push si
    say newline
    pop si
    jmp .directory
.done:
    xor ax, ax
    mov al, [U(ls_result)]
    ret

; Keep sorted directory names in scratch memory while their entries are read.
; Names plus terminators fit in the original command line's byte budget.
ls_split_directories:
    mov word [U(ls_width)], 0
    mov di, U(ls_directories)
    mov bx, U(ls_head)
.next:
    mov bp, [bx]
    test bp, bp
    jz .done
    lea si, [bp+LSE_NAME]
    cmp byte [bp+LSE_KIND], FS_DIR
    jne .file
    call copy_string
    mov ax, [bp]
    mov [bx], ax
    dec word [U(ls_count)]
    jmp .next
.file:
    call ls_display_width
    call ls_block_width
    cmp ax, [U(ls_width)]
    jbe .advance
    mov [U(ls_width)], ax
.advance:
    mov bx, bp
    jmp .next
.done:
    mov byte [di], 0
    ret

ls_collect_operand:
    push si
    mov si, [U(ls_operand)]
    call ls_collect
    pop si
    ret

ls_single:
    call ls_tree
    test ax, ax
    jnz .done
    mov al, [U(ls_result)]
.done:
    ret

ls_tree:
    mov [U(ls_operand)], si
    call ls_reset
    mov word [U(listing_consumer)], U(ls_collect)
    call ls_scan
    test ax, ax
    jnz ls_path_error
    call ls_recursive_enabled
    jz .dots
    mov si, [U(ls_operand)]
    call ls_print_heading
.dots:
    mov bx, U(ls_collect)
    test byte [U(ls_extended_flags)], LS_NO_SORT
    jz .sorted_dots
    ; Prepend synthetic dot entries before the records from the directory.
    push word [U(ls_head)]
    mov word [U(ls_head)], 0
    mov word [U(ls_tail)], U(ls_head)
    call ls_dot_entries
    pop dx
    mov bx, [U(ls_tail)]
    mov [bx], dx
    jmp .collected
.sorted_dots:
    call ls_dot_entries
.collected:
    cmp byte [U(ls_overflow)], 0
    jne .stream
    mov al, [U(ls_is_directory)]
    cmp al, [U(ls_directory_only)]
    jbe .emit
    test byte [U(ls_name_flags)], LS_BLOCKS
    jnz .total
    test byte [U(ls_flags)], LS_LONG
    jz .emit
.total:
    call ls_block_total
.emit:
    call ls_emit
    call ls_recursive_enabled
    jz ok
    jmp ls_children
.stream:
    mov bx, U(ls_stream)
    call ls_dot_entries
    mov word [U(listing_consumer)], U(ls_stream)
    mov si, [U(ls_operand)]
    call ls_scan
    call ls_comma_finish
    test ax, ax
    jnz ls_path_error
    call ls_recursive_enabled
    jz ok
    mov si, U(ls_entries_limit)
    jmp ls_walk_error

ls_recursive_enabled:
    cmp byte [U(ls_is_directory)], 0
    je .done
    cmp byte [U(ls_directory_only)], 0
    jne .disabled
    test byte [U(ls_extended_flags)], LS_RECURSIVE
.done:
    ret
.disabled:
    xor ax, ax
    ret

ls_print_heading:
    push si
    call ls_default_operand
    call ls_print_name
    say ls_heading
    pop si
    ret

ls_default_operand:
    cmp byte [si], 0
    jne .done
    mov si, U(ls_dots)+1
.done:
    ret

; Preserve the parent's records while each child uses the rest of the arena.
ls_children:
    mov si, [U(ls_operand)]
    call ls_default_operand
    call ls_name_length
    cmp ax, FILE_NAME
    jb .prefix
    mov si, U(path_buf)
.prefix:
    mov di, U(ls_recursive_path)
    call copy_string
    dec di
    cmp byte [di-1], '/'
    je .list
    mov al, '/'
    stosb
.list:
    push word [U(ls_arena_base)]
    mov bp, [U(ls_end)]
    mov bx, [U(ls_head)]
.next:
    test bx, bx
    jz .done
    cmp byte [bx+LSE_KIND], FS_DIR
    jne .advance
    lea si, [bx+LSE_NAME]
    cmp byte [si], '.'
    jne .length
    cmp byte [si+1], 0
    je .advance
    cmp word [si+1], '.'
    je .advance
.length:
    call ls_name_length
    add ax, di
    cmp ax, U(ls_recursive_path)+FILE_NAME
    jae .limit
    cmp byte [U(ls_depth)], LS_DEPTH_LIMIT
    jae .limit
    push bx
    push di
    push bp
    call copy_string
    say newline
    mov si, U(ls_recursive_path)
    mov [U(ls_arena_base)], bp
    inc byte [U(ls_depth)]
    call ls_tree
    dec byte [U(ls_depth)]
    test ax, ax
    jz .listed
    mov [U(ls_result)], al
.listed:
    pop bp
    pop di
    pop bx
.advance:
    mov bx, [bx]
    jmp .next
.limit:
    push bx
    mov si, U(ls_path_limit)
    call ls_walk_error
    pop bx
    jmp .advance
.done:
    pop word [U(ls_arena_base)]
    jmp ok

ls_walk_error:
    call ls_print_error
    mov byte [U(ls_result)], 1
    mov ax, 1
    ret

ls_reset:
    mov word [U(ls_head)], 0
    mov word [U(ls_tail)], U(ls_head)
    mov word [U(ls_count)], 0
    mov word [U(ls_width)], 0
    mov word [U(ls_comma_column)], 0
    mov ax, [U(ls_arena_base)]
    mov [U(ls_end)], ax
    mov byte [U(ls_overflow)], 0
    ret

ls_scan:
    call ls_list
    mov word [U(listing_consumer)], 0
    ret

ls_path_error:
    mov si, U(ls_error_prefix)
    call ls_print_error
    mov si, [U(ls_operand)]
    call ls_print_error
    mov si, U(ls_error_message)
    call ls_print_error
    mov ax, 1
    ret

ls_print_error:
    call ls_name_length
    mov dx, si
    mov cx, ax
    jmp write_stderr_span

ls_dot_entries:
    cmp byte [U(ls_is_directory)], 0
    je .done
    cmp byte [U(ls_directory_only)], 0
    jne .done
    test byte [U(ls_flags)], LS_DOTS
    jz .done
    mov word [U(ls_date)], 0
    xor ax, ax
    xor cx, cx
    mov dx, FS_DIR
    mov si, U(ls_dots)+1
    call bx
    mov si, U(ls_dots)
    call bx
.done:
    ret

ls_visible:
    cmp byte [si], '.'
    jne .show
    test byte [U(ls_flags)], LS_ALL
    jnz .show
    cmp byte [U(ls_is_directory)], 0
    je .show
    cmp byte [U(ls_directory_only)], 0
    jne .show
    stc
    ret
.show:
    clc
    ret

; Collect variable-length records in the idle compiler source buffer.
; Link each record in the selected order during the directory scan.
ls_collect:
    pusha
    call ls_visible
    jc .done
    mov bp, [U(ls_end)]
    cmp bp, U(cc_source)+CC_SOURCE_MAX-LSE_NAME
    ja .overflow
    mov [bp+LSE_LOW], cx
    mov [bp+LSE_HIGH], ax
    mov [bp+LSE_KIND], dl
    mov ax, [U(ls_time)]
    mov [bp+LSE_TIME], ax
    mov ax, [U(ls_date)]
    mov [bp+LSE_DATE], ax
    call ls_name_length
    lea dx, [bp+LSE_NAME+1]
    add dx, ax
    cmp dx, U(cc_source)+CC_SOURCE_MAX+1
    ja .overflow
    mov [U(ls_end)], dx
    call ls_display_width
    call ls_block_width
    cmp ax, [U(ls_width)]
    jbe .store
    mov [U(ls_width)], ax
.store:
    lea di, [bp+LSE_NAME]
    call copy_string
    inc word [U(ls_count)]
    mov bx, U(ls_head)
    test byte [U(ls_extended_flags)], LS_NO_SORT
    jz .find
    mov bx, [U(ls_tail)]
    mov [U(ls_tail)], bp
    jmp .insert
.find:
    mov di, [bx]
    test di, di
    jz .insert
    test byte [U(ls_flags)], LS_MTIME
    jz .by_size
    mov ax, [bp+LSE_DATE]
    cmp ax, [di+LSE_DATE]
    ja .less
    jb .greater
    test ax, ax
    jz .by_name
    mov ax, [bp+LSE_TIME]
    cmp ax, [di+LSE_TIME]
    ja .less
    jb .greater
    jmp .by_name
.by_size:
    test byte [U(ls_flags)], LS_SIZE
    jz .by_name
    mov ax, [bp+LSE_HIGH]
    cmp ax, [di+LSE_HIGH]
    ja .less
    jb .greater
    mov ax, [bp+LSE_LOW]
    cmp ax, [di+LSE_LOW]
    ja .less
    jb .greater
.by_name:
    lea si, [bp+LSE_NAME]
    add di, LSE_NAME
.compare:
    lodsb
    cmp al, [di]
    jb .less
    ja .greater
    inc di
    test al, al
    jnz .compare
.advance:
    mov bx, [bx]
    jmp .find
.less:
    test byte [U(ls_flags)], LS_REVERSE
    jnz .advance
    jmp .insert
.greater:
    test byte [U(ls_flags)], LS_REVERSE
    jz .advance
.insert:
    mov ax, [bx]
    mov [bp], ax
    mov [bx], bp
    jmp .done
.overflow:
    mov byte [U(ls_overflow)], 1
.done:
    popa
    xor ax, ax
    ret

ls_emit:
    cmp word [U(ls_head)], 0
    je ok
    test byte [U(ls_extended_flags)], LS_COMMAS
    jnz ls_comma_list
    test byte [U(ls_flags)], LS_COLUMNS
    jz .single
    add word [U(ls_width)], 2
    test byte [U(ls_flags)], LS_MARK
    jz .measure
    inc word [U(ls_width)]
.measure:
    sys SYS_TERMSIZE
    xor dx, dx
    div word [U(ls_width)]
    cmp ax, 2
    jae .multiple
    jmp near .single
.multiple:
    test byte [U(ls_extended_flags)], LS_ACROSS
    jnz .across
    mov bx, ax
    mov ax, [U(ls_count)]
    add ax, bx
    dec ax
    xor dx, dx
    div bx
    mov [U(ls_rows)], ax
    mov dx, ax
    mov si, [U(ls_head)]
.row:
    push dx
    push si
    mov bx, si
.column:
    call ls_record
    mov si, bx
    mov cx, [U(ls_rows)]
.skip:
    mov si, [si]
    test si, si
    jz .end_row
    loop .skip
    push si
    call ls_padding
    pop bx
    jmp .column
.end_row:
    say newline
    pop si
    mov si, [si]
    pop dx
    dec dx
    jnz .row
    jmp ok
.across:
    mov [U(ls_rows)], ax
    mov bx, [U(ls_head)]
.across_row:
    mov cx, [U(ls_rows)]
.across_item:
    push cx
    call ls_record
    pop cx
    mov si, [bx]
    test si, si
    jz .across_end
    dec cx
    jz .across_next
    push cx
    push si
    call ls_padding
    pop bx
    pop cx
    jmp .across_item
.across_next:
    push si
    say newline
    pop bx
    jmp .across_row
.across_end:
    say newline
    jmp ok
.single:
    mov bx, [U(ls_head)]
.line:
    call ls_record
    push bx
    say newline
    pop bx
    mov bx, [bx]
    test bx, bx
    jnz .line
    jmp ok

ls_padding:
    lea si, [bx+LSE_NAME]
    call ls_display_width
    call ls_block_width
    mov cx, [U(ls_width)]
    sub cx, ax
    xor dx, dx
    mov dl, [bx+LSE_KIND]
    call ls_suffix
    test al, al
    jz .space
    dec cx
.space:
    push cx
    call print_space
    pop cx
    loop .space
    ret

ls_name_length:
    push bx
    mov bx, si
.next:
    cmp byte [bx], 0
    je .end
    inc bx
    jmp .next
.end:
    mov ax, bx
    sub ax, si
    pop bx
    ret

ls_record:
    push bx
    mov cx, [bx+LSE_LOW]
    mov ax, [bx+LSE_HIGH]
    xor dx, dx
    mov dl, [bx+LSE_KIND]
    mov si, [bx+LSE_TIME]
    mov [U(ls_time)], si
    mov si, [bx+LSE_DATE]
    mov [U(ls_date)], si
    lea si, [bx+LSE_NAME]
    call ls_print_item
    pop bx
    ret

ls_comma_list:
    mov bx, [U(ls_head)]
.item:
    call ls_record
    mov bx, [bx]
    test bx, bx
    jnz .item
    xor ax, ax
ls_comma_finish:
    cmp word [U(ls_comma_column)], 0
    je .done
    push ax
    say newline
    pop ax
.done:
    ret

; SI is the name and DX its kind. Keep room for the next separator.
ls_comma_prefix:
    pusha
    call ls_display_width
    call ls_block_width
    mov bx, ax
    call ls_suffix
    test al, al
    jz .measure
    inc bx
.measure:
    mov cx, [U(ls_comma_column)]
    jcxz .start
    lea cx, [bx+2]
    add cx, [U(ls_comma_column)]
    push bx
    push cx
    mov al, ','
    call print_char
    pop cx
    pop bx
    cmp cx, [U(ls_comma_width)]
    jae .wrap
    mov [U(ls_comma_column)], cx
    call print_space
    jmp .done
.wrap:
    push bx
    say newline
    pop bx
.start:
    mov [U(ls_comma_column)], bx
.done:
    popa
    ret

ls_stream:
    pusha
    call ls_visible
    jc .done
    call ls_print_item
    test byte [U(ls_extended_flags)], LS_COMMAS
    jnz .done
    say newline
.done:
    popa
    xor ax, ax
    ret

ls_print_item:
    test byte [U(ls_extended_flags)], LS_COMMAS
    jz .mode_check
    call ls_comma_prefix
.mode_check:
    push si
    push dx
    test byte [U(ls_name_flags)], LS_BLOCKS
    jz .long
    push dx
    push ax
    push cx
    call ls_block_count
    call ls_block_units
    mov cx, LS_BLOCK_WIDTH-1
    call pager_dword_field
    call print_space
    pop cx
    pop ax
    pop dx
.long:
    test byte [U(ls_flags)], LS_LONG
    jz .name
    push ax
    push cx
    call ls_entry_mode
    call print
    pop ax
    pop dx
    call ls_print_size
    call print_space
    call ls_print_mtime
.name:
    pop dx
    pop si
    push dx
    call ls_color_name
    pop dx
    call ls_suffix
    test al, al
    jnz print_char
    ret

ls_block_width:
    test byte [U(ls_name_flags)], LS_BLOCKS
    jz .done
    add ax, LS_BLOCK_WIDTH
.done:
    ret

; Convert the byte count in AX:CX to logical 512-byte blocks in DX:AX.
ls_block_count:
    xchg ax, cx
    add ax, 511
    adc cx, 0
    rcr cx, 1
    rcr ax, 1
    mov dx, cx
    mov cx, 8
.shift:
    shr dx, 1
    rcr ax, 1
    loop .shift
    ret

; Convert a 512-byte block count to 1 KiB units, rounding up.
ls_block_units:
    test byte [U(ls_name_flags)], LS_KIB
    jz .done
    shr dx, 1
    rcr ax, 1
    adc ax, 0
    adc dx, 0
.done:
    ret

ls_block_total:
    pusha
    xor di, di
    xor bp, bp
    mov si, [U(ls_head)]
.next:
    test si, si
    jz .print
    mov ax, [si+LSE_HIGH]
    mov cx, [si+LSE_LOW]
    call ls_block_count
    add di, ax
    adc bp, dx
    mov si, [si]
    jmp .next
.print:
    say ls_total
    mov ax, di
    mov dx, bp
    call ls_block_units
    xor cx, cx
    call pager_dword_field
    say newline
    popa
    ret

ls_color_name:
    test byte [U(ls_name_flags)], LS_COLOR
    jz ls_print_name
    mov bx, U(ls_dir_color)
    cmp dx, FS_DIR
    je .colored
    mov bx, U(ls_exec_color)
    cmp dx, FS_COMMAND
    je .colored
    cmp dx, FS_EXECUTABLE
    je .colored
    cmp dx, FS_SPOOL_EXECUTABLE
    jne ls_print_name
.colored:
    push si
    mov si, bx
    call print
    pop si
    call ls_print_name
    mov si, U(ls_color_reset)
    jmp print

ls_print_name:
    test byte [U(ls_name_flags)], LS_NAME_MASK
    jz print
    mov bx, si
.scan:
    mov al, [bx]
    test al, al
    jz print
    call ls_name_byte
    cmp ah, 1
    jne .byte
    cmp al, [bx]
    jne .byte
    inc bx
    jmp .scan
.byte:
    lodsb
    test al, al
    jz .done
    call ls_name_byte
    cmp ah, 1
    je .emit
    mov [U(ls_escape_bytes)+1], al
    mov bx, 2
    cmp ah, bl
    je .escape
    mov ah, al
    shr al, 6
    add al, '0'
    mov [U(ls_escape_bytes)+1], al
    mov al, ah
    shr al, 3
    and al, 7
    add al, '0'
    mov [U(ls_escape_bytes)+2], al
    mov al, ah
    and al, 7
    add al, '0'
    mov [U(ls_escape_bytes)+3], al
    mov bl, 4
.escape:
    mov dx, U(ls_escape_bytes)
    call write_bytes
    jmp .byte
.emit:
    call print_char
    jmp .byte
.done:
    ret

ls_display_width:
    test byte [U(ls_name_flags)], LS_ESCAPE_MASK
    jz ls_name_length
    push si
    push bx
    xor bx, bx
.byte:
    lodsb
    test al, al
    jz .done
    call ls_name_byte
    mov al, ah
    xor ah, ah
    add bx, ax
    jmp .byte
.done:
    mov ax, bx
    pop bx
    pop si
    ret

; AH is the printed width. AL holds the character or its escape code.
ls_name_byte:
    mov ah, 1
    cmp al, ' '
    jb .nongraphic
    cmp al, 126
    ja .nongraphic
    cmp al, 92
    je .quoted
    cmp al, '"'
    jne .done
.quoted:
    test byte [U(ls_name_flags)], LS_ESCAPE_MASK
    jnz .escape
    ret
.nongraphic:
    test byte [U(ls_name_flags)], LS_PRINTABLE
    jz .escape
    mov al, '?'
    ret
.escape:
    mov ah, 4
    test byte [U(ls_name_flags)], LS_C_ESCAPE
    jz .done
    cmp al, '"'
    je .short_escape
    cmp al, 92
    je .short_escape
    cmp al, 7
    jb .done
    cmp al, 13
    ja .done
    push bx
    xor bx, bx
    mov bl, al
    mov al, [U(ls_c_escapes)+bx-7]
    pop bx
.short_escape:
    mov ah, 2
.done:
    ret

ls_c_escapes db "abtnvfr"
ls_escape_bytes db 92,0,0,0

; Print a 32-bit size in bytes or rounded binary units.
ls_print_size:
    test byte [U(ls_extended_flags)], LS_HUMAN_SIZE
    jnz .human
    mov cx, 10
    jmp pager_dword_field
.human:
    test dx, dx
    jnz .scaled
    cmp ax, 1024
    jae .scaled
    mov cx, 4
    jmp pager_dword_field
.scaled:
    push bp
    xor bp, bp
.scale:
    mov bx, ax
    and bx, 1023
    mov cx, 10
.divide:
    shr dx, 1
    rcr ax, 1
    loop .divide
    inc bp
    test dx, dx
    jnz .scale
    cmp ax, 1024
    jae .scale
    cmp ax, 10
    jae .round_integer
    mov si, ax
    imul ax, bx, byte 10
    add ax, 512
    mov cl, 10
    shr ax, cl
    cmp ax, 10
    jb .decimal
    inc si
    xor ax, ax
    cmp si, 10
    jb .decimal
    mov ax, si
    jmp .integer
.decimal:
    push ax
    mov ax, si
    call print_number
    mov al, '.'
    call print_char
    pop ax
    add al, '0'
    call print_char
    jmp .unit
.round_integer:
    cmp bx, 512
    jb .integer
    inc ax
    cmp ax, 1024
    jae .scale
.integer:
    xor dx, dx
    mov cx, 3
    call pager_dword_field
.unit:
    mov al, [U(ls_size_units)+bp-1]
    call print_char
    pop bp
    ret

ls_suffix:
    xor al, al
    test byte [U(ls_flags)], LS_MARK
    jz .done
    cmp dx, FS_DIR
    je .slash
    test byte [U(ls_extended_flags)], LS_DIR_SUFFIX
    jnz .done
    cmp dx, FS_COMMAND
    je .star
    cmp dx, FS_EXECUTABLE
    je .star
    cmp dx, FS_SPOOL_EXECUTABLE
    jne .done
.star:
    mov al, '*'
    ret
.slash:
    mov al, '/'
.done:
    ret


ls_print_mtime:
    mov ax, [U(ls_date)]
    shr ax, 5
    and ax, 15
    dec ax
    cmp ax, 11
    ja .undated
    imul dx, ax, byte 3
    add dx, U(ls_months)
    mov cx, 3
    call write_span
    call print_space
    mov ax, [U(ls_date)]
    and ax, 31
    cmp ax, 10
    jae .day
    push ax
    call print_space
    pop ax
.day:
    call print_number
    call print_space
%ifdef CF_COMMAND_OVERLAYS
    test byte [U(ls_extended_flags)], LS_FULL_TIME
    jnz .time
    call ls_recent_time
    jnc .time
    call print_space
    jmp .year
.time:
%endif
    mov ax, [U(ls_time)]
    shr ax, 11
    call ls_two_digits
    mov al, ':'
    call print_char
    mov ax, [U(ls_time)]
    shr ax, 5
    and ax, 63
    call ls_two_digits
    test byte [U(ls_extended_flags)], LS_FULL_TIME
    jz .spaced
    mov al, ':'
    call print_char
    mov ax, [U(ls_time)]
    and ax, 31
    shl ax, 1
    call ls_two_digits
    call print_space
.year:
    mov ax, [U(ls_date)]
    shr ax, 9
    add ax, 1980
    call print_number
.spaced:
    jmp print_space
.undated:
    mov si, U(ls_date_gap)
    test byte [U(ls_extended_flags)], LS_FULL_TIME
    jz .gap
    mov si, U(ls_date_gap_full)
.gap:
    jmp print

%ifdef CF_COMMAND_OVERLAYS
; Sample the clock once per long listing. The packed time orders times
; within a day, and the day number handles different month lengths.
ls_clock_snapshot:
    test byte [U(ls_flags)], LS_LONG
    jz .done
    test byte [U(ls_extended_flags)], LS_FULL_TIME
    jnz .done
    mov word [U(ls_today)], -1
    push si
    mov dx, U(ls_rtc)
    rtc_read_retry SYS_RTCGET
    pop si
    test ax, ax
    jnz .done
    mov al, [U(ls_rtc)+6]
    sub al, 80
    shl ax, 9
    xor bx, bx
    mov bl, [U(ls_rtc)+4]
    shl bx, 5
    or ax, bx
    or al, [U(ls_rtc)+3]
    call ls_day_number
    mov [U(ls_today)], ax
    mov ax, [U(ls_rtc)+1]
    xor bx, bx
    mov bl, al
    shl bx, 5
    mov al, ah
    xor ah, ah
    shl ax, 11
    or bx, ax
    mov al, [U(ls_rtc)]
    shr al, 1
    or bl, al
    mov [U(ls_now_time)], bx
.done:
    ret

; AX contains a FAT date with a valid month. Return days since 1980-01-01.
ls_day_number:
    mov dx, ax
    and dx, 31
    dec dx
    mov bx, ax
    shr bx, 5
    and bx, 15
    shr ax, 9
    imul cx, ax, 365
    add dx, cx
    mov cx, ax
    add cx, 3
    shr cx, 2
    add dx, cx
    cmp ax, 2100-1980
    jbe .month
    dec dx
.month:
    shl bx, 1
    add dx, [U(ls_month_starts)-2+bx]
    cmp bx, 6
    jb .day
    cmp ax, 2100-1980
    je .day
    test al, 3
    jnz .day
    inc dx
.day:
    mov ax, dx
    ret

; Files strictly within 182 days of the RTC use the hour and minute.
ls_recent_time:
    cmp word [U(ls_today)], -1
    je .recent
    mov ax, [U(ls_date)]
    call ls_day_number
    mov bx, [U(ls_today)]
    cmp ax, bx
    jae .future
    sub bx, ax
    cmp bx, LS_RECENT_DAYS
    ja .year
    jb .recent
    mov ax, [U(ls_time)]
    cmp ax, [U(ls_now_time)]
    ja .recent
    jmp .year
.future:
    sub ax, bx
    cmp ax, LS_RECENT_DAYS
    ja .year
    jb .recent
    mov ax, [U(ls_time)]
    cmp ax, [U(ls_now_time)]
    jb .recent
    jne .year
    test byte [U(ls_rtc)], 1
    jnz .recent
.year:
    stc
    ret
.recent:
    clc
    ret

ls_month_starts dw 0,31,59,90,120,151,181,212,243,273,304,334
ls_rtc times 7 db 0
ls_today dw 0
ls_now_time dw 0
%endif

ls_two_digits:
    aam
    add ax, 0x3030
    xchg al, ah
    push ax
    call print_char
    pop ax
    mov al, ah
    jmp print_char

ls_months db "JanFebMarAprMayJunJulAugSepOctNovDec"
ls_date_gap_full times 8 db ' '
ls_date_gap times 13 db ' '
    db 0

%macro ls_option 5
    db %1
    dw ~((%2) | ((%3) << 8)), (%4) | ((%5) << 8)
%endmacro

; The main and extended flags below are adjacent bytes of one word.
; Each option carries the word masks to clear and then set.
ls_options:
    ls_option 'a', 0, 0, LS_ALL | LS_DOTS, 0
    ls_option 'A', LS_DOTS, 0, LS_ALL, 0
    ls_option 'F', 0, LS_DIR_SUFFIX, LS_MARK, 0
    ls_option 'p', 0, 0, LS_MARK, LS_DIR_SUFFIX
    ls_option 'l', LS_COLUMNS, LS_COMMAS, LS_LONG, 0
    ls_option 'C', LS_LONG, LS_COMMAS | LS_ACROSS, LS_COLUMNS, 0
    ls_option 'x', LS_LONG, LS_COMMAS, LS_COLUMNS, LS_ACROSS
    ls_option '1', LS_LONG | LS_COLUMNS, LS_COMMAS, 0, 0
    ls_option 'm', LS_LONG | LS_COLUMNS, 0, 0, LS_COMMAS
    ls_option 'r', 0, 0, LS_REVERSE, 0
    ls_option 't', LS_SIZE, 0, LS_MTIME, 0
    ls_option 'S', LS_MTIME, 0, LS_SIZE, 0
    ls_option 'T', 0, 0, 0, LS_FULL_TIME
    ls_option 'f', 0, 0, LS_ALL | LS_DOTS, LS_NO_SORT
    ls_option 'R', 0, 0, 0, LS_RECURSIVE
    ls_option 'h', 0, 0, 0, LS_HUMAN_SIZE
    db 0
%unmacro ls_option 5

ls_flags db 0
ls_extended_flags db 0
ls_name_flags db 0
ls_output_kind db 0
ls_overflow db 0
ls_result db 0
ls_depth db 0
ls_arena_base dw 0
ls_operand dw 0
ls_head dw 0
ls_tail dw 0
ls_end dw 0
ls_count dw 0
ls_width dw 0
ls_rows dw 0
ls_comma_width dw 0
ls_comma_column dw 0
ls_dots db "..",0
ls_size_units db "KMG"
ls_usage db "usage: ls [-1ABCFGIRSTabdfhklmpqrstwx] [PATH ...]",13,10,0
ls_dir_color db 27,"[1;34m",0
ls_exec_color db 27,"[1;31m",0
ls_color_reset db 27,"[0m",0
ls_total db "total ",0
ls_heading db ":",13,10,0
ls_error_prefix db "ls: ",0
ls_error_message db ": No such file or directory",13,10,0
ls_path_limit db "ls: recursive path or depth limit",13,10,0
ls_entries_limit db "ls: recursive listing too large",13,10,0

; fat_dir_step uses the first 13 bytes of sort_table.
ls_directories equ sort_table+16
ls_recursive_path equ file_target_path
