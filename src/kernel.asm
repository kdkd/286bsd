cpu 286
bits 16
org 0x100
%include "abi.inc"
%include "path.inc"
%ifdef CF_VGA_CACHE
    %define CF_READ_ONLY_CACHE 1
    %define cf_ro_get vga_cache_get
    %define cf_ro_put vga_cache_put
    %define cf_ro_invalidate vga_cache_invalidate
%endif
%ifdef CF_RAM_CACHE
    %ifdef CF_READ_ONLY_CACHE
        %error Select one read-only cache backend
    %endif
    %define CF_READ_ONLY_CACHE 1
%endif
%ifndef SHELL_INCLUDE
    %define SHELL_INCLUDE "shell-net.inc"
%endif
%include SHELL_INCLUDE
%undef SHELL_INCLUDE
%ifdef CF_NET_DISK_STORE
    %define REBUILT_NET_STORE 1
%endif
%ifdef CF_COMMAND_OVERLAYS
    %define CF_ROOT_EXTRA (cf_root_extra_sectors > 0)
    %define CF_ROOT_THIRD (cf_root_extra_sectors > CF_ROOT_BANK_SECTORS)
%else
    %define CF_ROOT_EXTRA 0
    %define CF_ROOT_THIRD 0
%endif
%ifdef CF_COMMAND_OVERLAYS
    %define SERIAL_BIOS_PORT 1
%elifdef NO_NIC
    %define SERIAL_BIOS_PORT 1
%endif

%include "tcp-layout.inc"

%assign KC 0x08
%assign KD 0x10
%assign VIDEO 0x18
%assign TSS 0x20
%assign FIRST_LDT 0x28
%assign USER_CODE 0x0f
%assign USER_DATA 0x17
%ifdef CF_COMMAND_OVERLAYS
    %assign PROCESS_LDT_BYTES 32
%else
    %assign PROCESS_LDT_BYTES 24
%endif
%assign FIRST_ALIAS (FIRST_LDT+8*PROC_COUNT)
%assign TEMPLATE_SEG (FIRST_ALIAS+8*PROC_COUNT)
%assign STORE_SEG (TEMPLATE_SEG+8)
%define PSP_STATE_START 0x10
%ifdef CF_COMMAND_OVERLAYS
    %assign LIBRARY_CODE (WORKER_LIBRARY_SELECTOR & ~3)
%else
    %assign LIBRARY_CODE -1
%endif
%ifdef CF_NATIVE_SOCKETS
    %define GDT_DS ss
    %define GDT_ES ss
%else
    %define GDT_DS ds
    %define GDT_ES es
%endif
; Preserve the shared library's public selector across process table sizes.
%assign STACK_SEG (STORE_SEG+8)
%if STACK_SEG = LIBRARY_CODE
    %assign STACK_SEG (STACK_SEG+8)
%endif
%assign BUILD_DST (STACK_SEG+8)
%assign BUILD_SRC (BUILD_DST+8)
%assign NETBUF_SEG (BUILD_SRC+8)
%assign DOS_STAGE_SEG (NETBUF_SEG+8)
%if DOS_STAGE_SEG = LIBRARY_CODE
    %assign DOS_STAGE_SEG (DOS_STAGE_SEG+8)
%endif
%assign BUILD_LABELS (DOS_STAGE_SEG+8)
%assign DOS_TREE_SEG (BUILD_LABELS+8)
%assign DOS_TREE2_SEG (DOS_TREE_SEG+8)
%assign VIDEO_OTHER (DOS_TREE2_SEG+8)
%if VIDEO_OTHER = LIBRARY_CODE
    %assign VIDEO_OTHER (VIDEO_OTHER+8)
%endif
%if LIBRARY_CODE >= 0
    %if STACK_SEG-8 != LIBRARY_CODE && DOS_STAGE_SEG-8 != LIBRARY_CODE
        %if VIDEO_OTHER-8 != LIBRARY_CODE
            %error Shared library selector does not match the native ABI
        %endif
    %endif
%endif
%ifdef CF_COMMAND_OVERLAYS
    %ifdef NO_NIC
        %assign VIDEO_PIXELS (VIDEO_OTHER+8*(TTY_COUNT-1))
    %else
        %assign VIDEO_PIXELS VIDEO_OTHER
    %endif
%endif
%ifdef CF_AS_STORAGE
    %assign SPOOL_WORK_SEG (VIDEO_PIXELS+8)
    %assign SPOOL_WORK_RAM_BANK (0x10+(SHELL_VAR_RAM_KIB+63)/64)
    %if SPOOL_WORK_RAM_BANK < 0x20
        %assign SPOOL_WORK_RAM_BANK 0x20
    %endif
    %assign SPOOL_WORK_RAM_KIB (TTY_COUNT*SPOOL_WORK_EXTENTS*64)
    %assign EXEC_HEAP_STAGE_BANK SPOOL_WORK_RAM_BANK+TTY_COUNT*SPOOL_WORK_EXTENTS
    %assign EXEC_HEAP_STAGE_MIN_KIB ((SPOOL_WORK_RAM_BANK-0x10)*64+(EXEC_HEAP_IMAGE_MAX+1023)/1024)
    %assign EXEC_HEAP_STAGE_KIB (EXEC_HEAP_STAGE_MIN_KIB+SPOOL_WORK_RAM_KIB)
    ; Leave a staging window even when there is insufficient RAM for all work extents.
    %assign SPOOL_WORK_RAM_REQUIRED EXEC_HEAP_STAGE_KIB
%endif
%ifdef CF_COMMAND_OVERLAYS
    %assign ROOT_CATALOG_SEG (SPOOL_WORK_SEG+8)
%else
    %assign ROOT_CATALOG_SEG STORE_SEG
%endif
%ifdef CF_RAM_CACHE
    %assign RAM_CACHE_SEG ROOT_CATALOG_SEG+8
    %assign RAM_CACHE_BANK EXEC_HEAP_STAGE_BANK+1
    %define RAM_CACHE_BANKS 4
    %define RAM_CACHE_KIB (64*RAM_CACHE_BANKS)
    %define RAM_CACHE_REQUIRED ((RAM_CACHE_BANK+RAM_CACHE_BANKS-0x10)*64)
    %if RAM_CACHE_BANK+RAM_CACHE_BANKS > 0x100
        %error Extended RAM cache exceeds the 286 address space
    %endif
%endif
%assign DOS_STAGE_BYTES 0xff00
%assign DOS_RECLAIM_SEG 0x1000
%assign KSTACK_SIZE 384
%assign STACK_TOP (PROC_COUNT*KSTACK_SIZE+768)
%assign STACK_BOOKKEEPING (STACK_TOP+(SYSCALL+1)*8)
%assign TTY_FEED_OFFSET (STACK_BOOKKEEPING+TCP_BUFFER_SLOTS*TCP_SESSION_SIZE)
%ifdef CF_COMMAND_OVERLAYS
    %assign TTY_FEED_FIRST 0
%else
    %assign TTY_FEED_FIRST TTY_COUNT
%endif
%assign LOGIN_HISTORY_OFFSET (TTY_FEED_OFFSET+(PROC_COUNT-TTY_FEED_FIRST)*TTY_FEED_BYTES)
%assign LOGIN_STAMP_OFFSET (LOGIN_HISTORY_OFFSET+LOGIN_HISTORY_COUNT*LOGIN_HISTORY_BYTES)
%ifdef CF_COMMAND_OVERLAYS
    %assign SESSION_COMMAND_OFFSET (LOGIN_STAMP_OFFSET+LOGIN_HISTORY_COUNT*LOGIN_STAMP_BYTES)
%else
    %assign SESSION_COMMAND_OFFSET LOGIN_STAMP_OFFSET
%endif
%ifdef CF_COMMAND_OVERLAYS
    %assign WORKER_COMMAND_BYTES 16
    %assign WORKER_COMMAND_OFFSET (SESSION_COMMAND_OFFSET+TTY_COUNT*(COMMAND_CHARS+1))
    %assign TOP_SEEN_OFFSET (WORKER_COMMAND_OFFSET+(PROC_COUNT-TTY_COUNT)*WORKER_COMMAND_BYTES)
    %assign TOP_STATES_OFFSET (TOP_SEEN_OFFSET+2*PROC_COUNT)
    %assign BOOT_MESSAGES_OFFSET (TOP_STATES_OFFSET+2*PROC_VT_PARKED)
%else
    %assign TOP_SEEN_OFFSET (SESSION_COMMAND_OFFSET+TTY_COUNT*(COMMAND_CHARS+1))
    %assign BOOT_MESSAGES_OFFSET (TOP_SEEN_OFFSET+2*PROC_COUNT)
%endif
%assign PROCESS_TICKS_OFFSET (BOOT_MESSAGES_OFFSET+2*BOOT_MESSAGE_COUNT)
%ifdef CF_COMMAND_OVERLAYS
    %assign PROCESS_TICKS_HIGH (PROCESS_TICKS_OFFSET+2*PROC_COUNT)
    %assign PROCESS_SAMPLE_OFFSET (PROCESS_TICKS_HIGH+2*PROC_COUNT)
%else
    %assign PROCESS_SAMPLE_OFFSET (PROCESS_TICKS_OFFSET+2*PROC_COUNT)
%endif
%assign PROCESS_PERCENT_OFFSET (PROCESS_SAMPLE_OFFSET+2*PROC_COUNT)
%assign WORKER_DEADLINE_OFFSET (PROCESS_PERCENT_OFFSET+2*PROC_COUNT)
%assign WORKER_SLEEPING_OFFSET (WORKER_DEADLINE_OFFSET+2*PROC_COUNT)
%assign WORKER_KIND_OFFSET (WORKER_SLEEPING_OFFSET+2*PROC_COUNT)
%assign WORKER_STATUS_OFFSET (WORKER_KIND_OFFSET+2*PROC_COUNT)
%assign SAVED_SP_OFFSET (WORKER_STATUS_OFFSET+2*PROC_COUNT)
%ifdef CF_COMMAND_OVERLAYS
    %assign WORKER_WAIT_OFFSET (SAVED_SP_OFFSET+2*PROC_COUNT)
    %assign TFTPC_NAME_OFFSET (WORKER_WAIT_OFFSET+2*PROC_COUNT)
%else
    %assign TFTPC_NAME_OFFSET (SAVED_SP_OFFSET+2*PROC_COUNT)
%endif
%ifdef NO_NIC
    %assign VFS_STATE_OFFSET TFTPC_NAME_OFFSET
%else
    %assign DNS_NAME_OFFSET (TFTPC_NAME_OFFSET+FILE_NAME)
    %assign DNS_NAME_END (DNS_NAME_OFFSET+DNS_NAME_BYTES)
    %ifdef CF_NATIVE_SOCKETS
        %assign DNS_DECODED_OFFSET DNS_NAME_END
        %assign DNS_TARGET_OFFSET DNS_DECODED_OFFSET+DNS_WIRE_NAME_MAX
        %assign FTP_UPLOAD_PATH DNS_TARGET_OFFSET+DNS_NAME_BYTES
    %else
        %assign FTP_UPLOAD_PATH DNS_NAME_END
    %endif
    %assign FTP_LINE_OFFSET (FTP_UPLOAD_PATH+FILE_NAME)
    %assign VFS_STATE_OFFSET (FTP_LINE_OFFSET+FTP_LINE+1)
