; A VFAT name is a reverse run of 13-character entries followed by its
; short entry. Decode only bounded ASCII names, and keep the short alias
; whenever the long name or its association is invalid.
%define FAT_LFN_ATTR 0x0f
%define FAT_LFN_LAST 0x40
%define FAT_LFN_WORDS 13

; DI is the long entry. Preserve the directory scan position.
fat_lfn_piece:
    pusha
    mov al, [di]
    test al, 0xa0
    jnz .bad
    mov bl, al
    and bl, 0x1f
    jz .bad
    cmp bl, (FILE_NAME+FAT_LFN_WORDS-1)/FAT_LFN_WORDS
    ja .bad
    cmp byte [di+12], 0
    jne .bad
    cmp word [di+FAT_ENTRY_CLUSTER], 0
    jne .bad
    mov ah, [di+13]
    test al, FAT_LFN_LAST
    jz .sequence
    mov [fat_lfn_left], bl
    mov [fat_lfn_checksum], ah
    mov byte [fat_lfn_ready], 0
.sequence:
    cmp bl, [fat_lfn_left]
    jne .bad
    cmp ah, [fat_lfn_checksum]
    jne .bad
    xor bh, bh
    dec bx
    imul bx, bx, FAT_LFN_WORDS
    add bx, fat_lfn_name
    mov dl, al                  ; LAST permits a terminator and padding
    xor dh, dh
    mov si, fat_lfn_offsets
    mov cx, FAT_LFN_WORDS
.word:
    lodsb
    xor ah, ah
    push di
    add di, ax
    mov ax, [di]
    pop di
    test dh, dh
    jnz .padding
    test ax, ax
    jz .terminator
    cmp ax, 32
    jb .bad
    cmp ax, 126
    ja .bad
    cmp al, '/'
    je .bad
    cmp al, 92
    je .bad
    cmp bx, fat_lfn_name+FILE_NAME-1
    jae .bad
    mov [bx], al
    inc bx
    jmp .next
.terminator:
    test dl, FAT_LFN_LAST
    jz .bad
    mov dh, 1
    jmp .next
.padding:
    cmp ax, 0xffff
    jne .bad
.next:
    loop .word
    test dl, FAT_LFN_LAST
    jz .complete
    mov byte [bx], 0
.complete:
    dec byte [fat_lfn_left]
    jnz .done
    mov byte [fat_lfn_ready], 1
.done:
    popa
    ret
.bad:
    call fat_lfn_reset
    jmp .done

fat_lfn_reset:
    mov byte [fat_lfn_left], 0
    mov byte [fat_lfn_ready], 0
    ret

; Accept the saved run only for the immediately following short entry.
fat_lfn_name_for:
    cmp byte [fat_lfn_ready], 0
    je .bad
    cmp byte [fat_lfn_name], 0
    je .bad
    cmp byte [fat_lfn_name], '.'
    jne .verify
    cmp byte [fat_lfn_name+1], 0
    je .bad
    cmp byte [fat_lfn_name+1], '.'
    jne .verify
    cmp byte [fat_lfn_name+2], 0
    je .bad
.verify:
    push di
    xor ax, ax
    mov cx, 11
.checksum:
    ror al, 1
    add al, [di]
    inc di
    loop .checksum
    pop di
    cmp al, [fat_lfn_checksum]
    jne .bad
    mov si, fat_lfn_name
    clc
    ret
.bad:
    stc
    ret

fat_lfn_offsets db 1,3,5,7,9,14,16,18,20,22,24,28,30

%macro fat_lfn_bss 0
fat_lfn_left resb 1
fat_lfn_ready resb 1
fat_lfn_checksum resb 1
%ifdef CF_NATIVE_SOCKETS
; Keep the long entry beyond the two VFS paths while disk I/O uses rx_packet.
fat_lfn_name equ vfs_rename_path+FILE_NAME
%else
fat_lfn_name resb FILE_NAME
%endif
%endmacro
