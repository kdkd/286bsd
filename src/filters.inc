cmd_rev:
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [si], 39
    je .quoted
    cmp byte [si], '"'
    jne .read
.quoted:
    call shell_path_word
    jc file_error
    cmp byte [si], 0
    jne file_error
    mov si, dx
.read:
    call disk_input_operand
    mov word [U(filter_line_handler)], U(.line)
    mov word [U(filter_line_limit_msg)], U(rev_line_limit)
    jmp filter_read_lines
.line:
    call next_text_line
%else
    call open_file
    jc file_error
.next:
    call next_text_line
    jc ok
    push si
    push cx
%endif
    mov cx, bx
    add di, bx
    jcxz .newline
.byte:
    dec di
    mov al, [di]
    call print_char
    loop .byte
.newline:
    say newline
%ifdef CF_COMMAND_OVERLAYS
    clc
    ret
rev_line_limit db "rev: input line too long",13,10,0
%else
    pop cx
    pop si
    jmp .next
%endif

; Group adjacent lines and select output as in FreeBSD 2.2.8 uniq.c.
%define UNIQ_FOLD 8
cmd_uniq:
    mov byte [U(uniq_flags)], 0
%ifdef CF_COMMAND_OVERLAYS
    xor ax, ax
    mov [U(uniq_skip_fields)], ax
    mov [U(uniq_skip_bytes)], ax
%endif
.option:
    cmp byte [si], '-'
    jne .open
    cmp byte [si+1], ' '
    jbe .open
    inc si
    cmp byte [si], '-'
    jne .flag
    inc si
    cmp byte [si], ' '
    ja .usage
    call skip_spaces
    jmp .open
.flag:
    lodsb
%ifdef CF_COMMAND_OVERLAYS
    cmp al, 'i'
    je .fold
    cmp al, 'f'
    je .fields
    cmp al, 's'
    je .bytes
%endif
    cmp al, 'u'
    je .unique
    cmp al, 'd'
    je .duplicates
    cmp al, 'c'
    jne .usage
    or byte [U(uniq_flags)], 4
    jmp .more_flags
.duplicates:
    or byte [U(uniq_flags)], 2
    jmp .more_flags
.unique:
    or byte [U(uniq_flags)], 1
%ifdef CF_COMMAND_OVERLAYS
    jmp .more_flags
.fold:
    or byte [U(uniq_flags)], UNIQ_FOLD
    jmp .more_flags
.fields:
    mov di, U(uniq_skip_fields)
    jmp .skip_count
.bytes:
    mov di, U(uniq_skip_bytes)
.skip_count:
    call skip_spaces
    call parse_decimal_count
    jc .usage
    cmp byte [si], ' '
    ja .usage
    test dx, dx
    jz .save_count
    mov ax, 0xffff              ; More than any supported line contains.
.save_count:
    mov [di], ax
%endif
.more_flags:
    cmp byte [si], ' '
    ja .flag
    call skip_spaces
    jmp .option
.usage:
    say uniq_usage
    mov ax, 1
    ret
.open:
%ifdef CF_COMMAND_OVERLAYS
    mov al, [U(uniq_flags)]
    and al, 7
    cmp al, 4
%else
    cmp byte [U(uniq_flags)], 4
%endif
    ja .usage
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [si], 39
    je .quoted
    cmp byte [si], '"'
    jne .read
.quoted:
    call shell_path_word
    jc .usage
    cmp byte [si], 0
    jne .usage
    mov si, dx
.read:
    xor ax, ax
    mov [U(uniq_count)], ax
    mov [U(uniq_count)+2], ax
    mov [U(uniq_bad_line)], al
    mov word [U(filter_line_handler)], U(uniq_stream_line)
    mov word [U(filter_line_limit_msg)], U(uniq_line_limit)
    call disk_input_operand
    call filter_read_lines
    test ax, ax
    jnz .done
    cmp byte [U(uniq_bad_line)], 0
    jne .long_line
    mov ax, [U(uniq_count)]
    or ax, [U(uniq_count)+2]
    jz .done
    call uniq_group
    jmp ok
.long_line:
    mov ax, 2
.done:
    ret
%else
    call open_file
    jc file_error
    call next_text_line
    jc ok
.group:
    mov [U(last_line)], di
    mov [U(last_line_size)], bx
    mov word [U(uniq_count)], 1
.next:
    call next_text_line
    jc .last
    cmp bx, [U(last_line_size)]
    jne .emit
    test bx, bx
    jz .repeat
    push si
    push di
    push cx
    mov si, [U(last_line)]
    mov cx, bx
    repe cmpsb
    pop cx
    pop di
    pop si
    jne .emit
.repeat:
    inc word [U(uniq_count)]
    jmp .next
.emit:
    call uniq_group
    jmp .group
.last:
    call uniq_group
    jmp ok
%endif

%ifdef CF_COMMAND_OVERLAYS
%define UNIQ_LINE_MAX 1536
; Disk reads use the first 512 bytes of the root buffer.
uniq_previous equ root_buffer_a+512
uniq_stream_line:
    call next_text_line
    cmp bx, UNIQ_LINE_MAX
    ja .long_line
    mov dx, di
    mov si, di
    mov cx, bx
    call uniq_select_key
    mov ax, [U(uniq_count)]
    or ax, [U(uniq_count)+2]
    jz .new
    cmp cx, [U(uniq_key_size)]
    jne .changed
    mov di, [U(uniq_key)]
    push si
    push cx
    test byte [U(uniq_flags)], UNIQ_FOLD
    jnz .folded
    test cx, cx
    repe cmpsb
    jmp .compared
.folded:
    call filter_fold_compare
.compared:
    pop cx
    pop si
    jne .changed
    add word [U(uniq_count)], 1
    adc word [U(uniq_count)+2], 0
    clc
    ret
.changed:
    call uniq_group
.new:
    mov [U(last_line_size)], bx
    mov [U(uniq_key_size)], cx
    sub si, dx
    add si, U(uniq_previous)
    mov [U(uniq_key)], si
    mov cx, bx
    mov si, dx
    mov di, U(uniq_previous)
    rep movsb
    mov word [U(uniq_count)], 1
    mov word [U(uniq_count)+2], 0
    clc
    ret
