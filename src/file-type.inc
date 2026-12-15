cmd_file:
%ifdef CF_COMMAND_OVERLAYS
    mov word [U(file_brief)], 0
.option:
    cmp word [si], '-b'
    jne .end_options
    cmp byte [si+2], ' '
    ja .usage
    mov byte [U(file_brief)], 1
    add si, 2
    call skip_spaces
    jmp .option
.end_options:
    cmp byte [si], '-'
    jne .operand
    cmp word [si], '--'
    jne .usage
    cmp byte [si+2], ' '
    ja .usage
    add si, 2
    call skip_spaces
.operand:
    call shell_path_word
    jc .usage
    push si
    mov si, dx
    call .describe
    pop si
    or [U(file_status)], al
    cmp byte [si], 0
    jne .operand
    xor ax, ax
    mov al, [U(file_status)]
    ret
.usage:
    say file_usage
    mov ax, 2
    ret
.describe:
    cmp byte [U(file_brief)], 0
    jne .lookup
    push si
    call print
    say file_separator
    pop si
.lookup:
    call file_kind
    jc file_error
    cmp dx, FS_BINARY
    je file_probe_disk
    cmp dx, FS_EXECUTABLE
    je file_probe_disk
%else
    push si
    call file_kind
    pop si
    jc file_error
    push dx
    call print
    say file_separator
    pop dx
%endif
    mov si, U(file_text)
%ifdef CF_COMMAND_OVERLAYS
    mov bx, dx
    shl bx, 1
    cmp bx, strict byte file_kinds_end-file_kinds
    jae .print
    mov si, [U(file_kinds)+bx]
%else
    cmp dx, FS_DIR
    jne .ordinary
    mov si, U(file_dir)
    jmp .print
.ordinary:
    cmp dx, FS_COMMAND
    jne .binary
    mov si, U(file_utility)
    jmp .print
.binary:
    cmp dx, FS_EXECUTABLE
    jne .kernel
    mov si, U(file_native)
    jmp .print
.kernel:
    cmp dx, FS_KERNEL
    je .com
    cmp dx, FS_BOOTSTRAP
    jne .device
.com:
    mov si, U(file_com)
    jmp .print
.device:
    cmp dx, FS_DEVICE
    jne .data
    mov si, U(file_device)
    jmp .print
.data:
    cmp dx, FS_BINARY
    jne .print
    mov si, U(file_binary)
%endif
.print:
    call print
    jmp ok

%ifdef CF_COMMAND_OVERLAYS
; The catalog distinguishes directories and devices. Inspect up to 512
; bytes of a generic file for signatures and printable text.
file_probe_disk:
    mov si, U(path_buf)
    call stream_open
    jc .local
    push dx
    push cx
    mov bx, 512
    call stream_read_prefix
    pop bx                     ; Total file length, low word.
    pop di
    jc file_error
    jmp .sample
.local:
    mov si, U(path_buf)
    call open_resolved
    jc file_error
    mov bx, cx
    xor di, di
.sample:
    mov dx, U(file_empty)
    test cx, cx
    jz .print
    cmp cx, EXEC_HEADER
    jb .short_magic
    cmp word [si], EXEC_MAGIC
    jne .tar_magic
    test di, di
    jnz .tar_magic
    call native_abi_match
    jne .tar_magic
    mov ax, [si+2]
    test ax, ax
    jz .tar_magic
    cmp word [si+6], EXEC_HEAP_TAG
    jne .native_size
    push bx
    call native_heap_sizes
    pop bx
    jc .tar_magic
    mov dx, U(file_native)
    test byte [si+5], SPLIT_EXEC_DATA_FLAG >> 8
    jz .print
    mov dx, U(file_native_split)
    jmp .print
.native_size:
    add ax, [si+4]
    jc .tar_magic
    add ax, EXEC_HEADER
    jc .tar_magic
    cmp ax, bx
    mov dx, U(file_native)
    je .print
