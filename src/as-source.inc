%define ASM_SOURCE_FRAME_DEPTH 8
%define ASM_SOURCE_CHUNK 512
%define ASM_STREAM_BYTES (STREAM_STATE_WORDS*2)
%define ASM_FRAME_SKIP ASM_STREAM_BYTES
%define ASM_FRAME_BYTES (ASM_STREAM_BYTES+2)
%define ASM_REPEAT_DEPTH 4
%define ASM_REPEAT_SOURCE 0
%define ASM_REPEAT_LEFT 2
%define ASM_REPEAT_LINE 4
%define ASM_REPEAT_LEVEL 6
%define ASM_REPEAT_FRAME 8
%define ASM_REPEAT_BYTES (ASM_REPEAT_FRAME+ASM_FRAME_BYTES)

; Keep the current chunk outside the root buffer, which INCBIN can reuse.
; Each frame saves the reader state before its chunk and the resume byte.
asm_source_frames equ asm_source_buffer+ASM_SOURCE_CHUNK
asm_source_initial equ asm_source_frames+(ASM_SOURCE_FRAME_DEPTH+1)*ASM_FRAME_BYTES
asm_source_next_state equ asm_source_initial+ASM_STREAM_BYTES
asm_pp_tail_text equ asm_source_next_state+ASM_STREAM_BYTES
asm_pp_tail_text_end equ asm_pp_tail_text+ASM_PP_TAIL_TEXT_BYTES
%assign ASM_SOURCE_STATE_BYTES (ASM_SOURCE_FRAME_DEPTH+1)*ASM_FRAME_BYTES+2*ASM_STREAM_BYTES
%assign ASM_SOURCE_BYTES EXEC_HEADER+ASM_RAW_BYTES+ASM_SOURCE_CHUNK+ASM_SOURCE_STATE_BYTES
%if ASM_SOURCE_BYTES+ASM_PP_TAIL_TEXT_BYTES > CC_SOURCE_MAX+1
    %error Assembler source frames and text definitions exceed the compiler workspace
%endif

asm_source_begin:
    call asm_source_open
    jc .done
    mov si, U(stream_state)
    mov di, U(asm_source_initial)
    mov cx, STREAM_STATE_WORDS
    rep movsw
    clc
.done:
    ret

asm_source_open:
    call resolve_path
    jc .bad
    call stream_open
    jnc .done
    mov si, U(path_buf)
    call lookup_ram
    jc .bad
    cmp byte [di+FILE_KIND], FS_DIR
    je .bad
    lea ax, [di+FILE_DATA]
    mov [U(src_handle)], ax
    mov cx, [di+FILE_LENGTH]
    mov [U(src_offset)], cx
    mov word [U(stream_read)], U(asm_source_ram)
    clc
.done:
    ret
.bad:
    stc
    ret

asm_source_ram:
    mov si, [U(src_handle)]
    mov cx, [U(src_offset)]
    mov word [U(src_offset)], 0
    clc
    ret

asm_source_rewind:
    xor ax, ax
    mov [U(asm_include_next)], ax
    cmp byte [U(asm_pass)], 1
    jne .rewind
    mov [U(asm_include_count)], ax
.rewind:
    mov word [U(asm_source_frame)], U(asm_source_frames)
    mov si, U(asm_source_initial)
    jmp asm_source_start_chunk

; At the beginning of a line, unwind any exhausted include frames.
asm_source_next_line:
.next:
    call asm_source_advance
    jc .done
    jnz .done
    mov ax, [U(asm_source_frame)]
    mov bx, [U(asm_repeat_top)]
    cmp bx, U(asm_repeat_frames)
    je .unwind
    cmp ax, [bx-ASM_REPEAT_BYTES+ASM_REPEAT_SOURCE]
    je .open_repeat
.unwind:
    call asm_macro_eof
    jc .done
    cmp ax, U(asm_source_frames)
    je .done
    sub word [U(asm_source_frame)], ASM_FRAME_BYTES
    call asm_source_fill
    jc .done
    jz .next
.done:
    ret
.open_repeat:
    say asm_repeat_unclosed
    stc
    ret

asm_source_advance:
    mov si, U(asm_source_next_state)
asm_source_start_chunk:
    mov di, [U(asm_source_frame)]
    mov cx, STREAM_STATE_WORDS
    rep movsw
    xor ax, ax
    stosw

; SI returns the first unread byte. ZF marks EOF or an exhausted chunk.
asm_source_fill:
    mov si, [U(asm_source_frame)]
    mov di, U(stream_state)
    mov cx, STREAM_STATE_WORDS
    rep movsw
    call [U(stream_read)]
    jc asm_source_resume.bad
    cmp cx, ASM_SOURCE_CHUNK
    ja asm_source_resume.bad
    mov di, U(asm_source_buffer)
    rep movsb
    mov [U(asm_end)], di
    mov si, U(stream_state)
    mov di, U(asm_source_next_state)
    mov cx, STREAM_STATE_WORDS
    rep movsw
asm_source_resume:
    mov bx, [U(asm_source_frame)]
    mov si, [bx+ASM_FRAME_SKIP]
    add si, U(asm_source_buffer)
    mov [U(asm_scan)], si
    cmp si, [U(asm_end)]
    ja .bad
    clc
    ret
.bad:
    stc
    ret

asm_source_include:
    cmp byte [si], ' '
    ja .bad
    call skip_spaces
    cmp byte [si], '"'
    jne .bad
    call shell_path_word
    jc .bad
    call asm_end_line
    jc .bad
    mov si, dx
    call asm_source_find_include
    jc .bad
    call asm_source_push
    jc .bad
    mov si, U(stream_state)
    call asm_source_start_chunk
    jnc .done