%endif
%ifdef CF_COMMAND_OVERLAYS
    %assign VFS_STATE_BYTES (FILE_NAME+VFS_STORAGE_FDS*2)
    %assign VFS_STATE_BASE VFS_STATE_OFFSET
    %assign VFS_DESC_COUNT ((PROC_COUNT-TTY_COUNT)*(VFS_RAM_FDS+3)+TTY_COUNT)
    %assign VFS_DESC_REFS VFS_FD_BYTES
    %assign VFS_DESC_BYTES (VFS_FD_BYTES+2)
    %assign VFS_DESC_BASE (VFS_STATE_OFFSET+PROC_COUNT*VFS_STATE_BYTES)
    %assign RAM_OBJECTS (VFS_DESC_BASE+VFS_DESC_COUNT*VFS_DESC_BYTES)
%else
    %assign VFS_STATE_BYTES (FILE_NAME+VFS_STORAGE_FDS*VFS_FD_BYTES)
    %assign VFS_STATE_BASE (VFS_STATE_OFFSET-TTY_COUNT*VFS_STATE_BYTES)
    %assign RAM_OBJECTS (VFS_STATE_OFFSET+(PROC_COUNT-TTY_COUNT)*VFS_STATE_BYTES)
%endif
%assign SWAP_TRANSFER_MASK (RAM_OBJECTS+VFS_OBJECTS*RAM_OBJECT_BYTES)
%assign SWAP_MASKS (SWAP_TRANSFER_MASK+2)
%assign SWAP_STATE_END (SWAP_MASKS+2*(PROC_COUNT-TTY_COUNT))
%ifdef CF_ROOT
    %assign SPOOL_REFS SWAP_STATE_END
    %assign FAT_PATH (SPOOL_REFS+SPOOL_WIDE_GROUPS*8-1)
    %assign SPOOL_STATE_END (FAT_PATH+FILE_NAME)
%else
    %assign SPOOL_STATE_END SWAP_STATE_END
%endif
%ifdef CF_EXTENDED_IO
    %assign TEXT_STATE_BYTES (2*(PROC_COUNT-TTY_COUNT))
    %assign EXEC_SPOOL SPOOL_STATE_END
    %assign SWAP_TEXT_FLAGS (EXEC_SPOOL+TEXT_STATE_BYTES)
    %assign SWAP_TEXT_SUM (SWAP_TEXT_FLAGS+TEXT_STATE_BYTES)
    %assign SPOOL_CAPTURE_RECORD (SWAP_TEXT_SUM+TEXT_STATE_BYTES)
    %assign SPOOL_CAPTURE_POS (SPOOL_CAPTURE_RECORD+2*TTY_COUNT)
    %assign TEXT_STATE_END (SPOOL_CAPTURE_POS+2*TTY_COUNT)
%else
    %assign TEXT_STATE_END SPOOL_STATE_END
%endif
%ifdef CF_COMMAND_OVERLAYS
    %assign VGA_WORKER_ALLOWED TEXT_STATE_END
    %assign SPOOL_STAGE_RECORD (VGA_WORKER_ALLOWED+2*PROC_COUNT)
    %assign SPOOL_STAGE_SIZE (SPOOL_STAGE_RECORD+2*TTY_COUNT)
    %assign SPOOL_STAGE_PARENT (SPOOL_STAGE_SIZE+2*TTY_COUNT)
    %assign SPOOL_STAGE_PARENT_ID (SPOOL_STAGE_PARENT+2*TTY_COUNT)
    %assign WORKER_PARENT_OFFSET (SPOOL_STAGE_PARENT_ID+2*TTY_COUNT)
    %assign WORKER_TERMSIG_OFFSET (WORKER_PARENT_OFFSET+2*PROC_COUNT)
    %assign WORKER_BREAKS (WORKER_TERMSIG_OFFSET+2*PROC_COUNT)
    %assign STACK_STATE_END (WORKER_BREAKS+2*(PROC_COUNT-TTY_COUNT))
%else
    %assign STACK_STATE_END TEXT_STATE_END
%endif
%ifdef CF_AS_STORAGE
    ; Keep the CF capture records off the DOS loader's main segment.
    %assign SPOOL_WORK_RECORD STACK_STATE_END
    %assign SPOOL_WORK_PAGES (SPOOL_WORK_RECORD+2*TTY_COUNT*SPOOL_WORK_EXTENTS)
    %assign STACK_STATE_END (SPOOL_WORK_PAGES+2*TTY_COUNT*SPOOL_WORK_EXTENTS)
%endif
%ifdef CF_NATIVE_SOCKETS
    ; Keep the per-terminal link buffers out of the nearly full store segment.
    %assign CLOCK_LINK_BASE STACK_STATE_END
    %assign CLOCK_LINK_SEG STACK_SEG
    %assign STACK_STATE_END (CLOCK_LINK_BASE+TTY_COUNT*CLOCK_MODULE_BYTES)
%else
    %assign CLOCK_LINK_BASE CLOCK_STORE_OFFSET
    %assign CLOCK_LINK_SEG STORE_SEG
%endif
%ifdef CF_VT_SWAP
    %assign VT_BITMAP_BYTES ((CF_VT_SWAP_SECTORS+7)/8)
    %assign VT_BITMAPS STACK_STATE_END
    %assign STACK_CLEAR_END (VT_BITMAPS+(TTY_COUNT-1)*VT_BITMAP_BYTES)
%else
    %assign STACK_CLEAR_END STACK_STATE_END
%endif
%ifdef CF_COMMAND_OVERLAYS
    %assign CF_FILE_EXTENT_BYTES 6
    %assign CF_FILE_EXTENTS 256
    %assign EXEC_ARGS_OFFSET STACK_CLEAR_END
    %assign CF_FILE_MAP (EXEC_ARGS_OFFSET+EXEC_ARG_BYTES)
    %assign LDT_STORAGE ((CF_FILE_MAP+CF_FILE_EXTENTS*CF_FILE_EXTENT_BYTES+7)&~7)
%else
    %assign LDT_STORAGE ((STACK_CLEAR_END+7)&~7)
%endif
%assign LDT_END (LDT_STORAGE+PROCESS_LDT_BYTES*PROC_COUNT)
%ifdef CF_COMMAND_OVERLAYS
    %assign VGA_FONT_GLYPHS 128
    %assign VGA_PALETTE_BYTES (256*3)
    %assign VGA_FONT_OFFSET LDT_END
    %assign VGA_DAC_OFFSET (VGA_FONT_OFFSET+VGA_FONT_GLYPHS*8)
    %assign VGA_TEXT_COLUMNS (VGA_WIDTH/8)
    %assign VGA_TEXT_RUN_OFFSET (VGA_DAC_OFFSET+VGA_PALETTE_BYTES)
    %assign VGA_MOUSE_PIXELS_OFFSET (VGA_TEXT_RUN_OFFSET+VGA_TEXT_COLUMNS)
    %assign VGA_SEQ_REGS 5
    %assign VGA_CRTC_REGS 25
    %assign VGA_GC_REGS 9
    %assign VGA_ATTR_REGS 21
    %assign VGA_REG_BYTES (1+VGA_SEQ_REGS+VGA_CRTC_REGS+VGA_GC_REGS+VGA_ATTR_REGS)
    %assign VGA_REG_SNAPSHOT_OFFSET (VGA_MOUSE_PIXELS_OFFSET+64)
    %assign ATA_LOG_OFFSET (VGA_REG_SNAPSHOT_OFFSET+VGA_REG_BYTES)
    %assign ATA_LOG_BYTES 128
    %assign ATA_LOG_END (ATA_LOG_OFFSET+ATA_LOG_BYTES)
%ifdef CF_HTTP
    %assign HTTP_LINE_SIZE 96
    %assign HTTP_LINE_BYTES (HTTP_LINE_SIZE+9)
    %assign HTTP_LINE_OFFSET ATA_LOG_END
    %assign STACK_REGION (HTTP_LINE_OFFSET+HTTP_LINE_BYTES)
%else
    %assign STACK_REGION ATA_LOG_END
%endif
%else
    %assign STACK_REGION LDT_END
%endif
%ifdef CF_COMMAND_OVERLAYS
    %assign WORKER_LIBRARY_OFFSET ((STACK_REGION+1)&~1)
    %assign CAPTURE_GROUP_POOL WORKER_LIBRARY_OFFSET+WORKER_LIBRARY_BYTES
    %assign STACK_REGION CAPTURE_GROUP_POOL+TTY_COUNT*PIPE_CAPACITY
%endif
%ifdef CF_NATIVE_SOCKETS
    %assign GDT_OFFSET (STACK_REGION+7)&~7
    %ifdef CF_RAM_CACHE
        %assign STACK_REGION (GDT_OFFSET+RAM_CACHE_SEG+8)
    %else
        %assign STACK_REGION (GDT_OFFSET+ROOT_CATALOG_SEG+8)
    %endif
%endif
%assign PROCESS_PARAS (SHELL_BANKS*SHELL_ARENA_PARAGRAPHS+WORKER_BANKS*(WORKER_BYTES/16))
%assign PROCESS_KIB (PROCESS_PARAS/64)
%assign HIGH_ARENA_KIB (PROCESS_PARAS+(NETBUF_BYTES+15)/16+63)/64
%if HIGH_ARENA_KIB > (BOOT_ASM_BANK-0x10)*64-8
    %error High-memory process arenas overlap assembler labels
%endif
%if TTY_COUNT > CONVENTIONAL_TTYS
    %assign PROCESS_LOW_PARAS (PROCESS_PARAS-(TTY_COUNT-CONVENTIONAL_TTYS)*SHELL_ARENA_PARAGRAPHS)
%else
    %assign PROCESS_LOW_PARAS PROCESS_PARAS
%endif
%ifdef CF_AS_STORAGE
    %if SPOOL_WORK_RAM_BANK < 0x1a || PROCESS_KIB >= (SPOOL_WORK_RAM_BANK-0x10)*64
        %error Assembler work extents overlap the existing high-memory arenas
    %endif
    %if SPOOL_WORK_RAM_BANK+TTY_COUNT*SPOOL_WORK_EXTENTS > 0x100
        %error Assembler work extents exceed the 286 segment layout
    %endif
%endif

%assign F_DI 0
%assign F_SI 2
%assign F_BP 4
%assign F_BX 8
%assign F_DX 10
%assign F_CX 12
%assign F_AX 14
%assign F_ES 16
%assign F_DS 18
%assign F_IP 20
%assign F_CS 22
%assign F_FLAGS 24
%assign F_SP 26
%assign F_SS 28
%assign FRAME_SIZE 30

; Process indexes are doubled. Return the owner's doubled terminal index.
%macro tty_slot 1
%ifdef CF_COMMAND_OVERLAYS
    mov %1, [process_ttys+%1]
%else
    and %1, 2*TTY_COUNT-2
%endif
%endmacro

%macro tty_slot_from 2
%ifdef CF_COMMAND_OVERLAYS
    mov %1, [process_ttys+%2]
%else
    mov %1, %2
    and %1, 2*TTY_COUNT-2
%endif
%endmacro

entry:
    jmp near start
%ifndef CLOCK_INCLUDE
    %define CLOCK_INCLUDE "rootfs/usr/src/sys/i286/clock.s"
%endif
%include CLOCK_INCLUDE
%undef CLOCK_INCLUDE
    times CLOCK_MODULE_BYTES-($-clock_module) db 0x90
%ifdef CF_NATIVE_SOCKETS
    align 2, db 0x90
%endif

start:
    push cs
    pop ds
    smsw ax
    test al, 1
    jnz wrong_mode
    call probe_extended
    push ax
    push dx
    mov bx, CORE_PARAS
    test dx, dx
    jnz .template
    add bx, PROCESS_LOW_PARAS
.template:
    mov ax, [2]                 ; DOS PSP end of allocated block
    mov dx, cs
    sub ax, dx
    mov cx, bx
    add cx, CORE_AUX_PARAS
%ifdef CF_COMMAND_OVERLAYS
    xor di, di