.tar_magic:
    cmp cx, 263
    jb .short_magic
    cmp word [si+257], 'us'
    jne .short_magic
    cmp word [si+259], 'ta'
    jne .short_magic
    cmp byte [si+261], 'r'
    jne .short_magic
    mov al, [si+262]
    and al, 0xdf
    mov dx, U(file_tar)
    jz .print
.short_magic:
    cmp cx, 4
    jb .compressed
    cmp word [si], 0x457f
    jne .zip_magic
    cmp word [si+2], 'LF'
    mov dx, U(file_elf)
    je .print
.zip_magic:
    cmp word [si], 'PK'
    jne .cpio_magic
    cmp word [si+2], 0x0403
    mov dx, U(file_zip)
    je .print
    cmp word [si+2], 0x0605
    je .print
.cpio_magic:
    cmp cx, 110                 ; The fixed SVR4 header is 110 bytes.
    jb .compressed
    cmp word [si], '07'
    jne .compressed
    cmp word [si+2], '07'
    jne .compressed
    mov dx, U(file_cpio)
    cmp word [si+4], '01'
    je .print
    cmp word [si+4], '02'
    je .print
.compressed:
    cmp cx, 3
    jb .text
    cmp word [si], 0x8b1f
    jne .compress_magic
    cmp byte [si+2], 8
    mov dx, U(file_gzip)
    je .print
.compress_magic:
    cmp word [si], 0x9d1f
    jne .mz_magic
    mov al, [si+2]
    and al, 0x7f
    sub al, 9
    cmp al, 7
    mov dx, U(file_compress)
    jbe .print
.mz_magic:
    cmp cx, 28
    jb .media_magic
    cmp word [si], 'MZ'
    jne .media_magic
    mov ax, [si+2]              ; Bytes in a partial final DOS page.
    cmp ax, 511
    ja .text
    mov dx, [si+4]
    test dx, dx
    je .text
    test ax, ax
    jz .pages
    dec dx
.pages:
    push cx
    mov cx, dx
    shl cx, 9
    shr dx, 7
    add ax, cx                 ; DX:AX is the claimed DOS image length.
    pop cx
    cmp dx, di
    ja .text
    jb .mz_header
    cmp ax, bx
    ja .text
.mz_header:
    mov bx, [si+8]
    cmp bx, 2                   ; The fixed header uses two paragraphs.
    jb .text
    mov di, bx
    shl bx, 4
    shr di, 12
    cmp di, dx
    ja .text
    jb .mz_executable
    cmp bx, ax
    ja .text
.mz_executable:
    mov dx, U(file_mz)
    jmp .print
.media_magic:
    call file_media_magic
    jnc .print
.text:
    mov dx, U(file_binary)
.char:
    lodsb
    cmp al, ' '
    jae .printable
    cmp al, 9
    jb .print
    cmp al, 13
    ja .print
    jmp .next
.printable:
    cmp al, 127
    jae .print
.next:
    loop .char
    mov dx, U(file_text)
.print:
    mov si, dx
    jmp overlay_file.print

; Keep SI and CX available for the text scan when no signature matches.
file_media_magic:
    cmp cx, 12
    jb .prefixes
    cmp word [si], 'RI'
    jne .bmp
    cmp word [si+2], 'FF'
    jne .prefixes
    cmp word [si+8], 'WA'
    jne .avi
    cmp word [si+10], 'VE'
    mov dx, U(file_wave)
    je .match
.avi:
    cmp word [si+8], 'AV'
    jne .prefixes
    cmp word [si+10], 'I '
    mov dx, U(file_avi)
    je .match
    jmp .prefixes
.bmp:
    cmp cx, 26
    jb .prefixes
    cmp word [si], 'BM'
    jne .prefixes
    mov ax, [si+6]
    or ax, [si+8]
    or ax, [si+16]
    jnz .prefixes
    mov ax, [si+14]
    cmp ax, 12
    jb .prefixes
    cmp ax, 124
    ja .prefixes
    add ax, 14
    cmp word [si+12], 0
    jne .bmp_match
    cmp [si+10], ax
    jb .prefixes