.long_line:
    say uniq_line_limit
    mov byte [U(uniq_bad_line)], 1
    stc
    ret

; Limit comparisons to the suffix after the requested fields and bytes.
uniq_select_key:
    push bx
    mov bx, si
    add bx, cx
    mov cx, [U(uniq_skip_fields)]
    jcxz .bytes
.field:
    call filter_blank_field_end
    cmp si, bx
    je .bytes
    loop .field
.bytes:
    mov cx, bx
    sub cx, si
    mov ax, [U(uniq_skip_bytes)]
    cmp ax, cx
    jbe .suffix
    mov ax, cx
.suffix:
    add si, ax
    sub cx, ax
    pop bx
    ret
%endif

uniq_group:
    pusha
    mov al, [U(uniq_flags)]
%ifdef CF_COMMAND_OVERLAYS
    and al, 7
%else
    test al, al
%endif
    jz .emit
    test al, 4
    jnz .count
%ifdef CF_COMMAND_OVERLAYS
    cmp word [U(uniq_count)+2], 0
    jne .duplicates
%endif
    cmp word [U(uniq_count)], 1
    jne .duplicates
    test al, 1
    jmp .selected
.duplicates:
    test al, 2
.selected:
    jz .done
    jmp .emit
.count:
    mov ax, [U(uniq_count)]
    push ax
%ifdef CF_COMMAND_OVERLAYS
    cmp word [U(uniq_count)+2], 0
    jne .number
%endif
    mov bx, 3
    cmp ax, 10
    jb .padding
    dec bx
    cmp ax, 100
    jb .padding
    dec bx
    cmp ax, 1000
    jae .number
.padding:
    mov dx, U(uniq_spaces)
    call write_bytes
.number:
    pop ax
%ifdef CF_COMMAND_OVERLAYS
    mov dx, [U(uniq_count)+2]
    call print_dword
%else
    call print_number
%endif
    call print_space
.emit:
%ifdef CF_COMMAND_OVERLAYS
    mov di, U(uniq_previous)
%else
    mov di, [U(last_line)]
%endif
    mov bx, [U(last_line_size)]
    call emit_text_line
.done:
    popa
    ret

%define SORT_REVERSE 1
%define SORT_UNIQUE 2
%define SORT_NUMERIC 4
%define SORT_FOLD 8
%define SORT_BLANKS 16
%define SORT_FIELD 32
%define SORT_CHECK 64
%define SORT_TEXT_KEY (SORT_FOLD | SORT_BLANKS | SORT_FIELD)

cmd_sort:
    mov byte [U(sort_flags)], 0
%ifdef CF_COMMAND_OVERLAYS
    mov byte [U(sort_separator)], 0
    mov word [U(sort_first_field)], 0
    mov word [U(sort_last_field)], 0
.option:
    cmp byte [si], '-'
    jne .operand
    cmp byte [si+1], ' '
    jbe .operand
    inc si
    cmp byte [si], '-'
    jne .flag
    inc si
    cmp byte [si], ' '
    ja .usage
    call skip_spaces
    jmp .operand
.flag:
    lodsb
    cmp al, 'r'
    je .reverse
    cmp al, 'u'
    je .unique
    cmp al, 'f'
    je .fold
    cmp al, 'b'
    je .blanks
    cmp al, 'k'
    je .field
    cmp al, 't'
    je .separator
    cmp al, 'c'
    je .check_only
    cmp al, 'n'
    jne .usage
    or byte [U(sort_flags)], SORT_NUMERIC
    jmp .more
.check_only:
    or byte [U(sort_flags)], SORT_CHECK
    jmp .more
.unique:
    or byte [U(sort_flags)], SORT_UNIQUE
    jmp .more
.fold:
    or byte [U(sort_flags)], SORT_FOLD
    jmp .more
.blanks:
    or byte [U(sort_flags)], SORT_BLANKS
    jmp .more
.reverse:
    or byte [U(sort_flags)], SORT_REVERSE
.more:
    cmp byte [si], ' '
    ja .flag
    call skip_spaces
    jmp .option
.separator:
    call skip_spaces
    call shell_path_word
    jc .usage
    mov bx, dx
    mov ax, [bx]
    test al, al
    jz .usage
    test ah, ah
    jnz .usage
    mov [U(sort_separator)], al
    jmp .option
.field:
    test byte [U(sort_flags)], SORT_FIELD
    jnz .usage
    call skip_spaces
    call shell_path_word
    jc .usage
    push si
    mov si, dx
    call sort_field_number
    jc .field_error
    mov [U(sort_first_field)], ax
    cmp byte [si], ','
    jne .field_end
    inc si
    call sort_field_number
    jc .field_error
    mov [U(sort_last_field)], ax
.field_end:
    cmp byte [si], 0
    jne .field_error
    pop si
    or byte [U(sort_flags)], SORT_FIELD
    jmp .option
.field_error:
    pop si
    jmp .usage
.operand:
    cmp byte [si], 39
    je .quoted
    cmp byte [si], '"'
    jne .open
.quoted:
    call shell_path_word
    jc .usage
    cmp byte [si], 0
    jne .usage
    mov si, dx
    jmp .open
.usage:
    say sort_usage
    mov ax, 1
    ret
%else
    cmp word [si], 0x722d
    jne .open
    cmp byte [si+2], ' '
    ja .open
    add si, 2
    call skip_spaces
    mov byte [U(sort_flags)], SORT_REVERSE
%endif
.open:
%ifdef CF_COMMAND_OVERLAYS
    test byte [U(sort_flags)], SORT_CHECK
    jnz sort_check
    call filter_stream
    jc .buffered
    mov di, U(cc_source)
    mov cx, CC_SOURCE_MAX+1
    call read_small_file
    jc .input_limit
    mov si, U(cc_source)
    jmp .table
.buffered:
%endif
    call open_file
    jc file_error
.table:
    mov bp, U(sort_table)
.read:
    call next_text_line
    jc .ready
    cmp bp, U(sort_table)+96*4
    jae .limit
    mov [bp], di
    mov [bp+2], bx
    add bp, 4
    jmp .read
.ready:
    mov [U(sort_end)], bp
    cmp bp, U(sort_table)
    je ok
    mov dx, U(sort_table)+4
.pass:
    cmp dx, [U(sort_end)]
    jae .print
    mov bp, dx