%endif
%if NETBUF_BYTES
    push bx
    mov bx, sp
    cmp word [ss:bx+2], 0     ; saved high-arena flag
    pop bx
    jne .enough
    add cx, (NETBUF_BYTES+15)/16
.enough:
%endif
    cmp ax, cx
%ifdef CF_COMMAND_OVERLAYS
    jae .allocated
    ; Keep every real-mode write inside the DOS allocation. Only the
    ; process arenas can move below the PSP after the protected-mode jump.
    cmp word [0], 0x20cd
    jne too_small
    mov si, sp
    cmp word [ss:si], 0
    jne too_small
    cmp dx, 0xa000
    jae too_small
    cmp dx, DOS_RECLAIM_SEG+PROCESS_LOW_PARAS
    jb too_small
    sub cx, PROCESS_LOW_PARAS
    jb too_small
    cmp ax, cx
    jb too_small
    sub bx, PROCESS_LOW_PARAS
    inc di
.allocated:
%else
    jb too_small
%endif

    ; The template may span the DOS loader's original stack address.
    ; Move to the reserved kernel stack before copying the template.
    pop dx
    pop bp
    mov ax, cs
    add ax, bx
    add ax, (TEMPLATE_BYTES+15)/16+STORE_PARAS
    mov ss, ax
    mov sp, STACK_TOP
%ifdef CF_COMMAND_OVERLAYS
    push di
%endif

    ; Preserve the writable image prefix before the loader patches it.
    mov ax, cs
    add ax, bx
    mov es, ax
    mov si, 0x100
    xor di, di
    mov cx, TEMPLATE_BYTES
    cld
    rep movsb
    mov [template_real], ax
    mov [boot_high], dx
%if TTY_COUNT > CONVENTIONAL_TTYS
    test dx, dx
    jz .low_ttys
    mov word [boot_tty_limit], TTY_COUNT
    mov byte [probe_shell_count], '0'+TTY_COUNT
.low_ttys:
%endif
    mov [boot_extended], bp
%ifdef CF_COMMAND_OVERLAYS
    call worker_memory_layout
    pop word [boot_reclaimed]
%endif

    int 0x12
    mov [cs:boot_kib], ax
%ifdef CF_COMMAND_OVERLAYS
    call probe_bios_equipment
%endif
    mov ax, 3
    int 0x10
    push cs
    pop ds
    push cs
    pop es
    cld
    xor ax, ax
    mov di, bss_start
    mov cx, memory_end-bss_start
    rep stosb
%ifdef CF_NATIVE_SOCKETS
    call init_gdt
%endif
%ifdef SERIAL_BIOS_PORT
    call console_bios_port
%endif
%ifdef CF_COMMAND_OVERLAYS
    cmp word [0], 0x20cd        ; A real DOS PSP is present.
    jne .stage
    mov ah, 0x0d                ; Flush DOS disk buffers before raw ATA I/O.
    int 0x21
    push cs
    pop ds
    call dos_loader_options
.stage:
    ; Real-mode IOPL and NT stay clear on a 286. Preserve the loader's
    ; FLAGS and keep interrupts disabled until the original flags return.
    pushf
    cli
    push word 0x7002
    popf
    pushf
    pop ax
    popf
    test ah, 0x70
    jz .clock_286
    mov word [boot_cpu_name], 'i3'
    mov word [boot_cpu_name+2], '86'
    mov byte [boot_cpu_name+4], '+'
    jmp short .cpu_ready
.clock_286:
    call cpu_clock_probe
.cpu_ready:
    call probe_bios_rom
    call probe_vbe
    call probe_video_rom
%ifdef CF_VGA_CACHE
    call vga_cache_probe_rom
%endif
%endif
%ifdef CF_ROOT
    call disk_stage_init
%else
    call dos_stage_source
%endif

    ; Build the 24-bit linear base of this DOS segment.
    mov ax, cs
    call segment_base
    mov [load_base], ax
    mov [load_base+2], dx

    mov di, gdt+KC
    xor bx, bx
    call patch_base
    add di, 8
    call patch_base
    mov di, gdt+TSS
    mov bx, tss286
    call patch_base

    ; Keep the local tables with the runtime stacks, outside the COM image.
    mov ax, ss
    mov es, ax
    mov di, LDT_STORAGE
    mov dx, PROC_COUNT
.ldt_init:
    mov si, shell_ldt
    cmp dx, PROC_COUNT-TTY_COUNT
    ja .ldt_template
    mov si, worker_ldt
.ldt_template:
    mov cx, 12
    rep movsw
%ifdef CF_COMMAND_OVERLAYS
    ; Only shell LDTs can map a variable bank. Leave worker entries empty.
    xor ax, ax
    stosw
    stosw
    stosw
    stosw
    cmp dx, PROC_COUNT-TTY_COUNT
    jbe .ldt_next
    mov ax, PROC_COUNT
    sub ax, dx
    cmp al, [boot_shell_var_count]
    jae .ldt_next
    mov bl, [boot_shell_var_bank]
    push dx
    mov cx, SHELL_VAR_BANK_BYTES
    mul cx
    add dl, bl
    mov word [es:di-8], SHELL_VAR_BANK_BYTES-1
    mov [es:di-6], ax
    mov [es:di-4], dl
    mov byte [es:di-3], 0xf2
    pop dx
.ldt_next:
%endif
    dec dx
    jnz .ldt_init

    mov ax, ss
    mov di, gdt+FIRST_LDT
    call stage_base
    add ax, LDT_STORAGE
    adc dx, 0
    mov cx, PROC_COUNT
.ldt_bases:
    mov [GDT_DS:di+2], ax
    mov [GDT_DS:di+4], dl
    add di, 8
    add ax, PROCESS_LDT_BYTES
    adc dx, 0
    loop .ldt_bases

    mov ax, [load_base]
    mov dx, [load_base+2]
    add ax, (CORE_PARAS*16) & 0xffff
    adc dx, CORE_PARAS >> 12
%ifdef CF_COMMAND_OVERLAYS
    cmp word [boot_reclaimed], 0
    je .bios_arenas
    mov ax, (DOS_RECLAIM_SEG*16) & 0xffff
    mov dx, DOS_RECLAIM_SEG >> 12
    jmp .place
.bios_arenas:
%endif
    cmp word [boot_high], 0
    je .place
    xor ax, ax
    mov dx, 0x10               ; physical 1 MiB, above the ISA hole
.place:
    mov di, LDT_STORAGE+8
    mov si, gdt+FIRST_ALIAS
    mov cx, PROC_COUNT
.user_bases:
    mov [es:di+2], ax
    mov [es:di+4], dl
    mov [es:di+10], ax
    mov [es:di+12], dl
    mov [GDT_DS:si+2], ax
    mov [GDT_DS:si+4], dl
    add di, PROCESS_LDT_BYTES
    add si, 8
    cmp cx, PROC_COUNT-TTY_COUNT
    jbe .worker_base
%if TTY_COUNT > CONVENTIONAL_TTYS
    ; Reserve extra shell arenas only when using extended memory.
    cmp cx, PROC_COUNT-CONVENTIONAL_TTYS
    ja .shell_base
    cmp word [boot_high], 0
    je .next_base
.shell_base:
%endif
%ifdef CF_VT_SWAP
    ; ttyv0 has its own arena. All auxiliary consoles share the next one.
    cmp cx, PROC_COUNT
    je .advance_shell
    cmp cx, PROC_COUNT-TTY_COUNT+1
    jne .carry
.advance_shell:
%endif
%if SHELL_ARENA_PARAGRAPHS = 4096
    inc dx
    jmp .next_base
%else
    add ax, SHELL_ARENA_BYTES
    jmp .carry
%endif
.worker_base:
%ifdef CF_ROOT
    cmp cx, PROC_COUNT-TTY_COUNT-WORKER_BANKS
    jbe .carry
%endif
    add ax, WORKER_BYTES
.carry:
    adc dx, 0
.next_base:
    loop .user_bases
%if NETBUF_BYTES
    cmp word [boot_high], 0
    je .template_ptr
    mov [GDT_DS:gdt+NETBUF_SEG+2], ax
    mov [GDT_DS:gdt+NETBUF_SEG+4], dl
.template_ptr:
%endif
    mov ax, [template_real]
    call segment_base
    mov [GDT_DS:si+2], ax
    mov [GDT_DS:si+4], dl
    add ax, ((TEMPLATE_BYTES+15)/16)*16
    adc dx, 0
    mov [GDT_DS:si+10], ax
    mov [GDT_DS:si+12], dl
%ifdef CF_COMMAND_OVERLAYS
    ; Give the disk catalog its own 286 segment after the runtime store.
    add ax, STORE_DATA_PARAS*16
    adc dx, 0
    mov [GDT_DS:gdt+ROOT_CATALOG_SEG+2], ax
    mov [GDT_DS:gdt+ROOT_CATALOG_SEG+4], dl
%endif
    ; Use the real-mode stack base, including the store's paragraph rounding.
    mov ax, ss
    call segment_base
    mov [GDT_DS:si+STACK_SEG-TEMPLATE_SEG+2], ax
    mov [GDT_DS:si+STACK_SEG-TEMPLATE_SEG+4], dl
%if NETBUF_BYTES
    cmp word [boot_high], 0
    jne .table_addresses
    add ax, ((STACK_REGION+15)/16)*16
    adc dx, 0
    mov [GDT_DS:gdt+NETBUF_SEG+2], ax
    mov [GDT_DS:gdt+NETBUF_SEG+4], dl
.table_addresses:
%endif
    mov ax, [dos_stage_segment]
    mov di, gdt+DOS_STAGE_SEG
    call stage_base
    mov ax, [dos_tree_segment]
    mov di, gdt+DOS_TREE_SEG
    call stage_base
    mov ax, [dos_tree_segment]
    add ax, 0x1000
    add di, 8
    call stage_base
%ifdef CF_NATIVE_SOCKETS
    mov ax, ss
    call segment_base
%else
    mov ax, [load_base]
    mov dx, [load_base+2]
%endif
    add ax, gdt
    adc dx, 0
    mov [gdtr+2], ax
    mov [gdtr+4], dx
    mov ax, ss
    call segment_base
    add ax, STACK_TOP
    adc dx, 0
    mov [idtr+2], ax
    mov [idtr+4], dx

    push es
    mov ax, ss
    mov es, ax
    mov di, STACK_TOP
    mov cx, SYSCALL+1
    mov ax, exception
    mov bx, 0x8600             ; present 286 interrupt gate
    mov dx, KC
.fill_idt:
    stosw
    xchg ax, dx
    stosw
    xchg ax, dx
    xchg ax, bx
    stosw
    xchg ax, bx
    push ax
    xor ax, ax                 ; Reserved gate word, even over live DOS data.
    stosw
    pop ax
    loop .fill_idt
%ifdef CF_COMMAND_OVERLAYS
    mov word [es:STACK_TOP+2*8], nmi_exception
    mov word [es:STACK_TOP+6*8], opcode_exception
    mov word [es:STACK_TOP+7*8], npx_exception
    mov word [es:STACK_TOP+12*8], stack_exception
    mov word [es:STACK_TOP+13*8], protection_exception
    mov word [es:STACK_TOP+0x27*8], pic_irq7
    mov word [es:STACK_TOP+0x2f*8], pic_irq15
%endif
    mov word [es:STACK_TOP+0x20*8], timer
    mov word [es:STACK_TOP+SYSCALL*8], syscall
    mov byte [es:STACK_TOP+SYSCALL*8+5], 0xe6
    pop es

    cli
    lgdt [gdtr]
    lidt [idtr]
%ifdef CF_COMMAND_OVERLAYS
    mov ax, 5                  ; PE and EM. The kernel owns the coprocessor.
