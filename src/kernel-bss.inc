; These fields are first used after the switch to protected mode.
%macro session_bss 0
session_user resw TTY_COUNT
session_login resw TTY_COUNT
%ifdef CF_COMMAND_OVERLAYS
session_stamp_date resw TTY_COUNT
session_stamp_time resw TTY_COUNT
%endif
session_input resw TTY_COUNT
%endmacro

%macro text_console_bss 0
vga_state:
vga_pos resw 1
vga_saved resw 1
vga_escape resb 1
vga_attr resb 1
vga_param resw 1
vga_second resw 1
vga_field resb 1
VGA_STATE_BYTES equ $-vga_state
%endmacro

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
%ifdef CF_DOS_IMAGE
cf_file_backed resb 1
%endif
%ifdef CF_RAW_INSTALL
cf_boot_offset_high resb 1
%endif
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
%ifdef CF_DOS_IMAGE
%ifndef CF_RECLAIM_ROOT_PROBE
%if psp_state_end > dos_image_report
    %error Protected-mode state overlaps the DOS image report
%endif
absolute dos_image_report_limit
%endif
%endif
icmp_bss
rtc_bss
rtc_weekday resb 1
bootstrap_bss
%ifdef CF_NATIVE_SOCKETS
nic_rx_overruns resd 1
%endif
%ifdef CF_RECLAIM_ROOT_PROBE
text_console_bss
vga_graphics resb 1
serial_divisor resb 1
%endif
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
%ifndef CF_ROOT
dos_stage_segment resw 1
dos_stage_length resw 1
dos_tree_segment resw 1
dos_tree_length resw 1
dos_tree2_length resw 1
%endif
%ifndef CF_NATIVE_SOCKETS
tss286 resb TSS_BYTES
%endif
%ifndef CF_RECLAIM_ROOT_PROBE
active resw PROC_COUNT
%endif
%ifndef CF_NATIVE_SOCKETS
%ifdef CF_COMMAND_OVERLAYS
process_ttys resw PROC_COUNT
%endif
tty_feed_state resw PROC_COUNT
%else
; Keep the session arrays in BSS so the boot image needs less padding.
%ifndef CF_RECLAIM_ROOT_PROBE
session_bss
%endif

; Login and pipe routing state is first used after reclaim_startup.
session_bss_resume:
absolute net_device_state_end
%endif
%ifndef CF_NATIVE_SOCKETS
session_bss
%endif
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
%ifdef PS2_IN_STARTUP
ps2_mouse_bss
%endif
net_boot_state_end:
%if net_boot_state_end-rx_packet > reclaim_startup-start
    %error Reclaimed startup state overlaps live kernel code
%endif
absolute session_bss_resume
%endif
%ifndef CF_RECLAIM_ROOT_PROBE
text_console_bss
%endif
%ifdef NO_NIC
    resb (TTY_COUNT-1)*VGA_STATE_BYTES
vga_active resb 1
%endif
%ifdef CF_CONSOLE_BELL
console_bell_ticks resb 1
%endif
%ifdef CF_COMMAND_OVERLAYS
%ifndef CF_RECLAIM_ROOT_PROBE
vga_graphics resb 1
vga_session_bss
%endif
%ifndef PS2_IN_STARTUP
ps2_mouse_bss
%endif
%ifdef CF_VGA_CACHE
vga_cache_bss
%endif
%ifdef CF_MEMORY_CACHE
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
%ifndef CF_RECLAIM_ROOT_PROBE
serial_divisor resb 1
%endif
%ifdef SERIAL_BIOS_PORT
serial_port resw 1
%endif
%ifdef CF_COMMAND_OVERLAYS
boot_serial_rate resb 1
%ifdef CF_DOS_IMAGE
dos_image_selected resb 1
%endif
boot_cpu_mhz resb 1
%ifndef CF_RECLAIM_ROOT_PROBE
npx_state resb 1                 ; 0 unprobed, 1 available, -1 unavailable
npx_word resw 1
%endif
%endif
%ifndef CF_RECLAIM_ROOT_PROBE
shift_state resb 1
%endif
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
%ifdef FLOPPY_STORE
disk_stage_ready resb 1
fd_dma_buffer resb 512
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
%ifdef CF_OVERLAY_CACHE
overlay_cache_ready resb 1
%endif
%ifdef CF_COMMAND_OVERLAYS
tty_interrupt_tree resb 1
%ifndef CF_RECLAIM_ROOT_PROBE
session_input_high resw TTY_COUNT
w_idle_seconds resd 1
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

%ifdef CF_RECLAIM_ROOT_PROBE
%ifdef CF_DOS_FILE_ONLY
; These fields become live after the boot-only ATA identify report.
absolute ata_boot_log
%else
; These fields become live after the boot volume probe returns.
absolute dos_image_report_limit
%endif
root_probe_state:
active resw PROC_COUNT
session_bss
session_input_high resw TTY_COUNT
w_idle_seconds resd 1
vga_session_bss
npx_state resb 1
npx_word resw 1
shift_state resb 1
root_probe_state_end:
%ifdef CF_DOS_FILE_ONLY
%if root_probe_state_end > ata_boot_log_end
    %error Process accounting overlaps live ATA code
%endif
%else
%if root_probe_state_end > cf_root_boot_end
    %error Process accounting overlaps live CF kernel code
%endif
%endif
%endif