.insert:
    cmp bp, U(sort_table)
    jbe .inserted
    call sort_compare
    jbe .inserted
.swap:
    mov ax, [bp-4]
    xchg ax, [bp]
    mov [bp-4], ax
    mov ax, [bp-2]
    xchg ax, [bp+2]
    mov [bp-2], ax
    sub bp, 4
    jmp .insert
.inserted:
    add dx, 4
    jmp .pass
.print:
    mov bp, U(sort_table)
.print_line:
%ifdef CF_COMMAND_OVERLAYS
    test byte [U(sort_flags)], SORT_UNIQUE
    jz .emit
    cmp bp, U(sort_table)
    je .emit
    test byte [U(sort_flags)], SORT_NUMERIC
    jz .same_text
    call sort_numeric_compare
    test ax, ax
    jz .skip_line
    jmp .emit
.same_text:
    test byte [U(sort_flags)], SORT_TEXT_KEY
    jz .exact_text
    call sort_text_key_compare
    je .skip_line
    jmp .emit
.exact_text:
    mov cx, [bp+2]
    cmp cx, [bp-2]
    jne .emit
    jcxz .skip_line
    mov si, [bp-4]
    mov di, [bp]
    repe cmpsb
    je .skip_line
.emit:
%endif
    mov di, [bp]
    mov bx, [bp+2]
    call emit_text_line
.skip_line:
    add bp, 4
    cmp bp, [U(sort_end)]
    jb .print_line
    jmp ok
.limit:
    say sort_limit
    mov ax, 1
    ret
%ifdef CF_COMMAND_OVERLAYS
.input_limit:
    say sort_input_limit
    mov ax, 1
    ret
%assign sort_input_bytes CC_SOURCE_MAX+1
%defstr sort_input_text sort_input_bytes
sort_input_limit db "sort: cannot read input or input exceeds ",sort_input_text," bytes",13,10,0
sort_usage db "usage: sort [-bcfnru] [-k FIRST[,LAST]] [-t SEP] [FILE]",13,10,0
%include "sort-field.inc"
%include "sort-number.inc"
%endif

; Return unsigned ordering flags for the line records before and at BP.
sort_compare:
%ifdef CF_COMMAND_OVERLAYS
    test byte [U(sort_flags)], SORT_NUMERIC
    jz .key_order
    call sort_numeric_compare
    test ax, ax
    je .numeric_tie
    test byte [U(sort_flags)], SORT_REVERSE
    jz .numeric_order
    neg ax
.numeric_order:
    add ax, 1
    cmp ax, 1
    ret
.numeric_tie:
    test byte [U(sort_flags)], SORT_UNIQUE
    jnz .equal
    jmp .text_order
.key_order:
    test byte [U(sort_flags)], SORT_TEXT_KEY
    jz .text_order
    call sort_text_key_compare
    jne .ordered
    test byte [U(sort_flags)], SORT_UNIQUE
    jnz .equal
.text_order:
%endif
    mov si, [bp-4]
    mov di, [bp]
    test byte [U(sort_flags)], SORT_REVERSE
    je .ascending
    xchg si, di
.ascending:
    mov cx, [bp-2]
    cmp cx, [bp+2]
    jbe .compare_order
    mov cx, [bp+2]
.compare_order:
    jcxz .order_length
    repe cmpsb
    jne .ordered
.order_length:
    mov ax, [bp-2]
    mov bx, [bp+2]
    test byte [U(sort_flags)], SORT_REVERSE
    je .compare_length
    xchg ax, bx
.compare_length:
    cmp ax, bx
.ordered:
    ret
%ifdef CF_COMMAND_OVERLAYS
.equal:
    xor ax, ax
    ret

%define SORT_CHECK_LINE_BYTES 1536
%assign SORT_CHECK_INPUT_BYTES SORT_CHECK_LINE_BYTES+2
sort_check_previous equ U(cc_source)+SORT_CHECK_INPUT_BYTES
%if SORT_CHECK_INPUT_BYTES+SORT_CHECK_LINE_BYTES > CC_SOURCE_MAX+1
    %error Sort order buffers exceed the filter workspace
%endif

sort_check:
    mov word [U(sort_table)], sort_check_previous
    mov word [U(sort_table)+2], -1
    mov byte [U(sort_check_status)], 0
    mov word [U(filter_line_handler)], U(sort_check_line)
    mov word [U(filter_line_limit_msg)], U(sort_check_too_long)
    call disk_input_operand
    mov ax, sort_check_previous
    call filter_read_limited
    test ax, ax
    jz .status
    mov ax, 2
    ret
.status:
    xor ax, ax
    mov al, [U(sort_check_status)]
    ret

sort_check_line:
    call next_text_line
    cmp bx, SORT_CHECK_LINE_BYTES
    ja .too_long
    mov bp, U(sort_table)+4
    mov [bp], di
    mov [bp+2], bx
    cmp word [bp-2], -1
    je .keep
    call sort_compare
    ja .disorder
    jb .keep
    test byte [U(sort_flags)], SORT_UNIQUE
    jnz .disorder
.keep:
    mov si, [bp]
    mov cx, [bp+2]
    mov [bp-2], cx
    mov di, sort_check_previous
    rep movsb
    clc
    ret
.disorder:
    mov si, U(sort_check_disorder)
    mov byte [U(sort_check_status)], 1
    jmp .report
.too_long:
    mov si, U(sort_check_too_long)
    mov byte [U(sort_check_status)], 2
.report:
    call print_stderr
    stc
    ret

sort_check_status db 0
sort_check_disorder db "sort: input is out of order",13,10,0
sort_check_too_long db "sort: line exceeds 1536 bytes",13,10,0

; Compare the transformed keys from the two line records at BP.
; The flags have the same meaning as after comparing the original bytes.
sort_text_key_compare:
    mov si, [bp-4]
    mov cx, [bp-2]
    call .key
    push si
    push cx
    mov si, [bp]
    mov cx, [bp+2]
    call .key
    mov di, si
    mov bx, cx
    pop cx
    pop si
    test byte [U(sort_flags)], SORT_REVERSE
    jz .order
    xchg si, di
    xchg cx, bx
.order:
    push cx
    push bx
    cmp cx, bx
    jbe .shorter
    mov cx, bx