%else
    mov ax, 1
%endif
    lmsw ax
    jmp KC:protected

%ifdef CF_NATIVE_SOCKETS
; The per-process descriptors start with identical limits and empty bases.
; Build them in RAM to keep the linked COM inside the CF boot area.
init_gdt:
    push es
    push ss
    pop es
    mov di, gdt
    xor ax, ax
    mov cx, (gdt_end-gdt)/2
    rep stosw
    mov di, gdt
    mov si, gdt_prefix
    mov cx, FIRST_LDT/2
    rep movsw
    mov ax, PROCESS_LDT_BYTES-1
    mov dx, 0x8200
    mov cx, PROC_COUNT
    call .entries
    mov ax, SHELL_ARENA_BYTES-1
    mov dh, 0x92
    mov cx, TTY_COUNT
    call .entries
    mov ax, WORKER_BYTES-1
    mov cx, PROC_COUNT-TTY_COUNT
    call .entries
    mov cx, (gdt_suffix_end-gdt_suffix)/2
    rep movsw
    pop es
    ret
.entries:
    stosw
    add di, 2                  ; The base and reserved word are already zero.
    mov [es:di], dx
    add di, 4
    loop .entries
    ret
%endif

wrong_mode:
    mov dx, mode_error
    jmp loader_error
too_small:
    mov dx, mem_error
loader_error:
    mov ah, 9
    int 0x21
    mov ax, 0x4c01
    int 0x21

%ifdef CF_COMMAND_OVERLAYS
; Parse DOS loader options before entering protected mode.
dos_loader_options:
    push ds
    pop es
    cld
    mov si, 0x81
.options:
    call .spaces
    cmp byte [si], 13
    je .done
    cmp byte [si], '/'
    jne .usage
    mov al, [si+1]
    and al, 0xdf
    cmp byte [si+2], ':'
    jne .usage
    add si, 3
    cmp al, 'I'
    je .image
    cmp al, 'B'
    jne .usage
    cmp byte [boot_serial_rate], 0
    jne .usage
    mov di, dos_serial_rates
.rate:
    cmp byte [di], 0
    je .usage
    mov bx, di
    inc di
    push si
.compare:
    mov al, [di]
    inc di
    test al, al
    jz .matched
    cmp al, [si]
    jne .miss
    inc si
    jmp .compare
.miss:
    cmp byte [di], 0
    lea di, [di+1]
    jne .miss
    pop si
    jmp .rate
.matched:
    pop ax
    call .argument_end
    jc .usage
    ; Preserve the selected record before the network reuses the loader.
    push si
    mov cx, di
    sub cx, bx
    mov si, bx
    mov di, boot_serial_rate
    rep movsb
    pop si
    jmp .options
.image:
    cmp byte [dos_image_path], 0
    jne .usage
    mov di, dos_image_path
    mov bx, si
    mov si, dos_image_prefix
    mov cx, dos_image_prefix_bytes
    rep movsb
    mov si, bx
    xor cx, cx
.image_base:
    lodsb
    cmp al, '.'
    je .image_extension
    cmp cx, 8
    jae .usage
    cmp al, '-'
    je .image_character
    cmp al, '_'
    je .image_character
    cmp al, '0'
    jb .usage
    cmp al, '9'
    jbe .image_character
    and al, 0xdf
    cmp al, 'A'
    jb .usage
    cmp al, 'Z'
    ja .usage
.image_character:
    stosb
    inc cx
    jmp .image_base
.image_extension:
    test cx, cx
    jz .usage
    stosb
    mov bx, dos_image_extension
    mov cx, 3
.extension_byte:
    lodsb
    and al, 0xdf
    cmp al, [bx]
    jne .usage
    inc bx
    stosb
    loop .extension_byte
    call .argument_end
    jc .usage
    xor al, al
    stosb
    jmp .options
.argument_end:
    cmp byte [si], ' '
    je .end_ok
    cmp byte [si], 9
    je .end_ok
    cmp byte [si], 13
    je .end_ok
    stc
    ret
.end_ok:
    clc
.done:
    ret
.spaces:
    cmp byte [si], ' '
    je .skip
    cmp byte [si], 9
    jne .end
.skip:
    inc si
    jmp .spaces
.end:
    ret
.usage:
    mov dx, dos_serial_usage
    jmp loader_error

dos_serial_rates:
    db 96,"1200",0,48,"2400",0,24,"4800",0,12,"9600",0
    db 6,"19200",0,3,"38400",0,2,"57600",0,1,"115200",0,0
dos_serial_usage db "Use /B:RATE and /I:NAME.IMG.",13,10,"$"
dos_image_prefix db FAT_MOUNT_PATH,"/"
dos_image_prefix_end:
dos_image_prefix_bytes equ dos_image_prefix_end-dos_image_prefix
dos_image_extension db "IMG"
%endif

%ifndef CF_ROOT
; The standalone FreeDOS loader can preload source before protected mode.
; CF loaders read their source volume from disk when requested.
dos_stage_source:
    cmp word [0], 0x20cd
    jne .done
    cmp word [boot_high], 0
    je .done
    mov ax, [template_real]
    add ax, CORE_AUX_PARAS
    mov dx, ax
    add dx, 0x1000
    cmp dx, [2]
    ja .done
    mov [dos_stage_segment], ax
    mov dx, dos_source_name
    call stage_file
    mov [dos_stage_length], ax
    mov ax, [dos_stage_segment]
    cmp word [dos_stage_length], 0
    je .tree_limit
    add ax, 0x1000
.tree_limit:
    mov dx, ax
    add dx, 0x1000
    cmp dx, [2]
    ja .done
    mov [dos_tree_segment], ax
    mov dx, dos_tree_name
    call stage_open
    jc .done
    mov cx, DOS_TREE_BANK_BYTES
    call stage_read
    mov [dos_tree_length], ax
    cmp ax, DOS_TREE_BANK_BYTES
    jne .tree_close
    mov ax, [dos_tree_segment]
    add ax, 0x1000
    mov dx, ax
    add dx, 0x1000
    cmp dx, [2]
    ja .tree_close
    mov cx, DOS_TREE_BANK_BYTES
    call stage_read
    mov [dos_tree2_length], ax
.tree_close:
    call stage_close
.done:
    push cs
    pop ds
    push cs
    pop es
    cld
    ret

stage_file:
    call stage_open
    jc .missing
    mov cx, DOS_STAGE_BYTES
    call stage_read
    jmp stage_close
.missing:
    xor ax, ax
    ret

; Open DS:DX while preserving the requested real-mode destination in AX.
stage_open:
    push ax
    mov ax, 0x3d00
    int 0x21
    mov bx, ax
    pop ax
    ret

stage_read:
    push ds
    push bx
    mov ds, ax
    xor dx, dx
    mov ah, 0x3f
    int 0x21
    jnc .done
    xor ax, ax
.done:
    pop bx
    pop ds
    ret

stage_close:
    push ax
    mov ah, 0x3e
    int 0x21
    pop ax
    ret
%endif

; Convert a real-mode segment in AX to a linear address in DX:AX.
segment_base:
    mov dx, ax
    shr dx, 12
    shl ax, 4
    ret

; Populate a selector base from a real-mode segment in AX.
stage_base:
    call segment_base
    mov [GDT_DS:di+2], ax
    mov [GDT_DS:di+4], dl
    ret

patch_base:
    mov ax, [load_base]
    mov dx, [load_base+2]
    add ax, bx
    adc dx, 0
    mov [GDT_DS:di+2], ax
    mov [GDT_DS:di+4], dl
    ret

%ifdef CF_COMMAND_OVERLAYS
%include "cpu-clock.inc"
%include "boot-bios.inc"
%endif
%ifdef CF_NATIVE_SOCKETS
%include "memory-probe.inc"
%endif

protected:
    mov ax, KD
    mov ds, ax
    mov es, ax
    mov ax, STACK_SEG
    mov ss, ax
    mov sp, STACK_TOP
    mov word [tss286+4], STACK_SEG
    mov ax, TSS
    ltr ax
%ifdef CF_COMMAND_OVERLAYS
    ; Keep the first DOS PSP words for boot-path detection.
    xor ax, ax
    mov di, PSP_STATE_START
    mov cx, 0x100-PSP_STATE_START
    rep stosb
%elifndef CF_ROOT
    ; Real-mode startup has finished with the DOS PSP.
    xor ax, ax
    mov di, PSP_STATE_START
    mov cx, psp_state_end-PSP_STATE_START
    rep stosb
%endif
    mov ax, STORE_SEG
    mov es, ax
    xor ax, ax
    xor di, di
    mov cx, STORE_BYTES/2
    rep stosw
%ifndef CF_NET_DISK_CATALOG
    mov si, store_payload
    mov di, VFS_ROOT_OFFSET
    call unpack_shell
%endif
%ifdef CF_COMMAND_OVERLAYS
    mov ax, ROOT_CATALOG_SEG
    mov es, ax
    xor di, di
%ifdef CF_NET_DISK_CATALOG
    xor ax, ax
    mov cx, VFS_CATALOG_BYTES
    rep stosb
%else
    mov si, store_catalog_payload
    call unpack_shell
%endif
%endif
    mov ax, STACK_SEG
    mov es, ax
    xor ax, ax
    mov di, STACK_BOOKKEEPING
    mov cx, STACK_CLEAR_END-STACK_BOOKKEEPING
    rep stosb
    push ds
    pop es

%ifdef CF_NATIVE_SOCKETS
    ; The initial stores, stack, and loader no longer need this prefix.
    ; The disk-linked loader can have a shorter startup path.
    %if $-start < 0x860
        times 0x860-($-start) db 0x90
    %endif
reclaim_startup:
    mov di, rx_packet
    mov cx, net_boot_state_end-rx_packet
    rep stosb
%endif
    call swap_init
    call console_init
%ifdef CF_VGA_CACHE
    call vga_cache_probe
%endif
%ifdef CF_RAM_CACHE
    call ram_cache_init
%endif
    mov si, boot_msg
    call boot_log
%ifdef CF_COMMAND_OVERLAYS
    mov si, vga_boot_msg
    call boot_log
    cmp byte [boot_video_rom_size_end-1], ' '
    je .clock_log
    mov si, boot_video_rom_msg
    call boot_log
.clock_log:
    call cpu_clock_log
%endif
    mov si, no_serial_msg
    cmp byte [serial_divisor], 0
    je .serial_log
    mov si, serial_msg
%ifdef SERIAL_BIOS_PORT
    call console_serial_message
%endif
.serial_log:
    call boot_log
%ifdef CF_COMMAND_OVERLAYS
    mov si, no_npx_msg
    test byte [boot_equipment], 2
    jz .npx_log
    mov si, npx_msg
.npx_log:
    call boot_log
%endif
    call boot_memory
    call memory_boot
%ifdef CF_RAM_CACHE
    cmp byte [ram_cache_available], 0
    je .cache_reported
    mov si, ram_cache_boot
    call boot_log
.cache_reported:
%endif
    mov si, probe_msg
    call boot_log
    in al, 0x64
    mov si, keyboard_msg
    cmp al, 0xff
    jne .keyboard_log
    mov si, no_keyboard_msg
.keyboard_log:
    call boot_log
%ifdef NO_NIC
    mov si, disabled_net_msg
%else
    call nic_init
    mov si, no_net_msg
    cmp byte [nic_present], 0
    je .net_message
%ifdef CF_COMMAND_OVERLAYS
    mov si, mac+6
    mov di, net_boot_mac_end
.net_address:
    dec si
    mov al, [si]
    mov cx, 2
    call boot_hex
    dec di
    cmp si, mac
    jne .net_address