.bad:
    say asm_include_error
    stc
.done:
    ret

; Save the current reader's resume position and reserve the next frame.
asm_source_push:
    mov bx, [U(asm_source_frame)]
    cmp bx, U(asm_source_initial)-ASM_FRAME_BYTES
    jae .full
    mov ax, [U(asm_scan)]
    sub ax, U(asm_source_buffer)
    mov [bx+ASM_FRAME_SKIP], ax
    add bx, ASM_FRAME_BYTES
    mov [U(asm_source_frame)], bx
    clc
    ret
.full:
    stc
    ret

; Search the working directory first, then the requested include directories.
asm_source_find_include:
    push si
    call asm_source_open
    pop dx
    jnc .done
    mov si, dx
    cmp byte [si], '/'
    je .missing
    mov bx, U(asm_include_paths)
.candidate:
    cmp bx, [U(asm_include_path_end)]
    jae .missing
    push bx
    push dx
    mov si, [bx]
    mov di, U(root_buffer_a)
    call copy_string
    dec di
    cmp byte [di-1], '/'
    je .append
    mov al, '/'
    stosb
.append:
    mov si, dx
    call copy_string
    mov si, U(root_buffer_a)
    add si, FILE_NAME
    cmp si, di
    jb .next
    mov si, U(root_buffer_a)
    call asm_source_open
.next:
    pop dx
    pop bx
    jnc .done
    add bx, 2
    jmp .candidate
.missing:
    stc
.done:
    ret

; Each repetition rewinds to the line after its %rep. Includes can run
; inside the body, and the opening and closing lines share a source frame.
asm_repeat_open:
    test byte [ds:bp], ASM_PP_SKIP
    jnz .done
    call asm_pp_logic_or
    jc .done
    call asm_end_line
    jc .done
    test ax, ax
    js asm_invalid
    mov bx, [U(asm_repeat_top)]
    cmp bx, U(asm_repeat_frames_end)
    je asm_invalid
    add word [U(asm_repeat_top)], ASM_REPEAT_BYTES
    mov [bx+ASM_REPEAT_LEFT], ax
    mov si, [U(asm_source_frame)]
    mov [bx+ASM_REPEAT_SOURCE], si
    test ax, ax
    jz .skip
    lea di, [bx+ASM_REPEAT_FRAME]
    call asm_source_save_position
    mov ax, [U(asm_lineno)]
    mov [bx+ASM_REPEAT_LINE], ax
    mov al, [U(asm_pp_depth)]
    mov [bx+ASM_REPEAT_LEVEL], al
    clc
.done:
    ret
.skip:
    mov word [U(asm_repeat_skip)], 1
    clc
    ret

asm_repeat_end:
    test byte [ds:bp], ASM_PP_SKIP
    jnz .done
    call asm_end_line
    jc .done
    mov bx, [U(asm_repeat_top)]
    cmp bx, U(asm_repeat_frames)
    je asm_invalid
    sub bx, ASM_REPEAT_BYTES
    mov di, [U(asm_source_frame)]
    cmp di, [bx+ASM_REPEAT_SOURCE]
    jne asm_invalid
    mov al, [U(asm_pp_depth)]
    cmp al, [bx+ASM_REPEAT_LEVEL]
    jne asm_invalid
    dec word [bx+ASM_REPEAT_LEFT]
    jz asm_repeat_finish
    mov ax, [bx+ASM_REPEAT_LINE]
    mov [U(asm_lineno)], ax
    lea si, [bx+ASM_REPEAT_FRAME]
    ; Reuse bytes only from the same chunk on a read-only filesystem.
    mov ax, [si+STREAM_READER_OFFSET]
    cmp ax, U(source_chunk)
    je .check_chunk
    cmp ax, U(fat_chunk)
    jne .reload
.check_chunk:
    push si
    push di
    mov cx, STREAM_STATE_WORDS
    repe cmpsw
    pop di
    pop si
    jne .reload
    mov ax, [si+ASM_FRAME_SKIP]
    mov [di+ASM_FRAME_SKIP], ax
    mov si, U(asm_source_next_state)
    mov di, U(stream_state)
    mov cx, STREAM_STATE_WORDS
    rep movsw
    jmp asm_source_resume
.reload:
    mov cx, ASM_FRAME_BYTES/2
    rep movsw
    jmp asm_source_fill
.done:
    ret

asm_repeat_finish:
    sub word [U(asm_repeat_top)], ASM_REPEAT_BYTES
    clc
    ret

; Save the current chunk state and byte after the most recently read line.
asm_source_save_position:
    mov si, [U(asm_source_frame)]
    mov cx, STREAM_STATE_WORDS
    rep movsw
    mov ax, [U(asm_scan)]
    sub ax, U(asm_source_buffer)
    stosw
    ret

asm_source_frame dw 0
asm_include_error db "as: invalid include or include limit reached",13,10,0
asm_repeat_unclosed db "as: unclosed %rep",13,10,0
asm_repeat_top dw 0
asm_repeat_skip dw 0
; Assembly and native program launch share this per-shell workspace.
asm_repeat_frames equ native_launch
asm_repeat_frames_end equ asm_repeat_frames+ASM_REPEAT_DEPTH*ASM_REPEAT_BYTES
%if ASM_REPEAT_DEPTH*ASM_REPEAT_BYTES > EXEC_LAUNCH_BYTES
    %error Assembler repeat frames exceed the native launch workspace
%endif