.shorter:
    jcxz .length
    test byte [U(sort_flags)], SORT_FOLD
    jnz .fold
    repe cmpsb
    jne .different
    jmp .length
.fold:
    call filter_fold_compare
    jne .different
.length:
    pop bx
    pop ax
    cmp ax, bx
    ret
.different:
    pop bx
    pop cx
    ret
.key:
    call sort_select_key
    test byte [U(sort_flags)], SORT_BLANKS
    jz .done
    mov bx, si
    add bx, cx
    call sort_leading_blanks
    mov cx, bx
    sub cx, si
.done:
    ret
; Compare CX bytes using ASCII case folding and return comparison flags.
filter_fold_compare:
    jcxz .empty
.byte:
    lodsb
    call .upper
    mov ah, al
    mov al, [di]
    inc di
    call .upper
    cmp ah, al
    jne .done
    loop .byte
.done:
    ret
.empty:
    xor al, al
    ret
.upper:
    cmp al, 'a'
    jb .done
    cmp al, 'z'
    ja .done
    sub al, 'a'-'A'
    ret
%endif

%define SED_REPLACE_ALL 1
%define SED_REPLACE_PRINT 2
%define SED_PROGRAM_MAX 96

cmd_sed:
%ifdef CF_COMMAND_OVERLAYS
    mov byte [U(sed_print_only)], 0
    mov byte [U(sed_extended)], 0
    mov byte [U(sed_literal_substitution)], 0
    mov byte [U(sed_script_given)], 0
    mov word [U(sed_script_count)], 0
    mov word [U(sed_script_end)], U(sed_program_text)
    mov word [U(sed_program_end)], 0
.option:
    cmp byte [si], '-'
    jne .script
    cmp word [si], '--'
    je .end_options
    inc si
.flag:
    lodsb
    cmp al, 'n'
    je .quiet
    cmp al, 'e'
    je .explicit
    cmp al, 'f'
    je .file_flag
    cmp al, 'E'
    jne .usage
    mov byte [U(sed_extended)], 1
    jmp .more_options
.quiet:
    mov byte [U(sed_print_only)], 1
.more_options:
    cmp byte [si], ' '
    ja .flag
    call skip_spaces
    jmp .option
.file_flag:
    call skip_spaces
    call shell_path_word
    jc .usage
    push si
    mov si, dx
    call sed_load_script
    pop si
    test ax, ax
    jz .mark
    ret
.explicit:
    mov bx, [U(sed_script_count)]
    cmp bx, SED_PROGRAM_MAX
    jae .usage
    push bx
    call skip_spaces
    call shell_string_word
    pop bx
    jc .usage
    shl bx, 1
    mov [U(sed_scripts)+bx], dx
    inc word [U(sed_script_count)]
.mark:
    mov byte [U(sed_script_given)], 1
    jmp .option
.end_options:
    cmp byte [si+2], ' '
    ja .usage
    add si, 2
    call skip_spaces
.script:
    cmp byte [U(sed_script_given)], 0
    jne .program
    call shell_string_word
    jc .usage
    mov [U(sed_scripts)], dx
    inc word [U(sed_script_count)]
.program:
    mov [U(text_input_path)], si
    call sed_split_program
    jc sed_load_script.invalid
    cmp word [U(sed_script_count)], 1
    ja sed_run_program
    jb sed_empty_script
    mov si, [U(sed_scripts)]
    cmp byte [si], 'y'
    je sed_translate
    cmp byte [si], 'i'
    je sed_run_program
    cmp byte [si], 'a'
    je sed_run_program
    cmp byte [si], 'c'
    je sed_run_program
    cmp byte [si], 's'
    jne sed_addressed
    call sed_parse_substitution
    jnc .open
    test ax, ax
    jnz sed_regexp_invalid
    jmp .usage
%else
    cmp word [si], 0x2f73
    jne .usage
    call split_argument
    jnc .parse
    mov bx, U(pipe_name)
.parse:
    mov [U(text_input_path)], bx
    add si, 2
    mov [U(search_literal)], si
    xor cx, cx
.pattern:
    lodsb
    cmp al, '/'
    je .replacement
    test al, al
    jz .usage
    inc cx
    jmp .pattern
.replacement:
    mov byte [si-1], 0
    test cx, cx
    jz .usage
    mov [U(search_size)], cx
    mov [U(replace_literal)], si
.scan_replacement:
    lodsb
    cmp al, '/'
    je .flags
    test al, al
    jz .usage
    jmp .scan_replacement
.flags:
    mov byte [si-1], 0
    mov byte [U(replace_flags)], 0
    cmp byte [si], 0
    je .open
    cmp word [si], 'g'
    jne .usage
    mov byte [U(replace_flags)], SED_REPLACE_ALL
%endif
.open:
%ifdef CF_COMMAND_OVERLAYS
    call sed_literal_pattern
    jc sed_regexp_substitute
    test byte [U(replace_flags)], SED_REPLACE_PRINT
    jnz sed_print_substitutions
    cmp byte [U(sed_print_only)], 0
    jne sed_quiet_stream
%endif
    mov si, [U(text_input_path)]
    call skip_spaces
%ifdef CF_COMMAND_OVERLAYS
    mov byte [U(replace_streaming)], 0
    call filter_stream
    jc .buffered
    mov byte [U(replace_done)], 0
    mov byte [U(replace_streaming)], 1
    mov word [U(replace_carry)], 0
.chunk:
    call [U(stream_read)]
    jc file_error
    jcxz .eof
    mov di, U(cc_source)
    add di, [U(replace_carry)]
    rep movsb
    mov si, U(cc_source)
    mov cx, di
    sub cx, si
    call .filter
    ; Keep the bytes whose match could extend into the next chunk.
    mov [U(replace_carry)], cx
    mov di, U(cc_source)
    rep movsb
    jmp .chunk
.eof:
    mov byte [U(replace_streaming)], 0
    mov si, U(cc_source)
    mov cx, [U(replace_carry)]
    call .filter
    jmp ok
.buffered:
%endif
    call open_file
    jc file_error
    mov byte [U(replace_done)], 0
%ifdef CF_COMMAND_OVERLAYS
    call .filter
    jmp ok
.filter:
%endif
    jcxz .finished