%endif
    mov si, net_msg
.net_message:
%endif
    call boot_log
    cmp byte [nic_present], 0
    je .rootfs
    mov si, inetd_msg
    call boot_log
.rootfs:
%ifdef CF_NATIVE_SOCKETS
    mov byte [inetd_disabled], INETD_ALL
%endif
    cmp word [dos_stage_length], 0
    je .init
    mov si, dos_stage_msg
    call boot_log
.init:
%ifdef CF_ROOT
    call cf_root_boot
%ifdef CF_COMMAND_OVERLAYS
    push si
    call ata_boot_log
    pop si
%endif
    call boot_log
%ifdef CF_COMMAND_OVERLAYS
    cmp byte [ata_readable], 0
    je .snapshots
%else
    cmp word [0], 0x20cd
    jne .snapshots
%endif
    call fat_mount_primary
    jc .snapshots
    mov si, mount_fat
    call boot_log
.snapshots:
%ifdef CF_NET_DISK_CATALOG
    call net_catalog_load
    jc .disk_state
%endif
%ifdef REBUILT_NET_STORE
    call net_store_load
%endif
%ifdef CF_COMMAND_OVERLAYS
    call cf_library_load
%endif
.disk_state:
    call disk_boot
    call spool_boot
%endif
    mov si, init_msg
    call boot_log
    mov word [session_user], 1
    xor bx, bx
    call login_history_open
    xor dx, dx
    call init_process
    call clock_module
%ifdef CF_COMMAND_OVERLAYS
    mov al, 0x0a               ; PIC command-port reads return pending IRQs.
    out 0x20, al
%endif
    xor bx, bx
    jmp resume

; BX is the doubled slot index. DX is the entry offset in the user image.
init_process:
    pusha
    push es
    mov es, [user_alias+bx]
    cmp bx, 2*TTY_COUNT
    jae .worker
%ifdef CF_COMMAND_OVERLAYS
    mov [process_ttys+bx], bx
%endif
    call clear_process_memory
%ifdef CF_SPLIT_SHELL
    call cf_shell_restore
%else
    mov si, shell_packed
    call unpack_shell
%endif
    jmp .frame
.worker:
    call restore_worker_template
.frame:
    mov ax, STACK_SEG
    mov es, ax
    mov di, [kernel_top+bx]
    sub di, FRAME_SIZE
    mov [ss:SAVED_SP_OFFSET+bx], di
    mov si, di
    xor ax, ax
    mov cx, FRAME_SIZE/2
    rep stosw
    mov word [es:si+F_CS], USER_CODE
    mov ax, USER_DATA
    mov [es:si+F_DS], ax
    mov [es:si+F_ES], ax
    mov [es:si+F_SS], ax
    mov [es:si+F_IP], dx
    mov word [es:si+F_FLAGS], 0x202
    mov ax, [user_sizes+bx]
    sub ax, 2
    mov [es:si+F_SP], ax
    mov word [active+bx], PROC_RUN
    mov word [ss:PROCESS_TICKS_OFFSET+bx], 0
%ifdef CF_COMMAND_OVERLAYS
    mov word [ss:PROCESS_TICKS_HIGH+bx], 0
%endif
    mov word [ss:PROCESS_SAMPLE_OFFSET+bx], 0
    mov word [ss:PROCESS_PERCENT_OFFSET+bx], 0
    mov word [tty_feed_state+bx], 0
    mov word [ss:WORKER_SLEEPING_OFFSET+bx], 0
%ifdef CF_COMMAND_OVERLAYS
    mov word [ss:WORKER_PARENT_OFFSET+bx], 0
    mov word [ss:WORKER_WAIT_OFFSET+bx], 0
    mov word [ss:WORKER_TERMSIG_OFFSET+bx], 0
    mov byte [ss:VGA_WORKER_ALLOWED+bx], 0
%endif
    pop es
    popa
    ret

clear_process_memory:
    xor di, di
    xor ax, ax
    mov cx, [user_sizes+bx]
    shr cx, 1
%if SHELL_ARENA_BYTES != USER_BYTES
    cmp bx, 2*TTY_COUNT
    jae .clear
    ; The ring-0 alias includes the padding in the final swap sector.
    mov cx, SHELL_ARENA_BYTES/2
.clear:
%endif
    rep stosw
    xor di, di
    ret

; ES is the worker bank, BX the process slot. Leave its trap frame alone.
restore_worker_template:
    call clear_process_memory
.copy:
    push ds
    mov ax, STORE_SEG
    mov ds, ax
    mov si, VFS_WORKER_IMAGE
    mov cx, worker_image_bytes
    rep movsb
    mov cx, worker_extensions_bytes
    mov di, WORKER_EXT
    rep movsb
    pop ds
    ret

%macro save_context 0
    push ds
    push es
    pusha
    mov ax, KD
    mov ds, ax
    mov es, ax
    cld
    mov bx, [current]
    mov [ss:SAVED_SP_OFFSET+bx], sp
%endmacro

timer:
%ifdef CF_COMMAND_OVERLAYS
    cmp sp, STACK_TOP-6         ; The idle loop was interrupted in ring 0.
    je .idle
%endif
    save_context
%ifdef CF_COMMAND_OVERLAYS
    test byte [cpu_irq_pending], 1
    jnz .system
    inc byte [cpu_user_ticks]
%endif
    inc word [ss:PROCESS_TICKS_OFFSET+bx]
%ifdef CF_COMMAND_OVERLAYS
    jnz .tick
    inc word [ss:PROCESS_TICKS_HIGH+bx]
    jmp .tick
.idle:
    test byte [cpu_irq_pending], 1
    jnz .system
    inc byte [cpu_idle_ticks]
    jmp .tick
.system:
    inc byte [cpu_system_ticks]
.tick:
%endif
    inc word [ticks]
%ifdef CF_COMMAND_OVERLAYS
    jnz .accounted
    inc word [ticks_high]
.accounted:
%endif
    call wake_sleepers
    inc word [subseconds]
    cmp word [subseconds], 100
    jb .poll
    mov word [subseconds], 0
    inc word [uptime_seconds]
%ifdef CF_COMMAND_OVERLAYS
    jnz .sample
    inc word [uptime_high]
.sample:
%endif
    call sample_cpu
%ifdef CF_ROOT
    call disk_tick
%endif
.poll:
    call net_poll
    mov bx, [current]
    mov al, 0x20
    out 0x20, al
    jmp schedule

%ifdef CF_COMMAND_OVERLAYS
; A disappearing request can produce IRQ7 on either PIC. Specific EOIs
; acknowledge only the indicated request and the slave's cascade line.
pic_irq15:
    push ax
    mov al, 0x67
    out 0xa0, al
    mov al, 0x62
    jmp short pic_eoi
pic_irq7:
    push ax
    mov al, 0x67
pic_eoi:
    out 0x20, al
    push ds
    push byte KD
    pop ds
    add word [pic_strays], 1
    adc word [pic_strays+2], 0
    pop ds
    pop ax
    iret
%endif

; Exceptions carry different error frames. A fault in ring 3 always arrives
; on that process's empty kernel stack, so we can discard the entire frame.
%ifdef CF_COMMAND_OVERLAYS
nmi_exception:
    mov si, 2
    jmp short exception_frame
opcode_exception:
    mov si, 6
    jmp short exception_frame
stack_exception:
    mov si, 12
    jmp short exception_frame
protection_exception:
    mov si, 13
    jmp short exception_frame
%endif
exception:
%ifdef CF_COMMAND_OVERLAYS
    mov si, -1
exception_frame:
%endif
    cld
    mov ax, KD
    mov ds, ax
    mov es, ax
    mov bx, [current]
    mov ax, [kernel_top+bx]
    sub ax, sp
    cmp ax, 10
    je .user_frame
    cmp ax, 12
    jne .fatal
    mov bp, sp
    test word [bp+4], 3
    jz .fatal
    jmp .user_fault
.user_frame:
    mov bp, sp
    test word [bp+2], 3
    jz .fatal
.user_fault:
%ifdef CF_COMMAND_OVERLAYS
    call record_user_fault
%endif
    cmp bx, 2*TTY_COUNT
    jae .capture_ready
%ifdef CF_NATIVE_SOCKETS
    cmp bx, [ping_owner]
    jne .dns_fault
    mov byte [ping_state], 0
.dns_fault:
    cmp bx, [dns_owner]
    jne .fault_io
    mov byte [dns_status], 0
.fault_io:
%endif
%ifdef CF_EXTENDED_IO
    call spool_capture_release
%endif
%ifdef CF_COMMAND_OVERLAYS
    call spool_pipe_drop_input
    call spool_stage_release
    call script_frames_release
    call vfs_close_handles
    call capture_group_reset
%endif
    mov word [capture_on+bx], 0
.capture_ready:
    cmp bx, 2*TTY_COUNT
    jae .kill_worker
%ifdef CF_COMMAND_OVERLAYS
    test bx, bx
    jnz .fault_message
    call vga_restore
.fault_message:
%endif
    call get_tty
    mov si, fault_msg
    call tty_puts
    mov sp, STACK_TOP
    mov dx, user_restart
    call init_process
    jmp schedule
.kill_worker:
    call vfs_close_worker
    call swap_release
    mov word [ss:WORKER_STATUS_OFFSET+bx], 126
    mov word [active+bx], PROC_DONE
    jmp schedule
.fatal:
%ifdef CF_COMMAND_OVERLAYS
%include "panic-frame.inc"
%else
    mov sp, STACK_TOP
%endif
    mov si, panic_msg
    call kputs
    cli
    hlt
    jmp $

%ifdef CF_COMMAND_OVERLAYS
; BP still points at the interrupted ring-3 frame. AX is its byte count.
record_user_fault:
    pusha
    mov dx, -1
    cmp ax, 12
    jne .frame
    mov dx, [bp]
    add bp, 2
.frame:
    mov di, fault_words
    mov ax, bx
    shr ax, 1
    inc ax
    stosw
    mov ax, si
    stosw
    mov si, bp
    mov cx, 5
    ss rep movsw
    mov ax, dx
    stosw
    popa
    ret

fault_record db "Fault pid vec ip cs flags sp ss err",0
%endif

syscall:
    save_context
%ifdef CF_COMMAND_OVERLAYS
    add word [syscall_count], 1
    adc word [syscall_count+2], 0
%else
    inc word [syscall_count]
%endif
    mov bp, sp
    mov ax, [bp+F_AX]
    cmp ax, SYS_LAST_CALL
    ja .invalid
    shl ax, 1
    mov si, ax
    jmp [sysvec+si]
.invalid:
    mov ax, -1
    jmp sys_return
%ifdef CF_COMMAND_OVERLAYS
.retry:
    ; Poll again at the next timer tick with the original syscall registers.
    sub word [bp+F_IP], 2
    mov bx, [current]
    mov ax, [ticks]
    inc ax
    mov [ss:WORKER_DEADLINE_OFFSET+bx], ax
    jmp worker_suspend
%endif
.write:
%ifdef CF_COMMAND_OVERLAYS
    cmp bx, 2*TTY_COUNT
    jb .terminal_write
    mov si, 1
    call vfs_stdio_handle
    cmp word [ss:di], 0
    je .terminal_write
    mov cx, [bp+F_BX]
    cmp cx, 255
    ja .invalid
    call vfs_user_span
    jc .invalid
    call vfs_descriptor_number
    jc .invalid
    jmp proc_fd_write.opened
.terminal_write:
%endif
    mov ax, [bp+F_BX]
