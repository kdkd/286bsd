%ifdef CF_SRC_CACHE
    %ifndef CF_NATIVE_SOCKETS
        %error The source sector cache requires the split CF server
    %endif
    %ifdef CF_READ_ONLY_CACHE
        %error Use only one read-only CF cache
    %endif
    %assign SRC_CACHE_SEG ROOT_CATALOG_SEG+8
    %assign SRC_CACHE_BANK EXEC_HEAP_STAGE_BANK+1
    %assign SRC_CACHE_MIN ((SRC_CACHE_BANK+1-0x10)*64)
    %assign SRC_INDEX_CACHED 0x80
%endif

%ifdef CF_OVERLAY_CACHE
    ; Only non-CF kernels use this descriptor to read DOS-staged sources.
    %assign OVERLAY_CACHE_SEG DOS_TREE2_SEG
    %assign OVERLAY_CACHE_BANK EXEC_HEAP_STAGE_BANK+1
    ; The compiler, filter, admin and language overlays fill the first bank.
    ; The second bank uses the limits of the remaining CF extents.
    %assign OVERLAY_CACHE_EDITOR 128
    %assign OVERLAY_CACHE_ASSEMBLER (OVERLAY_CACHE_EDITOR+32)
    %assign OVERLAY_CACHE_LIBRARY (OVERLAY_CACHE_ASSEMBLER+32)
    %assign OVERLAY_CACHE_BUILD (OVERLAY_CACHE_LIBRARY+(CF_CC_LIBRARY_BYTES+511)/512)
    %assign OVERLAY_CACHE_PAGER (OVERLAY_CACHE_BUILD+CF_SHELL_BUILD_END-CF_SHELL_BUILD_LBA)
    %assign OVERLAY_CACHE_FILES (OVERLAY_CACHE_PAGER+CF_SHELL_FILES_LBA-CF_SHELL_PAGER_LBA)
    %assign OVERLAY_CACHE_AS_STORAGE (OVERLAY_CACHE_FILES+CF_SHELL_LANGUAGE_LBA-CF_SHELL_FILES_LBA)
    %assign OVERLAY_CACHE_END OVERLAY_CACHE_AS_STORAGE
    %ifdef CF_AS_STORAGE
        %assign OVERLAY_CACHE_END (OVERLAY_CACHE_AS_STORAGE+CF_SHELL_FILTER_LBA-CF_AS_STORAGE_LBA)
    %endif
    %if OVERLAY_CACHE_END <= 256
        %define CF_PACKED_OVERLAY_CACHE 1
        %assign OVERLAY_CACHE_BANKS 2
    %else
        %assign OVERLAY_CACHE_BANKS 3
    %endif
    %assign OVERLAY_CACHE_KIB (OVERLAY_CACHE_BANKS*64)
    %ifdef CF_SRC_CACHE
        %assign OVERLAY_CACHE_BANK SRC_CACHE_BANK+1
    %endif
    %assign OVERLAY_CACHE_MIN ((OVERLAY_CACHE_BANK+OVERLAY_CACHE_BANKS-0x10)*64)
    %if OVERLAY_CACHE_BANK+OVERLAY_CACHE_BANKS > 0x100
        %error Shell overlay cache exceeds the 286 address space
    %endif
%endif

%macro src_cache_boot 0
%ifdef CF_SRC_CACHE
    cmp word [boot_high], 0
    je %%resume
    cmp word [boot_extended], SRC_CACHE_MIN
    jb %%resume
    inc byte [src_index_available]
%%resume:
    jmp short reclaim_startup
    ; Keep this disk-read helper above the network state that replaces startup.
    times 0x84e-($-start) db 0x90
src_index_load:
    pusha
    push es
    push word SRC_CACHE_SEG
    pop es
    xor di, di
    mov al, 0x20
    call ata_transfer
    pop es
    popa
    ret
%endif
%endmacro

%macro src_cache_descriptor 0
%ifdef CF_SRC_CACHE
    dw 0xffff,0,0x9200+SRC_CACHE_BANK,0
%endif
%endmacro

%macro src_cache_check_overlap 0
%ifdef CF_SRC_CACHE
    %if net_boot_state_end-rx_packet > src_index_load-start
        %error Reclaimed startup state overlaps the source index loader
    %endif
%endif
%endmacro