.byte:
    cmp byte [U(replace_done)], 0
    jne .ordinary
    cmp cx, [U(search_size)]
%ifdef CF_COMMAND_OVERLAYS
    jae .compare
    cmp byte [U(replace_streaming)], 0
    jne .finished
    jmp .ordinary
.compare:
%else
    jb .ordinary
%endif
    push si
    push cx
    mov di, [U(search_literal)]
    mov cx, [U(search_size)]
    repe cmpsb
    pop cx
    pop si
    jne .ordinary
%ifdef CF_COMMAND_OVERLAYS
    mov [U(sed_match_start)], si
%endif
    add si, [U(search_size)]
    sub cx, [U(search_size)]
    push si
    mov si, [U(replace_literal)]
%ifdef CF_COMMAND_OVERLAYS
    mov ax, [U(search_size)]
    mov [U(sed_match_length)], ax
    call sed_print_replacement
%else
    call print
%endif
    pop si
    test byte [U(replace_flags)], SED_REPLACE_ALL
    jne .continue
    mov byte [U(replace_done)], 1
    jmp .continue
.ordinary:
    lodsb
    dec cx
    cmp al, 10
    jne .print
    mov byte [U(replace_done)], 0
.print:
    call print_char
.continue:
    test cx, cx
    jnz .byte
.finished:
%ifdef CF_COMMAND_OVERLAYS
    ret
%else
    jmp ok
%endif
.usage:
%ifdef CF_COMMAND_OVERLAYS
    mov si, U(sed_usage)
    jmp sed_error
%else
    say sed_usage
    mov ax, 1
    ret
%endif

%ifdef CF_COMMAND_OVERLAYS
; Save the script before opening the input, which reuses the file buffer.
sed_load_script:
    cmp word [U(sed_script_count)], SED_PROGRAM_MAX
    jae .invalid
    mov di, [U(sed_script_end)]
    mov cx, U(sed_program_limit_address)-1
    sub cx, di
    push di
    call read_small_file
    pop si
    jc .load_error
    mov bx, [U(sed_script_count)]
    shl bx, 1
    mov [U(sed_scripts)+bx], si
    xor bp, bp
.byte:
    jcxz .finish
    lodsb
    dec cx
    test al, al
    jz .invalid
    cmp al, 10
    je .newline
    cmp al, 13
    je .newline
    inc bp
    cmp bp, LINE_MAX
    jbe .byte
    jmp .invalid
.newline:
    xor bp, bp
    jmp .byte
.finish:
    xor al, al
    stosb
    inc word [U(sed_script_count)]
    mov [U(sed_script_end)], di
    jmp ok
.invalid:
    mov si, U(sed_script_error)
    jmp sed_error
.load_error:
    jz file_error
.workspace:
    mov si, U(sed_workspace_error)
    jmp sed_error

sed_empty_script:
    cmp byte [U(sed_print_only)], 0
    jne sed_quiet_stream
    mov si, [U(text_input_path)]
    call shell_path_operand
    jc overlay_sed.usage
    jmp cmd_cat_raw

sed_delimiter:
    mov al, [si+1]
    cmp al, ' '
    jbe .invalid
    cmp al, 92
    je .invalid
    mov [U(replace_delimiter)], al
    clc
    ret
.invalid:
    stc
    ret

sed_translate:
    call sed_delimiter
    jc overlay_sed.usage
    add si, 2
    mov di, U(tr_from)
    mov dx, U(tr_to)
    call sed_translation_set
    jc overlay_sed.usage
    mov cx, di
    sub cx, U(tr_from)
    mov di, dx
    add dx, cx
    call sed_translation_set
    jc overlay_sed.usage
    cmp di, dx
    jne overlay_sed.usage
    cmp byte [si], 0
    jne overlay_sed.usage
    mov di, U(cc_source)
    xor ax, ax
.identity:
    stosb
    inc al
    jnz .identity
    mov si, U(tr_from)
    mov di, U(tr_to)
    xor bx, bx
    jcxz .input
.map:
    lodsb
    cmp al, 10                 ; A line terminator is outside the pattern space.
    je .next
    mov bl, al
    mov al, [di]
    mov [U(cc_source)+bx], al
.next:
    inc di
    loop .map
.input:
    mov al, [U(sed_print_only)]
    inc al
    jmp sed_translate_input

sed_quiet_stream:
    mov al, 2
sed_translate_input:
    push ax
    mov si, [U(text_input_path)]
    call shell_path_operand
    pop ax
    jc overlay_sed.usage
    mov [U(text_input_path)], si
    mov [U(tr_mode)], al
    jmp overlay_tr.open

; Read one literal set. DI is its output pointer and DX its end limit.
sed_translation_set:
    lodsb
    cmp al, [U(replace_delimiter)]
    je .done
    cmp al, 92
    jne .store
    lodsb
    cmp al, [U(replace_delimiter)]
    je .store
    cmp al, 92
    je .store
    cmp al, 'n'
    jne .bad
    mov al, 10
.store:
    test al, al
    jz .bad
    cmp di, dx
    jae .bad
    stosb
    jmp sed_translation_set
.done:
    clc
    ret
.bad:
    stc
    ret

sed_print_substitutions:
    mov ax, [U(search_literal)]
    mov [U(search_term)], ax
    mov byte [U(grep_flags)], 0
    mov byte [U(replace_streaming)], 0
    mov word [U(filter_line_handler)], U(sed_substituted_line)
    jmp sed_read_addressed_lines

sed_substituted_line:
    pusha
    call contains_text
    popa
    jc .ordinary
    push si
    push cx
    call .write
    pop cx
    pop si
.ordinary:
    cmp byte [U(sed_print_only)], 0
    jne sed_line_done
    call .write
    jmp sed_line_done
.write:
    mov byte [U(replace_done)], 0
    jmp overlay_sed.filter

sed_print_replacement:
.next:
    lodsb
    test al, al
    jz .done
    cmp al, '&'
    je .match
    cmp al, 92
    jne .byte
    mov al, [si]
    cmp al, [U(replace_delimiter)]
    je .escaped
    cmp al, '&'
    je .escaped
    cmp al, 92
    je .escaped
    cmp al, '1'
    jb .literal_slash
    cmp al, '9'
    jbe .group
.literal_slash:
    mov al, 92
    jmp .byte