.write_buffer:
    call get_tty
    cmp ax, 255
    ja .invalid
    mov si, [bp+F_DX]
    mov cx, si
    add cx, ax
    jc .invalid
    cmp cx, [user_sizes+bx]
    ja .invalid
    mov es, [user_alias+bx]
    mov cx, ax
    xor di, di
    mov bx, tty_putchar
    cmp word [bp+F_AX], SYS_FD_WRITE
    jne .copy_output
    cmp word [bp+F_BX], 2
    jne .copy_output
%ifdef CF_COMMAND_OVERLAYS
    call tty_stderr_writer
%else
    mov bx, tty_direct_putchar
%endif
.copy_output:
    jcxz .written
    es lodsb
    call bx
    jc .written
    inc di
    loop .copy_output
.written:
    mov ax, di
    jmp sys_return
.read:
    cmp bx, 2*TTY_COUNT
    jae proc_tty_read
%ifdef CF_COMMAND_OVERLAYS
    call tty_take_byte
    jnc .read_activity
    jmp .read_terminal
.tty_break:
    cmp bx, 2*TTY_COUNT
    jae .invalid
    mov ax, [tty_feed_state+bx]
    inc ah
    and ah, TTY_FEED_BYTES-1
    cmp ah, al
    je .read_empty
.read_terminal:
%endif
    call get_tty
%ifndef NO_NIC
    or dl, dl
    jnz .net_input
%endif
    call console_getchar
%ifdef CF_VT_SWAP
    mov bx, [current]
    cmp word [active+bx], PROC_VT_PARKED
    jne .read_local
    mov word [bp+F_AX], 0
    jmp schedule
.read_local:
%endif
%ifndef NO_NIC
    jmp .read_done
.net_input:
    call net_getchar
.read_done:
%endif
%ifdef CF_COMMAND_OVERLAYS
    cmp word [bp+F_AX], SYS_TTY_BREAK
    je .read_break
.read_activity:
%endif
    test al, al
    jz sys_return
    mov bx, [current]
    tty_slot bx
    mov dx, [uptime_seconds]
    mov [session_input+bx], dx
    jmp sys_return
%ifdef CF_COMMAND_OVERLAYS
.read_break:
    test al, al
    jz .read_empty
    mov bx, [current]
    cmp al, 3
    je .interrupt
    mov dl, al
    call tty_queue_byte
.read_empty:
    jmp vfs_empty
.interrupt:
    mov word [tty_feed_state+bx], 0
    jmp .read_activity
%endif
.tty:
    call get_tty
    mov ax, dx
    jmp sys_return
.logout:
    cmp bx, 2
    jb .invalid
    cmp bx, 2*TTY_COUNT
    jae .invalid
%ifndef NO_NIC
    call get_tty
    call net_close_tty
%endif
    call drop_session
%ifdef NO_NIC
    xor dx, dx
    call init_process
%endif
    jmp schedule
%ifdef CF_COMMAND_OVERLAYS
.monotonic:
    mov cx, [subseconds]
    mov [bp+F_CX], cx
%endif
.uptime:
    mov ax, [uptime_seconds]
%ifdef CF_COMMAND_OVERLAYS
    mov dx, [uptime_high]
    mov [bp+F_DX], dx
%endif
    jmp sys_return
.fault:
    cmp bx, 2*TTY_COUNT
    jae .invalid
    mov word [bp+F_IP], fault_image
    jmp vfs_empty


sys_return:
    mov [bp+F_AX], ax
    mov bx, [current]
    jmp resume

schedule:
%ifdef CF_COMMAND_OVERLAYS
    mov cx, PROC_COUNT
.next:
%endif
    add bx, 2
    cmp bx, 2*PROC_COUNT
    jb .check
    xor bx, bx
.check:
    cmp word [active+bx], PROC_RUN
%ifdef CF_COMMAND_OVERLAYS
    je resume
    loop .next
    ; Preserve each process's saved frame while waiting on the scheduler stack.
    mov sp, STACK_TOP
    push ds
    pop es                     ; The idle timer polls with kernel segments.
    in al, 0x20
    mov [cpu_irq_pending], al
    cmp word [active], PROC_SLEEP_WAIT
    jne .halt
    cmp byte [serial_divisor], 0
    je .halt
    ; An 8250 can overrun between ticks. Leave its byte for console_getchar.
    mov dx, [serial_port]
    add dx, 5
    sti
.poll:
    in al, dx
    test al, 1
    jz .poll
    cli
    mov word [active], PROC_RUN
    xor bx, bx
    jmp resume
.halt:
    sti
    hlt
    jmp schedule
%else
    jne schedule
%endif
resume:
    cmp bx, [current]
    je .same
%ifdef CF_COMMAND_OVERLAYS
    add word [switch_count], 1
    adc word [switch_count+2], 0
%else
    inc word [switch_count]
%endif
.same:
    mov [current], bx
    mov ax, [kernel_top+bx]
    mov [tss286+2], ax
    mov ax, bx
    shl ax, 2
    add ax, FIRST_LDT
    lldt ax
%ifdef CF_COMMAND_OVERLAYS
    ; An IRQ queued with interrupts disabled arrived during kernel work.
    in al, 0x20
    mov [cpu_irq_pending], al
%endif
    mov sp, [ss:SAVED_SP_OFFSET+bx]
    popa
    pop es
    pop ds
    iret

get_tty:
    tty_slot_from dx, bx
    shr dx, 1
    ret

; AL byte and DL tty, with carry set on output backpressure.
tty_putchar:
    push bx
    xor bh, bh
    mov bl, dl
    shl bx, 1
    cmp word [capture_on+bx], 0
    jne capture_byte
%ifdef CF_COMMAND_OVERLAYS
    cmp word [capture_group_base+bx], 0
    jne capture_group_byte
%endif
    pop bx
tty_direct_putchar:
%ifdef CF_COMMAND_OVERLAYS
    ; Add CR at the display boundary. A retry after a full Telnet queue
    ; resumes with the CR already recorded, so it adds only the LF.
    push bx
    xor bh, bh
    mov bl, dl
    cmp al, 10
    jne .emit
    cmp byte [tty_output_last+bx], 13
    je .emit
    mov al, 13
    call tty_raw_putchar
    mov al, 10
    jc .done
    mov byte [tty_output_last+bx], 13
.emit:
    call tty_raw_putchar
    jc .done
    mov [tty_output_last+bx], al
.done:
    pop bx
    ret

tty_output_last times TTY_COUNT db 0
tty_raw_putchar:
%endif
%ifdef NO_NIC
    call console_tty_putchar
%else
    or dl, dl
    jnz net_putchar
    call console_putchar
%endif
    clc
    ret

%ifdef CF_COMMAND_OVERLAYS
; Standard error can skip the inner pipe and join the group's output.
tty_group_stderr_putchar:
    push bx
    xor bh, bh
    mov bl, dl
    shl bx, 1
    cmp byte [capture_group_stderr+bx], 0
    jne capture_group_byte
    pop bx
    jmp short tty_direct_putchar
%endif

tty_puts:
    push ax
.next:
    lodsb
    or al, al
    jz .done
    call tty_putchar
    jnc .next
.done:
    pop ax
    ret

; Expand the build-time shell and root payload into the new shell's arena.
; DS:SI is the compiled stream and ES:DI is its destination.
unpack_shell:
.next:
    lodsb
    test al, al
    jz .done
    js .long
    cmp al, 0x40
    jae .short
    cmp al, 0x20
    jae .near
    xor ah, ah
    mov cx, ax
    rep movsb
    jmp .next
.near:
    and ax, 0x1f
    mov cx, ax
    add cx, 3
    lodsb
    inc ax
    jmp .match
.short:
    mov cl, al
    and cx, 7
    add cx, 3
    and al, 0x3f
    shr al, 3
    mov ah, al
    lodsb
    inc ax
    jmp .match
.long:
    and ax, 0x7f
    mov cx, ax
    add cx, 3
    lodsw
.match:
    push si
    mov si, di
    sub si, ax
    push ds
    push es
    pop ds
    rep movsb
    pop ds
    pop si
    jmp .next
.done:
    ret

kputs:
    lodsb
    test al, al
    jz .done
    call console_putchar
    jmp kputs
.done:
    ret

sysvec:
    dw syscall.write, syscall.read, schedule, proc_ps
    dw syscall.tty, proc_spin, proc_kill, syscall.logout
    dw syscall.uptime, syscall.fault, proc_exec, proc_wait, proc_exit
    dw proc_jobs, proc_jobctl, proc_who, proc_login, proc_dmesg, proc_ifconfig
    dw proc_netstat, proc_identity, proc_logger, proc_syslog, proc_ping, proc_arp
    dw proc_tmp_read, proc_tmp_commit, proc_capture, proc_sleep_spawn, proc_sleep_poll
    dw proc_top, proc_w, proc_activity, proc_users, proc_ticks, proc_clock
    dw proc_kernel_link, proc_kernel_read, proc_kernel_size
    dw proc_vmstat, proc_clear, proc_meminfo, proc_termsize, proc_termname, proc_swapctl
    dw proc_boot_assemble, proc_boot_size, proc_boot_read
    dw proc_src_mount, proc_src_entry, proc_src_read, proc_diskctl, proc_dns
    dw proc_tty_feed
    dw proc_last, proc_serial, proc_home_io
    dw proc_dhcp, proc_sleep_block, proc_reboot, proc_tftp_get, proc_getid
    dw proc_sync
    dw proc_root_read
    dw proc_fd_open, proc_fd_read, proc_fd_write, proc_fd_close
    dw proc_isatty, proc_ioctl
    dw proc_fd_seek, proc_fd_truncate
%ifdef CF_ROOT
    dw proc_fat_mount, proc_fat_lookup, proc_fat_sector
    dw proc_spool_directory, proc_spool_read
%endif
%ifdef CF_EXTENDED_IO
    dw proc_chdir, proc_getcwd, proc_stat, proc_fstat
%ifdef CF_COMMAND_OVERLAYS
    dw proc_shell_overlay
%else
    dw syscall.invalid
%endif
    dw proc_unlink, proc_mkdir, proc_rmdir
%endif
%ifdef CF_COMMAND_OVERLAYS
    dw proc_gettimeofday, proc_getdirentries
%endif
%ifdef CF_NATIVE_SOCKETS
    dw proc_udp_socket, proc_udp_bind, proc_udp_send, proc_udp_recv
    dw proc_tcp_connect
    dw proc_poll
    dw proc_tcp_shutdown
    dw proc_tcp_listen, proc_tcp_accept
    dw proc_inetd
%elifdef CF_COMMAND_OVERLAYS
    times SYS_POLL-SYS_GETDIRENTRIES-1 dw syscall.invalid
    dw proc_poll
    times SYS_INETD-SYS_POLL dw syscall.invalid
%endif
%ifdef CF_COMMAND_OVERLAYS
    dw proc_setclock, proc_rename, proc_execl, proc_dup, proc_dup2
    dw proc_fork, proc_waitpid, proc_pipe, proc_rtcget
%endif
%ifdef CF_NATIVE_SOCKETS
    dw proc_resolve
%elifdef CF_COMMAND_OVERLAYS
    dw syscall.invalid
%endif
%ifdef CF_COMMAND_OVERLAYS
    dw proc_fat_next
    dw proc_vga
    dw syscall.tty_break
    dw proc_fd_seek32
    dw proc_getenv
    dw proc_execv, proc_execv
    dw proc_clock
    dw proc_atinfo
    dw proc_script_frame
    dw syscall.monotonic
    dw proc_sbrk
    dw proc_tty_pause
    dw proc_hostname
    dw proc_fd_truncate32
%endif
%if ($-sysvec)/2 != SYS_LAST_CALL+1
    %error Syscall table and dispatch limit do not agree