.bmp_match:
    mov dx, U(file_bmp)
.match:
    clc
    ret
.prefixes:
    push es
    push ds
    pop es
    mov di, U(file_prefixes)
.next:
    xor bx, bx
    mov bl, [di]
    inc di
    test bx, bx
    jz .missing
    cmp cx, bx
    jb .advance
    push cx
    push si
    push di
    mov cx, bx
    repe cmpsb
    pop di
    pop si
    pop cx
    je .found
.advance:
    lea di, [bx+di+2]
    jmp .next
.found:
    mov dx, [bx+di]
    pop es
    clc
    ret
.missing:
    pop es
    stc
    ret

; Prefix length, prefix bytes and description pointer.
file_prefixes:
    db 23, "; 286BSD SubC object 1", 10
    dw U(file_subc_object)
    db 24, "; 286BSD SubC object 1", 13, 10
    dw U(file_subc_object)
    db 23, "; 286BSD SubC object 2", 10
    dw U(file_subc_split_object)
    db 24, "; 286BSD SubC object 2", 13, 10
    dw U(file_subc_split_object)
    db 8, 0x89, "PNG", 13, 10, 26, 10
    dw U(file_png)
    db 6, "GIF87a"
    dw U(file_gif87)
    db 6, "GIF89a"
    dw U(file_gif89)
    db 3, 0xff, 0xd8, 0xff
    dw U(file_jpeg)
    db 4, "II", 42, 0
    dw U(file_tiff_le)
    db 4, "MM", 0, 42
    dw U(file_tiff_be)
    db 7, "%PDF-1."
    dw U(file_pdf)
    db 7, "%PDF-2."
    dw U(file_pdf)
    db 5, "OggS", 0
    dw U(file_ogg)
    db 4, "fLaC"
    dw U(file_flac)
    db 0

file_png db "PNG image data",13,10,0
file_subc_object db "286BSD SubC link object",13,10,0
file_subc_split_object db "286BSD SubC split link object",13,10,0
file_gif87 db "GIF image data, version 87a",13,10,0
file_gif89 db "GIF image data, version 89a",13,10,0
file_jpeg db "JPEG image data",13,10,0
file_tiff_le db "TIFF image data, little-endian",13,10,0
file_tiff_be db "TIFF image data, big-endian",13,10,0
file_pdf db "PDF document",13,10,0
file_ogg db "Ogg data",13,10,0
file_flac db "FLAC audio data",13,10,0
file_wave db "RIFF WAVE audio data",13,10,0
file_avi db "RIFF AVI video data",13,10,0
file_bmp db "PC bitmap image data",13,10,0

file_brief db 0
file_status db 0
file_usage db "usage: file [-b] PATH ...",13,10,0
file_kinds dw U(file_text), U(file_dir), U(file_text), U(file_utility)
           dw U(file_device), U(file_text), U(file_binary), U(file_native)
           dw U(file_com), U(file_com)
file_kinds_end:
file_empty db "empty",13,10,0
file_tar db "POSIX tar archive",13,10,0
file_elf db "ELF binary",13,10,0
file_zip db "Zip archive data",13,10,0
file_cpio db "SVR4 cpio archive",13,10,0
file_gzip db "gzip compressed data",13,10,0
file_compress db "compress'd data",13,10,0
file_mz db "DOS MZ executable",13,10,0
%endif

file_separator db ": ",0
file_text db "text",13,10,0
file_dir db "directory",13,10,0
file_utility db "286BSD system utility",13,10,0
file_native db "286BSD native i286 executable",13,10,0
%ifdef CF_COMMAND_OVERLAYS
file_native_split db "286BSD native i286 executable, separate instruction and data segments",13,10,0
%endif
file_com db "DOS COM executable, 286BSD kernel",13,10,0
file_device db "character device",13,10,0
file_binary db "binary data",13,10,0