.escaped:
    inc si
.byte:
    call sed_write_replacement_byte
    jmp .next
.match:
    push si
    push cx
    mov dx, [U(sed_match_start)]
    mov cx, [U(sed_match_length)]
    jmp .span
.group:
    inc si
    push si
    push cx
    call rx_capture
.span:
    call sed_write_replacement_span
    pop cx
    pop si
    jmp .next
.done:
    ret

sed_addressed:
    call sed_parse_operation
    jc .addressed
    mov word [U(filter_line_handler)], U(sed_match_line)
    jmp sed_read_addressed_lines
.addressed:
    cmp byte [si], '/'
    je sed_regexp_address
    cmp word [si], '$p'
    jne .numeric
    cmp byte [si+2], 0
    jne overlay_sed.usage
    cmp byte [U(sed_print_only)], 0
    je overlay_sed.usage
    mov byte [U(line_mode)], 1
    mov word [U(line_limit)], 1
    mov si, [U(text_input_path)]
    call line_header_reset
    jmp display_line_operands
.numeric:
    call .address
    jc overlay_sed.usage
    mov [U(sed_before)], ax
    mov [U(sed_before)+2], dx
    cmp byte [si], ','
    jne .single
    inc si
    call .address
    jc overlay_sed.usage
    cmp word [si], 'q'
    je overlay_sed.usage
    sub ax, [U(sed_before)]
    sbb dx, [U(sed_before)+2]
    jnc .range
.single:
    xor ax, ax
    xor dx, dx
.range:
    add ax, 1
    adc dx, 0
    mov [U(sed_selected)], ax
    mov [U(sed_selected)+2], dx
    sub word [U(sed_before)], 1
    sbb word [U(sed_before)+2], 0
    cmp byte [si], 's'
    je sed_run_program
    cmp byte [si], 'i'
    je sed_run_program
    cmp byte [si], 'a'
    je sed_run_program
    cmp byte [si], 'c'
    je sed_run_program
    call sed_parse_operation
    jc overlay_sed.usage
    mov word [U(filter_line_handler)], U(sed_addressed_line)
    jmp sed_read_addressed_lines
.address:
    call skip_spaces
    call parse_decimal_count
    jc .done
    mov bx, ax
    or bx, dx
    jz .invalid
.done:
    ret
.invalid:
    stc
    ret

sed_parse_operation:
    mov ax, [si]
    cmp ax, 'd'
    je .record
    cmp ax, 'p'
    je .record
    cmp ax, 'q'
    jne sed_addressed.invalid
.record:
    mov [U(sed_operation)], al
    clc
    ret

sed_read_addressed_lines:
    mov word [U(filter_line_limit_msg)], U(sed_line_limit)
    mov si, [U(text_input_path)]
    call shell_path_operand
    jc overlay_sed.usage
    call disk_input_operand
    jmp filter_read_lines

%include "sed-regexp.inc"

sed_addressed_line:
    mov ax, [U(sed_before)]
    or ax, [U(sed_before)+2]
    jz .range
    sub word [U(sed_before)], 1
    sbb word [U(sed_before)+2], 0
    jmp sed_default_line
.range:
    mov ax, [U(sed_selected)]
    or ax, [U(sed_selected)+2]
    jz sed_default_line
    sub word [U(sed_selected)], 1
    sbb word [U(sed_selected)+2], 0
    cmp byte [U(sed_operation)], 'p'
    jne sed_match_line
    cmp byte [U(sed_print_only)], 0
    je sed_match_line
    call sed_write_line
    mov ax, [U(sed_selected)]
    or ax, [U(sed_selected)+2]
    jnz sed_line_done
    stc                         ; Stop after printing the last selected line.
    ret

sed_match_line:
    cmp byte [U(sed_operation)], 'd'
    je sed_line_done
    cmp byte [U(sed_operation)], 'q'
    je sed_quit_line
    push si
    push cx
    call sed_write_line
    pop cx
    pop si
sed_default_line:
    cmp byte [U(sed_print_only)], 0
    jne sed_line_done
sed_write_line:
    mov dx, si
    call write_span
sed_line_done:
    clc
    ret

sed_quit_line:
    call sed_default_line
    stc
    ret

sed_error:
    call print_stderr
    mov ax, 1
    ret

sed_print_only db 0
sed_operation db 0
sed_script_given db 0
sed_script_count dw 0
sed_script_end dw 0
sed_scripts times SED_PROGRAM_MAX dw 0
sed_before dd 0
sed_selected dd 0
sed_line_limit db "sed: input line too long",13,10,0
sed_script_error db "sed: limit of 96 commands, 159 bytes per script line",13,10,0
%endif

cmd_tr:
%ifdef CF_COMMAND_OVERLAYS
    mov byte [U(tr_mode)], 0
%endif
    call split_argument
    jc .usage
    mov [U(tr_first)], si
    mov si, bx
    call skip_spaces
    call split_argument
    jnc .second
    mov bx, U(pipe_name)
.second:
    mov [U(text_input_path)], bx
    mov di, U(tr_to)
    mov dx, U(tr_to)+128
    call tr_expand
    jc .usage
    mov [U(tr_to_end)], di
    mov si, [U(tr_first)]
    mov di, U(tr_from)
    mov dx, U(tr_from)+128
    call tr_expand
    jc .usage
    mov [U(tr_from_end)], di
.open:
    mov si, [U(text_input_path)]
    call skip_spaces
%ifdef CF_COMMAND_OVERLAYS
    mov byte [U(tr_streaming)], 0
    call filter_stream
    jc .buffered
    mov byte [U(tr_streaming)], 1
.chunk:
    call [U(stream_read)]
    jc file_error
    jcxz .done
    cmp byte [U(tr_mode)], 2
    je .chunk
    push si
    push cx
    call .translate
    pop cx
    pop dx
    call write_span
    jmp .chunk
.buffered:
%endif
    call open_file
    jc file_error
    jcxz .done
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [U(tr_mode)], 2
    je .done
    call .translate
.done:
    jmp ok
%endif
.translate:
    lodsb
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [U(tr_mode)], 0
    je .sets
    mov bx, U(cc_source)
    xlat
    jmp .emit
.sets:
%endif
    mov di, U(tr_from)
    mov bp, U(tr_to)