%endif
fault_msg db 13,10,"kernel: user task faulted, restarting shell",13,10,0
%ifdef CF_COMMAND_OVERLAYS
panic_msg db 13,10,"panic: trap 0000 0000 0000 0000"
panic_fields_end db 13,10,0
%else
panic_msg db 13,10,"panic: unexpected kernel trap",13,10,0
%endif
mode_error db "Real-mode DOS required.",13,10,"$"
mem_error db "Need more conventional memory.",13,10,"$"
boot_msg db "286BSD ",BSD_RELEASE," (AT) #0",13,10
%ifdef CF_COMMAND_OVERLAYS
         db "cpu0: "
boot_cpu_name db "80286"
         db ", 16-bit protected mode",13,10
         db "bios0: model 0x"
boot_bios_model db "00"
         db ", ROM date "
boot_bios_date db "??/??/??",13,10
         db "bios0: floppy "
boot_bios_floppy db "0, serial "
boot_bios_serial db "0, parallel "
boot_bios_parallel db "0",13,10
%else
         db "cpu0: 80286 instruction set, protected mode",13,10
%endif
         db "kernel: PIT scheduler, ring 3",13,10
%ifdef CF_COMMAND_OVERLAYS
         db 0
vga_boot_msg:
%endif
         db "vt0: VGA text console"
boot_vga_suffix db 13,10,0
%ifdef CF_COMMAND_OVERLAYS
    ; Comma, space, seven decimal digits, and the VBE suffix.
    times 9+vbe_memory_suffix_end-vbe_memory_suffix-3 db 0
boot_video_rom_msg db "vgabios0: ROM 0xc0000,      "
boot_video_rom_size_end:
    db " bytes, CRC16 0x0000"
boot_video_rom_crc_end:
    db 13,10,0
%endif
serial_msg db "sio0: COM1 at 0x"
serial_msg_port db "3f8"
                db ", "
serial_msg_default db "115200"
serial_msg_suffix db " baud, 8N1",13,10,0
serial_msg_end:
no_serial_msg db "sio0: no UART for COM1",13,10,0
dos_stage_msg db "dos0: preloaded 286SRC.NSK",13,10,0
probe_msg db "isa0: ISA bus",13,10
          db "atpic0: 8259 PICs at 0x20 and 0xa0",13,10
          db "attimer0: 8254 at 0x40, IRQ 0, 100 Hz",13,10
          db "proc: "
%assign probe_shell_digit '0'+CONVENTIONAL_TTYS
%assign probe_worker_digit '0'+PROC_COUNT-TTY_COUNT
probe_shell_count db probe_shell_digit," shells and ",probe_worker_digit," worker slots",13,10,0
%if TTY_COUNT > CONVENTIONAL_TTYS
boot_tty_limit dw CONVENTIONAL_TTYS
%endif
keyboard_msg db "atkbdc0: AT keyboard controller at 0x60/0x64",13,10,0
no_keyboard_msg db "atkbdc0: no response at 0x64",13,10,0
boot_kib dw 0
%ifdef CF_COMMAND_OVERLAYS
boot_equipment db 0
npx_msg db "npx0: 80287-compatible math coprocessor (BIOS)",13,10,0
no_npx_msg db "npx0: no coprocessor (BIOS)",13,10,0
%endif
boot_extended dw 0
boot_high dw 0               ; zero for conventional arenas, or the A20 method
%ifdef CF_COMMAND_OVERLAYS
boot_reclaimed dw 0
boot_worker_heap_limit dw 0
boot_shell_var_bank db 0
boot_shell_var_count db 0
%endif
template_real dw 0
memory_boot_msg db "extended memory = "
memory_digits db "00000 KiB (BIOS, 24-bit limit)",13,10,0
memory_arenas_msg db "vm0: process arenas "
memory_low_msg db "in conventional memory",13,10,0
%ifdef CF_COMMAND_OVERLAYS
    db 0                      ; Space for the longer reclaimed message.
memory_reclaim_msg db "in reclaimed DOS memory",13,10,0
%endif
memory_high_msg db "mapped above 1 MiB",13,10,0
boot_memory_msg db "real memory  = "
boot_memory_digits db "000 KiB conventional (BIOS)",13,10,0
init_msg:
%ifndef CF_ROOT
    db "rootfs: embedded read-only system tree; RAM mounted on /tmp",13,10
%endif
         db "init: starting /bin/sh on ttyv0",13,10,0
%ifndef IP_LAST
    %define IP_LAST 15
%endif
%ifndef NE2K_BASE
    %define NE2K_BASE 0x300
%endif
%if ! (NE2K_BASE >= 0x200 && NE2K_BASE <= 0x3e0 && (NE2K_BASE & 31) = 0)
    %error NE2K_BASE must be a 32-byte aligned ISA port from 0x200 through 0x3e0
%endif
%ifdef CF_XTIDE
    %ifndef NO_NIC
        %if NE2K_BASE = 0x300
            %error The NE2000 cannot share the XTIDE I/O address 0x300
        %endif
    %endif
%endif
%ifdef NO_NIC
disabled_net_msg db "ne0: disabled for this build",13,10,0
%else
%assign ne2k_port_high '0'+(NE2K_BASE>>8)
%assign ne2k_port_middle (NE2K_BASE>>4)&15
%if ne2k_port_middle < 10
    %assign ne2k_port_middle ne2k_port_middle+'0'
%else
    %assign ne2k_port_middle ne2k_port_middle+'a'-10
%endif
net_msg db "ne0: NE2000 at 0x",ne2k_port_high,ne2k_port_middle,"0, polled ISA Ethernet"
%ifdef CF_COMMAND_OVERLAYS
    db ", ether 00:00:00:00:00:00"
net_boot_mac_end:
%endif
    db 13,10,0
no_net_msg db "ne0: no NE2000 at 0x",ne2k_port_high,ne2k_port_middle,"0",13,10,0
%endif
dos_source_name db "286SRC.NSK",0
dos_tree_name db "286TREE.NSK",0
%ifdef CF_NATIVE_SOCKETS
inetd_msg db "inetd: services wait for /etc/rc",13,10,0
%else
inetd_msg db "inetd: ftp/tcp 21, telnet/tcp 23, tftp/udp 69",13,10,0
%endif

align 8, db 0
gdt_prefix:
    dq 0
    dw 0xffff,0,0x9a00,0
    dw 0xffff,0,0x9200,0
    dw 3999,0x8000,0x920b,0
    dw 43,0,0x8100,0
%ifndef CF_NATIVE_SOCKETS
%rep PROC_COUNT
    dw PROCESS_LDT_BYTES-1,0,0x8200,0
%endrep
%rep TTY_COUNT
    dw SHELL_ARENA_BYTES-1,0,0x9200,0
%endrep
%rep PROC_COUNT-TTY_COUNT
    dw WORKER_BYTES-1,0,0x9200,0
%endrep
%endif
gdt_suffix:
    dw TEMPLATE_BYTES-1,0,0x9000,0
    dw STORE_BYTES-1,0,0x9200,0
%if STACK_SEG-8 = LIBRARY_CODE
    dw WORKER_LIBRARY_BYTES-1,0,0x7a00,0 ; present after CF verification
%endif
    dw STACK_REGION-1,0,0x9200,0
    dw 0xffff,0,0x9200+BOOT_ASM_BANK,0     ; 64 KiB assembler output
    dw 0xffff,0,0x9201+BOOT_ASM_BANK,0     ; 64 KiB lowered source
%if NETBUF_BYTES
    dw NETBUF_BYTES-1,0,0x9200,0
%else
    dq 0                       ; unused packet buffers in the AT build
%endif
%if DOS_STAGE_SEG-8 = LIBRARY_CODE
    dw WORKER_LIBRARY_BYTES-1,0,0x7a00,0
%endif
    dw 0xffff,0,0x9200,0       ; optional DOS-staged assembler input
    dw 0x1fff,0xe000,0x91ff+BOOT_ASM_BANK,0 ; labels below the output bank
    dw 0xffff,0,0x9200,0      ; optional DOS-staged source tree
    dw 0xffff,0,0x9200,0      ; continuation of the DOS source tree
%if VIDEO_OTHER-8 = LIBRARY_CODE
    dw WORKER_LIBRARY_BYTES-1,0,0x7a00,0
%endif
%ifdef NO_NIC
%assign VT_PAGE 1
%rep TTY_COUNT-1
    dw 3999,0x8000+VT_PAGE*4096,0x920b,0
%assign VT_PAGE VT_PAGE+1
%endrep
%endif
%ifdef CF_COMMAND_OVERLAYS
    dw 0xffff,0,0x920a,0        ; VGA graphics aperture at 0xa0000
%endif
%ifdef CF_AS_STORAGE
    dw 0xffff,0,0x9200,0        ; transient assembler workspace window
%endif
%ifdef CF_COMMAND_OVERLAYS
    dw VFS_CATALOG_BYTES-1,0,0x9200,0
%endif
%ifdef CF_RAM_CACHE
    dw 0xffff,0,0x9200,0
%endif
gdt_suffix_end:
%ifdef CF_NATIVE_SOCKETS
gdt equ GDT_OFFSET
gdt_end equ gdt+FIRST_LDT+16*PROC_COUNT+gdt_suffix_end-gdt_suffix
%if gdt_end != STACK_REGION
    %error Global descriptor table size does not match its stack reservation
%endif
%else
gdt equ gdt_prefix
gdt_end equ gdt_suffix_end
%endif
shell_ldt:
    dq 0
    dw USER_BYTES-1,0,0xfa00,0
    dw USER_BYTES-1,0,0xf200,0
worker_ldt:
    dq 0
    dw WORKER_BYTES-1,0,0xfa00,0
    dw WORKER_BYTES-1,0,0xf200,0
gdtr dw gdt_end-gdt-1,0,0
idtr dw (SYSCALL+1)*8-1,0,0

user_alias:
%assign SLOT 0
%rep PROC_COUNT
    dw FIRST_ALIAS + 8*SLOT
%assign SLOT SLOT+1
%endrep
kernel_top:
%assign SLOT 1
%rep PROC_COUNT
    dw SLOT*KSTACK_SIZE
%assign SLOT SLOT+1
%endrep

user_sizes:
    times TTY_COUNT dw USER_BYTES
    times PROC_COUNT-TTY_COUNT dw WORKER_BYTES

; All locations in the linked COM that can change at runtime are above
; this boundary. Keep the NIC station address beside its IPv4 address.
mac: times 6 db 0
local_ip db 10,0,2,IP_LAST
gateway_ip db 10,0,2,2
resolver_ip db 10,0,2,3
%ifdef CF_NETMASK
local_mask db 255,255,255,0
local_prefix db 24
%endif
template_end:
TEMPLATE_BYTES equ template_end-entry
%if serial_msg_end-entry > TEMPLATE_BYTES
    %error The boot serial message must be in the saved loader prefix
%endif

