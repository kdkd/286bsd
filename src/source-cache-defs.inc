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