.find:
    cmp di, [U(tr_from_end)]
    jae .emit
    cmp al, [di]
    je .replace
    inc di
    inc bp
    cmp bp, [U(tr_to_end)]
    jb .find
    dec bp
    jmp .find
.replace:
    mov al, [bp]
.emit:
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [U(tr_streaming)], 0
    je .print
    mov [si-1], al
    jmp .advance
.print:
%endif
    call print_char
.advance:
    loop .translate
%ifdef CF_COMMAND_OVERLAYS
    ret
%else
.done:
    jmp ok
%endif
.usage:
    say tr_usage
    mov ax, 1
    ret

tr_expand:
    cmp byte [si], 0
    je .invalid
.next:
    lodsb
    test al, al
    jz .done
    mov ah, al
    cmp byte [si], '-'
    jne .range
    cmp byte [si+1], 0
    je .range
    mov ah, [si+1]
    cmp ah, al
    jb .invalid
    add si, 2
.range:
    cmp di, dx
    jae .invalid
    stosb
    cmp al, ah
    je .next
    inc al
    jmp .range
.done:
    clc
    ret
.invalid:
    stc
    ret

cmd_cut:
%ifdef CF_COMMAND_OVERLAYS
    mov word [U(cut_mode)], 0
    mov byte [U(cut_delimiter)], 9
.option:
    cmp byte [si], '-'
    jne .input
    cmp byte [si+1], 0
    je .input
    mov ax, [si]
    cmp ax, '--'
    je .end_options
    cmp ax, '-s'
    je .suppress
    cmp ax, '-d'
    je .delimiter
    cmp ax, '-f'
    je .range_option
    cmp ax, '-b'
    jne .characters
    mov ah, 'c'
.characters:
    cmp ah, 'c'
    jne .usage
.range_option:
    cmp byte [U(cut_mode)], 0
    jne .usage
    mov [U(cut_mode)], ah
    jmp .argument
.end_options:
    cmp byte [si+2], ' '
    ja .usage
    add si, 2
    call skip_spaces
    jmp .input
.suppress:
    cmp byte [si+2], ' '
    ja .usage
    or byte [U(cut_flags)], 1
    add si, 2
    call skip_spaces
    jmp .option
.delimiter:
    add si, 2
    call skip_spaces
    call shell_path_word
    jc .usage
    mov bx, dx
    mov ax, [bx]
    test al, al
    jz .usage
    test ah, ah
    jnz .usage
    mov [U(cut_delimiter)], al
    or byte [U(cut_flags)], 2
    jmp .option
.argument:
    add si, 2
    call skip_spaces
    call shell_path_word
    jc .usage
    push si
    mov si, dx
    call cut_compile_ranges
    pop si
    jc .usage
    jmp .option
.input:
    cmp byte [si], 39
    je .quoted_input
    cmp byte [si], '"'
    jne .start_input
.quoted_input:
    call shell_path_word
    jc .usage
    cmp byte [si], 0
    jne .usage
    mov si, dx
.start_input:
    cmp byte [U(cut_mode)], 'f'
    je cut_field_input
    cmp word [U(cut_mode)], 'c'
    jne .usage
    call filter_stream
    jnc .stream
%else
    cmp word [si], 0x632d
    jne .usage
    add si, 2
    call skip_spaces
    call split_argument
    jnc .spec
    mov bx, U(pipe_name)
.spec:
    mov [U(text_input_path)], bx
    mov di, si
.separator:
    cmp byte [di], '-'
    je .range
    cmp byte [di], 0
    je .single
    inc di
    jmp .separator
.range:
    mov byte [di], 0
    inc di
    call decimal_argument
    jc .usage
    test ax, ax
    jz .usage
    mov [U(cut_first)], ax
    mov si, di
    call decimal_argument
    jc .usage
    cmp ax, [U(cut_first)]
    jb .usage
    jmp .select
.single:
    call decimal_argument
    jc .usage
    test ax, ax
    jz .usage
    mov [U(cut_first)], ax
.select:
    sub ax, [U(cut_first)]
    inc ax
    mov [U(cut_length)], ax
    dec word [U(cut_first)]
    mov si, [U(text_input_path)]
    call skip_spaces
%endif
    call open_file
    jc file_error
.next:
    call next_text_line
    jc ok
%ifdef CF_COMMAND_OVERLAYS
    push si
    push cx
    mov si, di
    mov cx, bx
    mov word [U(cut_column)], 0
    jcxz .buffered_end
.buffered_byte:
    lodsb
    call .column
    loop .buffered_byte
.buffered_end:
    say newline
    pop cx
    pop si
%else
    mov ax, [U(cut_first)]
    cmp ax, bx
    jae .empty
    add di, ax
    sub bx, ax
    cmp bx, [U(cut_length)]
    jbe .emit
    mov bx, [U(cut_length)]
    jmp .emit
.empty:
    xor bx, bx
.emit:
    call emit_text_line
%endif
    jmp .next
.usage:
    say cut_usage
    mov ax, 1
    ret

%ifdef CF_COMMAND_OVERLAYS
.stream:
    xor ax, ax
    mov [U(cut_column)], ax
    mov [U(cut_cr)], al
.chunk:
    call [U(stream_read)]
    jc file_error
    jcxz .eof
.stream_byte:
    lodsb
    cmp al, 10
    je .line_end
    cmp byte [U(cut_cr)], 0
    je .current
    push ax
    mov al, 13
    call .column
    pop ax
    mov byte [U(cut_cr)], 0
.current:
    cmp al, 13
    jne .ordinary
    mov byte [U(cut_cr)], 1
    jmp .advance
.ordinary:
    call .column
    jmp .advance
.line_end:
    push si
    say newline
    pop si
    xor ax, ax
    mov [U(cut_column)], ax
    mov [U(cut_cr)], al
.advance:
    loop .stream_byte
    jmp .chunk
.eof:
    mov ax, [U(cut_column)]
    or al, [U(cut_cr)]
    test ax, ax
    jz ok
    say newline
    jmp ok
.column:
    mov bx, [U(cut_column)]
    cmp bx, -1
    je .skip
    inc word [U(cut_column)]
    inc bx
    call cut_select
    jae .skip
    jmp print_char
.skip:
    ret