%ifndef CF_NATIVE_SOCKETS
%include "memory-probe.inc"
%endif
%include "memory.inc"
%include "console.inc"
%ifdef CF_COMMAND_OVERLAYS
%include "vga-graphics.inc"
%ifdef CF_VGA_CACHE
%include "vga-cache.inc"
%endif
%ifdef CF_RAM_CACHE
%include "ram-cache.inc"
%endif
%ifdef CF_READ_ONLY_CACHE
%include "cf-read-only-cache.inc"
%endif
%include "ps2-mouse.inc"
%endif
%include "ansi.inc"
%include "net.inc"
%ifdef CF_NETMASK
%include "net-mask.inc"
%endif
%include "telnet.inc"
%include "ftp.inc"
%ifdef CF_HTTP
%include "http.inc"
%endif
%include "tftp.inc"
%include "tftp-client.inc"
%ifdef CF_NATIVE_SOCKETS
%include "udp-user.inc"
%include "tcp-user.inc"
%include "tcp-listen.inc"
%include "poll.inc"
%include "inetd.inc"
%elifdef CF_COMMAND_OVERLAYS
%include "poll.inc"
%endif
%include "dns.inc"
%include "dhcp.inc"
%include "icmp.inc"
%ifdef CF_DHCP_LEASE
%include "dhcp-lease.inc"
%endif
%include "proc.inc"
%ifdef CF_COMMAND_OVERLAYS
%include "exec-replace.inc"
%include "worker-heap.inc"
%include "worker-env.inc"
%include "fork.inc"
%include "pipe.inc"
%endif
%include "accounting.inc"
%include "clock.inc"
%ifdef CF_COMMAND_OVERLAYS
%include "clock-set.inc"
%include "hostname-kernel.inc"
%endif
%include "link.inc"
%include "swap.inc"
%ifdef CF_VT_SWAP
%include "vt-swap.inc"
%endif
%include "bootstrap.inc"
%include "srcfs.inc"
%include "diskfs.inc"
%ifdef CF_COMMAND_OVERLAYS
%include "logdisk.inc"
%endif
%include "vfs.inc"
%ifdef CF_COMMAND_OVERLAYS
%include "vfs-dir.inc"
%endif
%include "ramfile.inc"
%unmacro tty_slot 1
%unmacro tty_slot_from 2
%ifdef CF_ROOT
%include "cf-root.inc"
%ifdef CF_SPLIT_SHELL
%include "cf-shell.inc"
%endif
%include "fat.inc"
%ifdef REBUILT_NET_STORE
%include "cf-net-store.inc"
%endif
%include "spool.inc"
%ifdef CF_EXTENDED_IO
%include "spool-capture.inc"
%endif
%endif
shell_payload

%ifdef REBUILT_SHELL
; The disk packer uses these offsets to read the kernel's actual layout.
%ifdef REBUILT_NET_STORE
    db "286BSD-CF-LINK2",0
    dw shell_image_bytes, shell_image_checksum
    dw shell_overlay_table-$$, shell_overlay_count+1
%else
    db "286BSD-CF-LINK1",0
    dw shell_image_bytes, shell_image_checksum
    dw shell_overlay_table-$$, shell_overlay_count
%endif
    dw swap_signature-$$, swap_signature_end-swap_signature
    dw cf_root_signature-$$, cf_root_signature_end-cf_root_signature
%endif

; These fields are first used after the switch to protected mode.
%macro kernel_devices_bss 0
net_bss
%ifdef CF_NATIVE_SOCKETS
udp_user_bss
tcp_user_bss
tcp_user_listener_bss
poll_bss
inetd_disabled resb 1
%elifdef CF_COMMAND_OVERLAYS
poll_bss
%endif
ftp_bss
%ifdef CF_HTTP
http_bss
%endif
tftp_bss
tftpc_bss
dns_bss
%ifdef CF_ROOT
cf_volume resd 1
cf_limit resw 1
cf_root_ready resb 1
%ifdef CF_COMMAND_OVERLAYS
cf_file_backed resb 1
ata_readable resb 1
ata_skip_flush resb 1
; The disk statistics request copies these three counters together.
ata_sectors_read resd 1
ata_sectors_written resd 1
ata_errors resd 1
%endif
%endif
%endmacro

bss_start:
IMAGE_BYTES equ bss_start-entry
%ifdef CF_COMMAND_OVERLAYS
absolute PSP_STATE_START
%ifdef CF_NATIVE_SOCKETS
dhcp_bss
%endif
kernel_hostname resb HOSTNAME_BYTES
cf_cache_next resw 1
cf_cache_hits resw 1
cf_cache_misses resw 1
psp_state_end:
%if psp_state_end > dos_image_report
    %error Protected-mode state overlaps the DOS image report
%endif
absolute dos_image_report_limit
icmp_bss
rtc_bss
rtc_weekday resb 1
bootstrap_bss
psp_tail_state_end:
%if psp_tail_state_end > 0x100
    %error Protected-mode state overlaps the kernel entry point
%endif
%elifndef CF_ROOT
absolute PSP_STATE_START
dhcp_bss
icmp_bss
rtc_bss
bootstrap_bss
psp_state_end:
%if psp_state_end > 0x80
    %error Protected-mode state overlaps the PSP command tail
%endif
%endif
%ifdef CF_NATIVE_SOCKETS
; Disk transfers and NIC reception have exclusive use of the scratch packet.
swap_sector equ rx_packet
absolute rx_packet+net_packet_bytes
kernel_devices_bss
srcfs_bss
logdisk_bss
execl_bss
vfs_directory_bss
spool_bss
vfs_bss
fat_bss
diskfs_bss
process_ttys resw PROC_COUNT
tty_feed_state resw PROC_COUNT
net_device_state_end:
%endif
absolute bss_start
load_base resd 1
dos_stage_segment resw 1
dos_stage_length resw 1
dos_tree_segment resw 1
dos_tree_length resw 1
dos_tree2_length resw 1
tss286 resb 44
active resw PROC_COUNT
%ifndef CF_NATIVE_SOCKETS
%ifdef CF_COMMAND_OVERLAYS
process_ttys resw PROC_COUNT
%endif
tty_feed_state resw PROC_COUNT
%else
; Login and pipe routing state is first used after reclaim_startup.
session_bss_resume:
absolute net_device_state_end
%endif
session_user resw TTY_COUNT
session_login resw TTY_COUNT
%ifdef CF_COMMAND_OVERLAYS
session_stamp_date resw TTY_COUNT
session_stamp_time resw TTY_COUNT
%endif
session_input resw TTY_COUNT
login_head resw 1
login_used resw 1
login_current resw TTY_COUNT
boot_count resw 1
%ifdef CF_COMMAND_OVERLAYS
fault_words resw 8
%endif
log_head resw 1
log_used resw 1
%ifdef CF_COMMAND_OVERLAYS
log_sequence resw 1
%endif
shared_revision resw 1
home_revision resw HOME_ACCOUNTS
%ifdef CF_ROOT
startup_seen resb 1
%endif
capture_on resw TTY_COUNT
%ifdef CF_COMMAND_OVERLAYS
capture_stderr resw TTY_COUNT
capture_spill resw TTY_COUNT
pipe_record resw TTY_COUNT
capture_group_base resw TTY_COUNT
capture_group_size resw TTY_COUNT
capture_group_stderr resw TTY_COUNT
%endif
capture_size resw TTY_COUNT
capture_lines resw TTY_COUNT
linked_ready resb TTY_COUNT
current resw 1
ticks resw 1
%ifdef CF_COMMAND_OVERLAYS
ticks_high resw 1
syscall_count resd 1
switch_count resd 1
pic_strays resd 1
%else
syscall_count resw 1
switch_count resw 1
%endif
subseconds resw 1
uptime_seconds resw 1
%ifdef CF_COMMAND_OVERLAYS
uptime_high resw 1
load_sample_seconds resb 1
load_averages resw 3
cpu_irq_pending resb 1
cpu_user_ticks resb 1
cpu_system_ticks resb 1
cpu_idle_ticks resb 1
cpu_user_percent resb 1
cpu_system_percent resb 1
cpu_idle_percent resb 1
%endif
%ifdef CF_NATIVE_SOCKETS
swap_bss
net_boot_state_end:
%if net_boot_state_end-rx_packet > reclaim_startup-start
    %error Reclaimed startup state overlaps live kernel code
%endif
absolute session_bss_resume
%endif
vga_state:
vga_pos resw 1
vga_saved resw 1
vga_escape resb 1
vga_attr resb 1
vga_param resw 1
vga_second resw 1
vga_field resb 1
VGA_STATE_BYTES equ $-vga_state
%ifdef NO_NIC
    resb (TTY_COUNT-1)*VGA_STATE_BYTES
vga_active resb 1
%endif
%ifdef CF_COMMAND_OVERLAYS
vga_graphics_bss
ps2_mouse_bss
%ifdef CF_VGA_CACHE
vga_cache_bss
%endif
%ifdef CF_RAM_CACHE
ram_cache_bss
%endif
%endif
%ifdef CF_VT_SWAP
vt_resident resb 1
vt_checksums resw TTY_COUNT-1
vt_sectors_out resw 1
vt_sectors_in resw 1
%ifdef CF_SPLIT_SHELL
vt_template_backed resw TTY_COUNT-1
vt_template_reads resw 1
vt_template_sum resw 1
vt_template_mode resb 1
vt_overlay_backed resw TTY_COUNT-1
vt_overlay_reads resw 1
vt_overlay_sum resw 1
vt_overlay_lba resw 1
vt_overlay_end resw 1
vt_overlay_checksum resw 1
vt_overlay_mode resb 1
%endif
%endif
serial_divisor resb 1
%ifdef SERIAL_BIOS_PORT
serial_port resw 1
%endif
%ifdef CF_COMMAND_OVERLAYS
boot_serial_rate resb 8          ; Divisor, up to six digits, and a NUL.
dos_image_path resb dos_image_prefix_bytes+13
boot_cpu_mhz resb 1
npx_state resb 1                 ; 0 unprobed, 1 available, -1 unavailable
npx_word resw 1
%endif
shift_state resb 1
%ifndef CF_NATIVE_SOCKETS
kernel_devices_bss
swap_sector equ rx_packet
%ifdef CF_ROOT
dhcp_bss
%endif
%endif
%ifdef CF_ROOT
%ifndef CF_COMMAND_OVERLAYS
icmp_bss
rtc_bss
%endif
%endif
%ifndef CF_NATIVE_SOCKETS
swap_bss
%endif
%ifdef CF_ROOT
%ifndef CF_COMMAND_OVERLAYS
bootstrap_bss
%endif
%endif
%ifndef CF_NATIVE_SOCKETS
srcfs_bss
%endif
%ifndef CF_NATIVE_SOCKETS
diskfs_bss
%endif
%ifdef CF_COMMAND_OVERLAYS
%ifndef CF_NATIVE_SOCKETS
logdisk_bss
%endif
%endif
%ifndef CF_NATIVE_SOCKETS
vfs_bss
%endif
%ifdef CF_COMMAND_OVERLAYS
%ifndef CF_NATIVE_SOCKETS
execl_bss
vfs_directory_bss
%endif
%endif
%ifdef CF_ROOT
disk_stage_ready resb 1
%ifndef CF_NATIVE_SOCKETS
fat_bss
spool_bss
%endif
%ifdef REBUILT_NET_STORE
net_store_ready resb 1
%endif
%endif
memory_end:
MEMORY_END equ memory_end-entry+0x100
CORE_PARAS equ ((MEMORY_END-1)/16)+1
; The nearly full store can overflow the native assembler's 16-bit arithmetic.
STORE_DATA_PARAS equ (STORE_BYTES-1)/16+1
%ifdef CF_COMMAND_OVERLAYS
STORE_PARAS equ STORE_DATA_PARAS+(VFS_CATALOG_BYTES+15)/16
%else
STORE_PARAS equ STORE_DATA_PARAS
%endif
CORE_AUX_PARAS equ (TEMPLATE_BYTES+15)/16+STORE_PARAS+(STACK_REGION+15)/16
%ifdef CF_COMMAND_OVERLAYS
TOP_CORE_KIB equ (CORE_PARAS+CORE_AUX_PARAS+(NETBUF_BYTES+15)/16+63)/64
%endif
; The stack is outside this segment. Code and BSS can fill the segment
; through byte 0xffff; the process base adds the rounded size in 24 bits.
%if MEMORY_END-1 > 0xffff
    %error DOS segment overflow
%endif
%if STORE_BYTES > 0xffff
    %error Shared store segment overflow
%endif