; Parse inclusive, one-based ranges. The selection check accepts a
; position once even if it belongs to several ranges.
cut_compile_ranges:
    mov di, U(cut_ranges)
.item:
    cmp di, U(cut_ranges_end)
    jae .error
    cmp byte [si], '-'
    jne .first_bound
    mov ax, 1
    stosw
    inc si
    jmp .last_bound
.first_bound:
    call cut_bound
    jc .error
    cmp byte [si], '-'
    je .range
    stosw
    jmp .end
.range:
    stosw
    inc si
    mov ax, -1
    cmp byte [si], 0
    je .end
    cmp byte [si], ','
    je .end
.last_bound:
    call cut_bound
    jc .error
    cmp ax, [di-2]
    jb .error
.end:
    stosw
    lodsb
    cmp al, ','
    je .item
    test al, al
    jnz .error
    mov [U(cut_range_end)], di
    clc
    ret
.error:
    stc
    ret

cut_bound:
    xor ax, ax
    mov bx, 10
.digit:
    mov cl, [si]
    sub cl, '0'
    cmp cl, 9
    ja .done
    mul bx
    test dx, dx
    jnz .error
    xor ch, ch
    add ax, cx
    jc .error
    inc si
    jmp .digit
.done:
    cmp ax, 1
    ret
.error:
    stc
    ret

; BX is the input column or field. Carry means it was selected.
cut_select:
    push di
    mov di, U(cut_ranges)
.range:
    cmp bx, [di]
    jb .next
    cmp [di+2], bx
    jae .match
.next:
    add di, 4
    cmp di, [U(cut_range_end)]
    jb .range
    pop di
    ret
.match:
    pop di
    stc
    ret

cut_field_input:
    mov word [U(filter_line_handler)], U(cut_field_line)
    mov word [U(filter_line_limit_msg)], U(cut_field_limit)
    call disk_input_operand
    jmp filter_read_lines

; SI and CX span one input line, including its terminator when present.
cut_field_line:
    mov dx, si
    mov bx, si
    add bx, cx
    jcxz .plain
    cmp byte [bx-1], 10
    jne .scan
    dec bx
    cmp bx, si
    je .plain
    cmp byte [bx-1], 13
    jne .scan
    dec bx
.scan:
    mov di, si
    mov cx, bx
    sub cx, di
    jz .plain
    mov al, [U(cut_delimiter)]
    repne scasb
    jne .plain
    push bp
    mov bp, bx
    mov bx, 1
    mov di, dx
    mov byte [U(cut_field_written)], 0
.field:
    mov dx, di
    mov si, bp
    mov cx, bp
    sub cx, di
    jcxz .choose
    mov al, [U(cut_delimiter)]
    repne scasb
    jne .choose
    lea si, [di-1]
.choose:
    call cut_select
    jae .advance
    push bx
    push dx
    cmp byte [U(cut_field_written)], 0
    je .first
    mov al, [U(cut_delimiter)]
    call print_char
.first:
    mov byte [U(cut_field_written)], 1
    pop dx
    mov cx, si
    sub cx, dx
    call write_span
    pop bx
.advance:
    cmp si, bp
    je .field_end
    inc bx
    jmp .field
.field_end:
    pop bp
    jmp .newline
.plain:
    test byte [U(cut_flags)], 1
    jnz .done
.span:
    mov cx, bx
    sub cx, dx
    call write_span
.newline:
    say newline
.done:
    clc
    ret

; Try the disk reader while retaining the operand for buffered fallback.
filter_stream:
    call disk_input_operand
    cmp byte [si], 0
    je .missing
    cmp word [si], '-'
    je .missing
    push si
    call resolve_path
    jc .restore
    call stream_open
.restore:
    pop si
    ret
.missing:
    stc
    ret
%endif

sort_limit db "sort: more than 96 input lines",13,10,0
%ifdef CF_COMMAND_OVERLAYS
sed_usage db "usage: sed [-nE] [-e] SCRIPT [FILE]",13,10
          db "       sed [-nE] -f SCRIPTFILE [FILE]",13,10,0
%else
sed_usage db "usage: sed s/OLD/NEW/[g] [FILE]",13,10,0
%endif
tr_usage db "usage: tr SET1 SET2 [FILE]",13,10,0
%ifdef CF_COMMAND_OVERLAYS
cut_usage db "usage: cut -b LIST | -c LIST | [-s] [-d DELIM] -f LIST [FILE]",13,10,0
%else
cut_usage db "usage: cut -c FIRST[-LAST] [FILE]",13,10,0
%endif
last_line_size dw 0
%ifdef CF_COMMAND_OVERLAYS
uniq_count dd 0
uniq_bad_line db 0
uniq_skip_fields dw 0
uniq_skip_bytes dw 0
uniq_key dw 0
uniq_key_size dw 0
uniq_line_limit db "uniq: line exceeds 1536 bytes",13,10,0
%else
last_line dw 0
uniq_count dw 0
%endif
uniq_flags db 0
uniq_spaces db "   "
%ifdef CF_COMMAND_OVERLAYS
uniq_usage db "usage: uniq [-i] [-c | -du] [-f FIELDS] [-s BYTES] [FILE]",13,10,0
%else
uniq_usage db "usage: uniq [-c | -du] [FILE]",13,10,0
%endif
sort_end dw 0
sort_flags db 0
search_literal dw 0
search_size dw 0
replace_literal dw 0
replace_flags db 0
replace_done db 0
text_input_path dw 0
tr_first dw 0
tr_from_end dw 0
tr_to_end dw 0
%ifdef CF_COMMAND_OVERLAYS
tr_streaming db 0
tr_mode db 0
%endif
%ifdef CF_COMMAND_OVERLAYS
replace_streaming db 0
replace_delimiter db 0
replace_carry dw 0
cut_column dw 0
cut_cr db 0
cut_mode db 0
cut_flags db 0
cut_delimiter db 9
cut_field_written db 0
cut_range_end dw 0
cut_ranges times 12*4 db 0
cut_ranges_end:
%assign cut_field_max CC_SOURCE_MAX+1
%defstr cut_field_max_text cut_field_max
cut_field_limit db "cut: field input line exceeds ",cut_field_max_text," bytes",13,10,0
%else
cut_first dw 0
cut_length dw 0
%endif
