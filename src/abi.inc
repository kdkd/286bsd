%define BSD_RELEASE "5.40"
%define BSD_MACHINE "i286"
%define BSD_SYSNAME "286BSD"
%define BSD_VERSION_SUFFIX " #0: AT GENERIC"
%define BSD_DEFAULT_HOSTNAME "at286"
%define CF_SPOOL_LBA 4096
%define CF_SPOOL_SOURCE_SECTORS 14848
%define CF_SPOOL_SPLIT_SECTORS 16384

%define SYS_WRITE  0
%define SYS_READ   1
%define SYS_YIELD  2
%define SYS_PS     3
%define PS_USER_VIEW 1
%define SYS_TTY    4
%define SYS_SPIN   5
%define SYS_KILL   6
%define SYS_LOGOUT 7
%define SYS_UPTIME 8
%define SYS_FAULT  9
%define SYS_EXEC  10
%define SYS_WAIT  11
%define SYS_EXIT  12

%define SYSCALL    0x80
%ifdef CF_ROOT
    %define WORKER_BANKS SWAP_FRAMES
    %ifdef CF_SPLIT_SHELL
        %define CF_COMMAND_OVERLAYS 1
        %define CF_EXTENDED_IO 1
        %define USER_BYTES 65520
        %define CF_AS_STORAGE 1
        %ifndef NO_NIC
            %define CF_NATIVE_SOCKETS 1
        %endif
    %elifdef NO_NIC
        %assign USER_BYTES 63*1024+512
        %define CF_EXTENDED_IO 1
    %else
        %assign USER_BYTES 59*1024+256
    %endif
    %include "cf-boot-defs.inc"
    %define CF_SHELL_NET_EDIT_LBA 256
    %define CF_NET_CATALOG_LBA 576
    %define CF_NET_RUNTIME_LBA 592
    %define CF_SHELL_EXTRA_LBA 608
    %define CF_SHELL_FILTER_LBA 1407
    %define CF_SHELL_PAGER_LBA 1439
    %define CF_SHELL_FILES_LBA 1456
    %define CF_SHELL_BUILD_LBA 3824
    %define CF_SHELL_BUILD_END 3840
    %define CF_SHELL_LANGUAGE_LBA 1478
    %define CF_SHELL_CC_LIBRARY_LBA 766
    %define CF_CC_SYMBOL_BYTES (1024+24)
    %assign CF_CC_LIBRARY_ADDR (34*1024+CF_CC_SYMBOL_BYTES)
    %define CF_CC_LIBRARY_OVERLAY 6
    %define CF_BUILD_OVERLAY 7
    %define CF_PAGER_OVERLAY 8
    %define CF_FILES_OVERLAY 9
    %define CF_CC_LIBRARY_BYTES 1024
    %ifdef CF_AS_STORAGE
        %define CF_AS_STORAGE_ADDR 59770
        %define CF_AS_STORAGE_BYTES 1300
        %define CF_AS_STORAGE_OVERLAY 10
        %define ASM_RELAX_PLAN 1
    %endif
    %define CF_SHELL_LBA 640
    %define CF_SHELL_END 768
    %define CF_LOG_LBA_A 837
    %define CF_LOG_LBA_B 877
    %define CF_MOVE_LBA 880
    %define CF_ROOT_LBA 896
    %define CF_ROOT_BANK_SECTORS 128
    %define CF_ROOT_SOURCE_LBA 1008
    %define CF_SHELL_AS_LBA 1508
    %define CF_SHELL_AS_END 1536
    %define CF_VOLUME_SECTORS 4096
    %define CF_SPOOL_MIN_SECTORS 5120
    %define CF_SPOOL_SECTORS 11520
    %define CF_SPOOL_LEGACY_SOURCE_SECTORS 13312
    %define CF_SPOOL_WIDE_SECTORS 18688
    %define CF_SPOOL_MAX_SECTORS 24064
%else
    %assign USER_BYTES 63*1024
    %define WORKER_BANKS (PROC_COUNT-TTY_COUNT)
%endif
%ifndef CF_ROOT
    %define SHELL_FULL 1
%elifdef CF_EXTENDED_IO
    %define SHELL_FULL 1
%endif
%ifdef CF_NATIVE_SOCKETS
    %define BOOT_ASM_BANK 0x19
%else
    %define BOOT_ASM_BANK 0x18
%endif
%define BOOT_ASM_RAM_KIB ((BOOT_ASM_BANK+2-0x10)*64)
%ifdef CF_COMMAND_OVERLAYS
    %define SCRIPT_XTRACE 1
    %define SCRIPT_ERREXIT 2
    %define SCRIPT_NOUNSET 4
    %define SCRIPT_NOGLOB 8
    %define SCRIPT_PIPEFAIL 16
    %define SHELL_VAR_BYTES 1280
    %define SHELL_VAR_SELECTOR 0x1f
    %define SHELL_VAR_BANK (WORKER_HEAP_BANK+4)
    %define SHELL_VAR_BANK_BYTES 16384
    %define SHELL_VAR_EXT_BYTES 4096
    %define SHELL_EXPORT_BYTES 352
    %define WORKER_ENV_BYTES 512
    %define WORKER_BYTES 7680
    %define WORKER_HEAP_BYTES (31*1024)
    %define WORKER_HEAP_BANK (BOOT_ASM_BANK+2)
    %define WORKER_EXT 4096
    %assign WORKER_ALLOC_END WORKER_EXT-2
    %define WORKER_GETCHAR 227
    %define STDIO_EOF 1
    %define STDIO_ERROR 2
    %define STDIO_PUSHED 4
    %define WORKER_LIBRARY_SELECTOR 0x13b
    %define WORKER_LIBRARY_BYTES 3072
    %define WORKER_STRDUP_ENTRY 72
    %define WORKER_STRNDUP_ENTRY 75
    %define WORKER_FSEEK32_ENTRY 78
    %define WORKER_FTELL32_ENTRY 81
    %define CC_DECIMAL_TARGET 0xffe9
    %define FMT_LEFT       0x01
    %define FMT_PLUS       0x02
    %define FMT_SPACE      0x04
    %define FMT_ALT        0x08
    %define FMT_ZERO       0x10
    %define FMT_WIDTH_ARG  0x20
    %define FMT_PREC_ARG   0x40
    %define FMT_LONG       0x80
%elifdef CF_EXTENDED_IO
    %define WORKER_BYTES 6144
    %define WORKER_EXT 3072
%else
    %define WORKER_BYTES 4096
    %define WORKER_EXT 3072
%endif
%ifdef CF_COMMAND_OVERLAYS
    %define CC_ARRAY_MAX 768
    %define CC_LOCAL_COUNT 16
%else
    %define CC_ARRAY_MAX 512
    %define CC_LOCAL_COUNT 8
%endif
%assign CC_FRAME_BYTES 2*CC_LOCAL_COUNT
%define W(x) (x-worker_image)
%define WX(x) (WORKER_EXT+x-worker_extensions)
%define SYS_JOBS    13
%define SYS_JOBCTL  14
%define SYS_WHO     15
%define SYS_LOGIN   16
%define SYS_DMESG   17
%define SYS_IFCONFIG 18
%define IFCONFIG_MASK 5
%define IFCONFIG_ROUTE 6
%define IFCONFIG_LIST 7
%define SYS_NETSTAT 19
%define NETSTAT_COUNTERS 7

%define TTY_COUNT 4
%assign CONVENTIONAL_TTYS TTY_COUNT
%ifdef CF_NATIVE_SOCKETS
    %assign TTY_COUNT 8
    %assign PROC_COUNT TTY_COUNT+2*CONVENTIONAL_TTYS
%else
    %assign PROC_COUNT 3*TTY_COUNT
%endif
%ifdef CF_COMMAND_OVERLAYS
    %assign SHELL_VAR_BANK_KIB TTY_COUNT*SHELL_VAR_BANK_BYTES/1024
    %assign SHELL_VAR_RAM_KIB (SHELL_VAR_BANK-0x10)*64+SHELL_VAR_BANK_KIB
%endif
%ifdef CF_VT_SWAP
    %define SHELL_BANKS 2
    %define CF_VT_SWAP_LBA 256
    %assign CF_VT_SWAP_SECTORS (USER_BYTES-1)/512+1
    %assign SHELL_ARENA_BYTES CF_VT_SWAP_SECTORS*512
    %assign SHELL_ARENA_PARAGRAPHS CF_VT_SWAP_SECTORS*32
%else
    %assign SHELL_BANKS TTY_COUNT
    %assign SHELL_ARENA_BYTES USER_BYTES
    %assign SHELL_ARENA_PARAGRAPHS USER_BYTES/16
%endif
%define PROC_RUN 1
%define PROC_STOP 2
%define PROC_DONE 3
%define PROC_SLEEP_WAIT 5
%define PROC_SLEEP_SWAPPED 6
%define PROC_VT_PARKED 7

%define JOB_TERM 0
%define JOB_STOP 1
%define JOB_CONT 2
%define JOB_INT  3
%define JOB_KILL 4
%define JOB_CHECK 5
%define WAIT_BACKGROUND 1
%define SYS_IDENTITY 20
%define SYS_LOGGER   21
%define SYS_SYSLOG   22
%define SYSLOG_FOLLOW_START 3
%define SYSLOG_FOLLOW_NEXT  4
%define SYS_PING     23
%define PING_OP_TRACE 5
%define SYS_ARP      24

%define SYS_TMP_READ 25
%define SYS_TMP_COMMIT 26

%define FS_DIR 1
%define FS_TEXT 2
%define FS_COMMAND 3
%define FS_DEVICE 4
%define FS_SYSLOG 5
%define FS_BINARY 6

%define FILE_NAME 64
%assign FILE_KIND FILE_NAME
%assign FILE_NEW FILE_KIND+1
%assign FILE_LENGTH FILE_KIND+2
%assign FILE_DATA FILE_LENGTH+2
%define FILE_CAPACITY 511
%assign FILE_SIZE FILE_DATA+FILE_CAPACITY+1
%define FILE_COUNT 8

%define SHARED_COUNT 12
%assign SHARED_SIZE SHARED_COUNT*FILE_SIZE
%assign HOME_SIZE FILE_COUNT*FILE_SIZE
%define HOME_ACCOUNTS 4
%assign LOG_OFFSET SHARED_SIZE+HOME_ACCOUNTS*HOME_SIZE
%define LOG_COUNT 8
%define LOG_RECORD_BYTES 80
%define LOG_MESSAGE_BYTES 72
%assign LOG_BYTES LOG_COUNT*LOG_RECORD_BYTES
%assign FTP_STORE_OFFSET LOG_OFFSET+LOG_BYTES
%define FTP_TMP_PREFIX_BYTES 5
%ifdef NO_NIC
    %assign CLOCK_STORE_OFFSET FTP_STORE_OFFSET
%else
    ; Each /tmp listing entry omits the prefix and NUL, then adds CRLF.
    %assign FTP_STORE_BYTES SHARED_COUNT*(FILE_NAME-1-FTP_TMP_PREFIX_BYTES+2)
    %assign CLOCK_STORE_OFFSET FTP_STORE_OFFSET+FTP_STORE_BYTES
%endif
%define CLOCK_MODULE_BYTES 96
%ifdef CF_NATIVE_SOCKETS
%assign VFS_RAM_OFFSET CLOCK_STORE_OFFSET
%else
%assign VFS_RAM_OFFSET CLOCK_STORE_OFFSET+TTY_COUNT*CLOCK_MODULE_BYTES
%endif
%define VFS_RAM_FDS 4
%ifdef CF_COMMAND_OVERLAYS
    %define VFS_FDS 7
    %assign VFS_STORAGE_FDS VFS_FDS+3
    %define VFS_STD_CLOSED 0xffff
    %define VFS_FD_AUTO -1
    %define WORKER_INPUT_STREAM -2
%else
    %define VFS_FDS VFS_RAM_FDS
    %assign VFS_STORAGE_FDS VFS_FDS
%endif
%assign VFS_OBJECTS (PROC_COUNT-TTY_COUNT)*VFS_RAM_FDS
%define TFTP_BLOCK 512
%ifdef CF_NATIVE_SOCKETS
    %define UDP_PEER_BYTES 6
    %assign UDP_DATA_MAX TFTP_BLOCK+4
    %assign VFS_RAM_BYTES UDP_PEER_BYTES+UDP_DATA_MAX
%else
    %assign VFS_RAM_BYTES FILE_CAPACITY+1
%endif
%assign VFS_ROOT_OFFSET VFS_RAM_OFFSET+VFS_OBJECTS*VFS_RAM_BYTES

%macro vfs_ram_address 1
    sub %1, RAM_OBJECTS
%ifdef CF_NATIVE_SOCKETS
    shr %1, 3
    imul %1, %1, VFS_RAM_BYTES
%else
    shl %1, 6
%endif
    add %1, VFS_RAM_OFFSET
%endmacro
%ifdef CF_NATIVE_SOCKETS
    %define VFS_CATALOG_OFFSET 0
    %define VFS_WORKER_IMAGE VFS_ROOT_OFFSET
%else
    %define VFS_CATALOG_OFFSET (VFS_ROOT_OFFSET+VFS_ROOT_BYTES)
    %define VFS_WORKER_IMAGE (VFS_CATALOG_OFFSET+VFS_CATALOG_BYTES)
%endif
%define VFS_WORKER_EXT (VFS_WORKER_IMAGE+worker_image_bytes)
%define VFS_CLOCK_IMAGE (VFS_WORKER_EXT+worker_extensions_bytes)
%define VFS_LIB_ARCHIVE (VFS_CLOCK_IMAGE+root_clock_source_bytes)
%define SRC_CACHE_STORE (VFS_LIB_ARCHIVE+lib_archive_bytes)
%ifdef CF_ROOT
    %define FAT_CACHE_STORE (SRC_CACHE_STORE+512)
    %ifdef CF_EXTENDED_IO
        %define EXEC_CACHE_BYTES ((EXEC_IMAGE_MAX+511)&-512)
        %define SPOOL_STORE (SRC_CACHE_STORE+EXEC_CACHE_BYTES)
        %ifdef CF_COMMAND_OVERLAYS
            %define CF_DATA_CACHE (SRC_CACHE_STORE+1024)
            %define CF_DATA_CACHE_SLOTS 4
        %endif
    %else
        %define SPOOL_STORE (FAT_CACHE_STORE+512)
    %endif
    %define STORE_BYTES ((SPOOL_STORE+SPOOL_WIDE_GROUPS*512+1) & ~1)
%else
    %define STORE_BYTES ((SRC_CACHE_STORE+512+1) & ~1)
%endif
%define VFS_RAM 1
%define VFS_ROM 2
%define VFS_DISK 3
%define VFS_NULL 4
%define VFS_ZERO_RECORD 1
%define VFS_ASSET 5
%define VFS_SOURCE 6
%define VFS_FAT 7
%define VFS_SPOOL 8
%define VFS_DIRECTORY 9
%define VFS_UDP 10
%define VFS_TCP 11
%define VFS_TCP_LISTENER 12
%define VFS_PIPE 13
%define VFS_TTY 14
%define VFS_DISK_EXTRA 15
%define VFS_DISK_THIRD 16
%define VFS_DIR_SPOOL 1
%define VFS_DIR_FAT 2
%define VFS_DIR_FIXED 3
%define VFS_DIR_RAM 4
%define VFS_DIR_SOURCE 5
%define VFS_META 8
%ifdef CF_COMMAND_OVERLAYS
    %define ROOT_META_BYTES 6
    %define ROOT_BACKEND_SHIFT 14
    %define ROOT_NAME_MASK 0x3fff
%else
    %define ROOT_META_BYTES 8
%endif
%ifdef CF_ROOT
    %define VFS_FD_BYTES 12
    %define VFS_SIZE_HIGH 8
    %define VFS_POS_HIGH 10
%else
    %assign VFS_FD_BYTES VFS_META
%endif
%define VFS_SIZE 4
%define VFS_POS 6
%define VFS_MODE 1
%define VFS_MODE_PIPE 0x80
%define VFS_MODE_STDERR 0x40
%define O_ACCMODE 3
%define O_WRONLY 1
%define O_RDWR 2
%define O_APPEND 0x0008
%define O_CREAT 0x0200
%define O_TRUNC 0x0400
%define O_EXCL 0x0800
%define O_RDONLY 0
%define RAM_FILE 0
%define RAM_SIZE 2
%define RAM_REFS 4
%define RAM_OBJECT_BYTES 8
%define SYS_CAPTURE 27
%define CAPTURE_STDERR_FLAG 0x100
%define CAPTURE_SPILL_FLAG 0x200
%define CAPTURE_BYTE_FLAG 0x400
%define CAPTURE_PIPE_DROP 3
%define CAPTURE_PIPE_NEXT 4
%define CAPTURE_GROUP_BEGIN 5
%define CAPTURE_GROUP_END 6
%define GROUP_PIPE_ACTIVE 1
%define GROUP_SUBSTITUTION_ACTIVE 2
%define GROUP_SUBSTITUTION_STDERR 4
%define REDIRECT_APPEND 1
%define REDIRECT_STDERR 2
%define REDIRECT_QUIET 4
%define REDIRECT_ERROR_FD 8
%define REDIRECT_FD_SHIFT 4
%define REDIRECT_FD_MASK 0xf0
%define GROUP_QUIET 4
%define GROUP_STDOUT_FD 8
%define GROUP_STDERR_FD 16
%define GROUP_MERGE_STDERR 32
%define WORKER_PIPE_BYTES 1024
%ifdef CF_COMMAND_OVERLAYS
    %define PIPE_CAPACITY 512
%else
    %define PIPE_CAPACITY WORKER_PIPE_BYTES
%endif
%ifdef CF_COMMAND_OVERLAYS
    ; The environment is followed by the native stream indicators and bytes.
    %assign WORKER_STDIO_FLAGS WORKER_EXT+512+FILE_CAPACITY+1+WORKER_PIPE_BYTES+WORKER_ENV_BYTES
    %assign WORKER_STDIO_PUSHBACK WORKER_STDIO_FLAGS+VFS_STORAGE_FDS
%endif
%define FS_EXECUTABLE 7
%define EXEC_MAGIC 0x286c
%define EXEC_HEADER 8
%define EXEC_LEGACY_TAG (EXEC_TAG ^ EXEC_ABI ^ 3)
%define EXEC_PREVIOUS_TAG (EXEC_TAG ^ EXEC_ABI ^ 4)
%define EXEC_ARG_BYTES 160
%define EXEC_ARG_COUNT 8
%define EXEC_PATH_BYTES 96
%define SHELL_DEFAULT_PATH "/bin:/sbin:/usr/bin:/usr/sbin:"
%define HOME_PATH_BYTES 15
%define EXEC_LEGACY_TEXT_BYTES 768
%define EXEC_PREVIOUS_TEXT_BYTES 1008
%define EXEC_CF_V5_TEXT_BYTES 2560
%define EXEC_CF_V5_EXT 3072
%define EXEC_CF_V6_TEXT_BYTES 3072
%define EXEC_CF_V6_EXT 3584
%ifdef CF_COMMAND_OVERLAYS
    %define EXEC_ABI 9
    ; Allow a full 4 KiB staged executable with a 512-byte data sector.
    %define EXEC_TEXT_BYTES 3576
    %assign CC_TEXT_BYTES 3328
    %define EXEC_HEAP_ORIGIN (WORKER_BYTES+16)
    %define EXEC_HEAP_TAG (EXEC_TAG ^ 0x8000)
    %define EXEC_HEAP_IMAGE_MAX (23*1024)
    %if EXEC_HEAP_ORIGIN+EXEC_HEAP_IMAGE_MAX-EXEC_HEADER > WORKER_HEAP_BYTES
        %error Extended native executable exceeds its worker arena
    %endif
%elifdef CF_EXTENDED_IO
    %define EXEC_ABI 5
    %define EXEC_TEXT_BYTES 2048
    %assign CC_TEXT_BYTES EXEC_TEXT_BYTES
%else
    %define EXEC_ABI 4
    %assign EXEC_TEXT_BYTES EXEC_PREVIOUS_TEXT_BYTES
    %assign CC_TEXT_BYTES EXEC_LEGACY_TEXT_BYTES
%endif
%assign EXEC_IMAGE_MAX EXEC_HEADER+EXEC_TEXT_BYTES+FILE_CAPACITY+1
%assign EXEC_INLINE_MAX EXEC_HEADER+EXEC_PREVIOUS_TEXT_BYTES+FILE_CAPACITY+1
%ifdef CF_COMMAND_OVERLAYS
    %define EXEC_LAUNCH_ARGC 4
    %define EXEC_LAUNCH_FLAGS 5
    %define EXEC_LAUNCH_BACKGROUND 1
    %define EXEC_LAUNCH_QUIET 2
    %define EXEC_LAUNCH_PATH 4
    %define EXEC_LAUNCH_INPUT 6
    %define EXEC_LAUNCH_ERROR_FD 8
    %define EXEC_LAUNCH_HEADER 10
    %define EXEC_INPUT_PIPE 0xffff
%else
    %define EXEC_LAUNCH_HEADER 4
%endif
%assign EXEC_LAUNCH_BYTES EXEC_LAUNCH_HEADER+EXEC_ARG_BYTES
%define TTY_FEED_BYTES 16
%define SYS_SLEEP_SPAWN 28
%define SYS_SLEEP_POLL  29
%define SLEEP_MAX_SECONDS 300
%define SLEEP_MAX_TICKS (SLEEP_MAX_SECONDS*100+1)

%define SYS_TOP         30
%define TOP_HIDE_IDLE 1
%define WHO_HEADER 1
%define WHO_CURRENT 2
%define SYS_W           31
%define SYS_ACTIVITY    32
%define SYS_USERS       33
%define SYS_TICKS       34
%define SYS_CLOCK       35
%define RTC_BUSY -2
%define COMMAND_CHARS   23

%define SYS_KERNEL_LINK 36
%define SYS_KERNEL_READ 37
%define SYS_KERNEL_SIZE 38
%define FS_KERNEL       8
%define CLOCK_MODULE_OFFSET 3
%define KERNEL_COPY_LIMIT 128
%define SYS_VMSTAT      39
%define VMSTAT_DISK_SAMPLE 3
%define VMSTAT_DISK_BYTES 16
%define SYS_CLEAR       40

%define SYS_MEMINFO 41
%define SYS_TERMSIZE 42
%define SYS_TERMNAME 43
%define KEY_LEFT    0x80
%define KEY_RIGHT   0x81
%define KEY_UP      0x82
%define KEY_DOWN    0x83
%define KEY_HOME    0x84
%define KEY_END     0x85
%define KEY_DELETE  0x86
%define KEY_PAGE_UP 0x87
%define KEY_PAGE_DOWN 0x88
%define TERM_NAME_MAX 24
%define SYS_SWAPCTL 44
%define PROC_SWAPPED 4
%define SWAP_FRAMES 4
%assign SWAP_SECTORS WORKER_BYTES/512
%define SWAP_MARKER_SECTORS 8

%define SYS_BOOT_ASSEMBLE 45
%define SYS_BOOT_SIZE     46
%define SYS_BOOT_READ     47
%define FS_BOOTSTRAP      9

%define SYS_SRC_MOUNT 48
%define SYS_SRC_ENTRY 49
%define SYS_SRC_READ  50
%define FS_SOURCE     10
%define SRC_RECORD    64
%define SRC_LOOKUP     0xffff
%define SRC_INDEX_COUNT 0xfffe
%define SRC_ROOT_HANDLE 0x8000  ; SYS_SRC_READ handle for a root catalog record
%define SRC_SORTED      1
%define SRC_EXTENDED    2
%define SRC_TAIL        4
%define SRC_PACKED      8
%define SRC_AFTER_ROOT 16
%define SRC_SHELL_FREE 32
%define SRC_BOOT_FREE  64
%define SRC_RECORD_HANDLE 0x8000 ; Native descriptor location for a packed source record
%define SRC_OFFSET     59
%define SRC_LENGTH    60
%define SRC_SECTOR    62
%define DOS_TREE_BANK_SECTORS 127
%assign DOS_TREE_BANK_BYTES DOS_TREE_BANK_SECTORS*512
%define SYS_DISKCTL 51
%define DISKCTL_SPOOL_COUNTS 7
%define DISKCTL_FAT_GEOMETRY 8
%define DISKCTL_FAT_FREE 9
%define DISKCTL_ROOT_BLOCKS 10
%define DISKCTL_ATA_STATS 11
%define DISKCTL_VGA_ON 12
%define DISKCTL_VGA_OFF 13
%define DISKCTL_RAM_ON 14
%define DISKCTL_RAM_OFF 15
%define SYS_DNS 52
%define DNS_NAME_BYTES 64
%define DNS_WIRE_NAME_MAX 255
%define FTP_LINE 120
%define DNS_PORT 53000
%assign DNS_WIRE (DNS_PORT >> 8) | ((DNS_PORT & 255) << 8)
%define SYS_TTY_FEED 53
%define SYS_LAST 54
%define SYS_SERIAL 55
%define SYS_HOME_IO 56
%define SYS_DHCP 57
%define SYS_SLEEP_BLOCK 58
%define SYS_REBOOT 59
%define SYS_TFTP_GET 60
%define TFTPC_META 6
%define SYS_GETID 61
%define SYS_SYNC 62
%define SYS_ROOT_READ 63
%define SYS_FD_OPEN 64
%define SYS_FD_READ 65
%define SYS_FD_WRITE 66
%define SYS_FD_CLOSE 67
%define SYS_ISATTY 68
%define SYS_IOCTL 69
%define SYS_LSEEK 70
%define SYS_FTRUNCATE 71
%define SYS_FAT_MOUNT 72
%define SYS_FAT_LOOKUP 73
%define SYS_FAT_SECTOR 74
%define SYS_SPOOL_DIRECTORY 75
%define SYS_SPOOL_READ 76
%define SYS_CHDIR 77
%define SYS_GETCWD 78
%define SYS_STAT 79
%define SYS_FSTAT 80
%define SYS_SHELL_OVERLAY 81
%define SYS_UNLINK 82
%define SYS_MKDIR 83
%define SYS_RMDIR 84
%define SYS_GETTIMEOFDAY 85
%define SYS_GETDIRENTRIES 86
%define SYS_SOCKET 87
%define SYS_BIND 88
%define SYS_SENDTO 89
%define SYS_RECVFROM 90
%define SYS_CONNECT 91
%define SYS_POLL 92
%define SYS_SHUTDOWN 93
%define SYS_LISTEN 94
%define SYS_ACCEPT 95
%define SYS_INETD 96
%define SYS_SETCLOCK 97
%define SYS_RENAME 98
%define SYS_EXECL 99
%define SYS_DUP 100
%define SYS_DUP2 101
%define SYS_FORK 102
%define SYS_WAITPID 103
%define SYS_PIPE 104
%define SYS_RTCGET 105
%define SYS_RESOLVE 106
%define SYS_FAT_NEXT 107
%define SYS_VGA 108
%define SYS_TTY_BREAK 109
%define SYS_LSEEK32   110
%define SYS_GETENV    111
%define SYS_EXECV     112
%define SYS_EXECVP    113
%define SYS_DATEINFO  114
%define SYS_ATINFO    115
%define ATINFO_MEMORY 0xfffd
%define ATINFO_MEMORY_BYTES 12
%define SYS_SCRIPT_FRAME 116
%define SYS_MONOTONIC 117
%define SYS_SBRK 118
%define SYS_TTY_PAUSE 119
%define SYS_HOSTNAME 120
%define SYS_FTRUNCATE32 121
%define HOSTNAME_BYTES 32
%define SCRIPT_FRAME_SAVE 0
%define SCRIPT_FRAME_RESTORE 1
%define DATE_TEXT_BYTES 20
%assign DATE_EPOCH DATE_TEXT_BYTES
%assign DATE_WEEKDAY DATE_EPOCH+4
%assign DATE_MONTH DATE_WEEKDAY+1
%assign DATE_INFO_BYTES DATE_MONTH+1
%define VGA_ENTER 0
%define VGA_LEAVE 1
%define VGA_PALETTE 2
%define VGA_WRITE 3
%define VGA_PRESENT 4
%define VGA_TEXT 5
%define VGA_MOUSE_OPEN 6
%define VGA_MOUSE_STATE 7
%define VGA_MOUSE_HIDE 8
%define VGA_MOUSE_READ 9
%define VGA_KEY 10
%define VGA_DESK_PRESENT 11
%define VGA_WIDTH 320
%define VGA_HEIGHT 200
%define INETD_FTP 1
%define INETD_TELNET 2
%define INETD_HTTP 4
%define INETD_TFTP 8
%assign INETD_ALL INETD_FTP|INETD_TELNET|INETD_HTTP|INETD_TFTP
%define SHUT_RD 0
%define SHUT_WR 1
%define SHUT_RDWR 2
%define POLLIN 0x0001
%define POLLOUT 0x0004
%define POLLERR 0x0008
%define POLLHUP 0x0010
%define POLLNVAL 0x0020
%define DIR_TYPE_CHR 2
%define DIR_TYPE_DIR 4
%define DIR_TYPE_REG 8
; Retry transient RTC updates in user mode so the scheduler can still run.
%macro rtc_read_retry 1
    sys SYS_TICKS
    mov si, ax
    mov cx, 8192
%%retry:
    sys %1
    cmp ax, RTC_BUSY
    jne %%done
    sys SYS_TICKS
    sub ax, si
    cmp ax, 100
    jae %%timeout
    loop %%retry
%%timeout:
    mov ax, -1
%%done:
%endmacro
%ifdef CF_COMMAND_OVERLAYS
    %assign SYS_LAST_CALL SYS_FTRUNCATE32
%elifdef CF_EXTENDED_IO
    %assign SYS_LAST_CALL SYS_RMDIR
%elifdef CF_ROOT
    %assign SYS_LAST_CALL SYS_SPOOL_READ
%else
    %assign SYS_LAST_CALL SYS_FTRUNCATE
%endif
%define SEEK_SET 0
%define SEEK_CUR 1
%define SEEK_END 2
%define TIOCGWINSZ 0x7468
%define WINSIZE_BYTES 8
%define STAT_BYTES 6
%define ST_TYPE_FIFO 0o010000
%define ST_TYPE_CHAR 0o020000
%define ST_TYPE_DIR  0o040000
%define ST_TYPE_FILE 0o100000
%define FS_ROOT_TEXT 11
%define FS_FAT 12
%define FAT_ENTRY_BYTES 32
%define FAT_ENTRY_ATTR 11
%define FAT_ENTRY_TIME 22
%define FAT_ENTRY_DATE 24
%define FAT_ENTRY_CLUSTER 26
%define FAT_ENTRY_LENGTH 28
%define FAT_MTIME 'MT'
%define SPOOL_RECORD 64
%define SPOOL_PARENT_SLOT 57
%define SPOOL_PARENT_ID 58
%define SPOOL_DIR 0x80
%define SPOOL_SLOT_MASK 0x7f
%define SPOOL_FORMAT_FLAT 4
%define SPOOL_FORMAT_DIRS 5
%define SPOOL_FORMAT_WIDE 6
%define SPOOL_GROUP_FILES 7
%define SPOOL_GROUPS 8
%define SPOOL_WIDE_GROUPS 16
%assign SPOOL_COUNT SPOOL_WIDE_GROUPS*SPOOL_GROUP_FILES
%define SPOOL_EXTENT_SECTORS 128
%assign SPOOL_GROUP_SECTORS 2+SPOOL_GROUP_FILES*SPOOL_EXTENT_SECTORS
%define SPOOL_LENGTH 60
%define SPOOL_ID 62
%define SPOOL_MAX 65535
%define SPOOL_REPLACE 3
%define SPOOL_APPEND 4
%define SPOOL_RENAME 5
%define SPOOL_MKDIR 6
%define SPOOL_RMDIR 7
%define SPOOL_REDIRECT 8
%define SPOOL_RENAME_NOREPLACE 9
%define SPOOL_CREATE 10
%define SPOOL_TRANSFER 11
%define SPOOL_TRANSFER_MOVE 1
%define SPOOL_STAGE_OPEN 12
%define SPOOL_STAGE_WRITE 13
%define SPOOL_STAGE_PUBLISH 14
%define SPOOL_STAGE_ABORT 15
%define SPOOL_MTIME 16
%define SPOOL_LIST_MTIME 17
%define SPOOL_STAGE_OPEN_REPLACE 18
%define SPOOL_STAGE_PUBLISH_REPLACE 19
%define SPOOL_TOUCH 20
%define SPOOL_TOUCH_EXISTING 21
%define SPOOL_TOUCH_REFERENCE 22
%define SPOOL_TOUCH_REFERENCE_EXISTING 23
%ifdef CF_AS_STORAGE
    %define SPOOL_WORK_OPEN 24
    %define SPOOL_WORK_READ 25
    %define SPOOL_WORK_WRITE 26
    %define SPOOL_WORK_CLOSE 27
    %define SPOOL_WORK_EXTENTS 4
    %define SPOOL_WORK_PAGES 64
%endif
%define SPOOL_HEADER_MTIME 20
%define CAPTURE_SPOOL 4
%define CAPTURE_PIPE_SPOOL 5
%define CAPTURE_PIPE_CLOSED 6
%define GUEST_UID 1000
%define GUEST_GID 1000
%define GAMES_UID 7
%define GAMES_GID 13
%define OPERATOR_UID 2
%define OPERATOR_GID 5
%assign DHCP_WIRE 68 << 8
%define LOGIN_HISTORY_COUNT 12
%define LOGIN_HISTORY_BYTES 8
%define LOGIN_STAMP_BYTES 8
%define LOGIN_HISTORY_ACTIVE 1
%define LOGIN_HISTORY_REBOOTED 2
%define LOGIN_HISTORY_CLOSED 3
%ifdef CF_COMMAND_OVERLAYS
    %define BOOT_MESSAGE_COUNT 19
%elifdef CF_ROOT
    %define BOOT_MESSAGE_COUNT 13
%else
    %define BOOT_MESSAGE_COUNT 12
%endif

%ifdef CF_SPLIT_SHELL
%ifndef NO_NIC
    %define CF_HTTP 1
    %define CF_DHCP_LEASE 1
    %define CF_NETMASK 1
    %define LEASE_BOUND 1
    %define LEASE_RENEW 2
    %define LEASE_REBIND 3
    %define LEASE_LOST 4
%endif
%endif
%ifdef CF_HTTP
    %define TCP_NATIVE_SLOTS 2
    %assign TCP_BUFFER_SLOTS TTY_COUNT+2+TCP_NATIVE_SLOTS
%else
    %assign TCP_BUFFER_SLOTS TTY_COUNT+1
%endif
%define TCP_IN_BYTES 512
%define TCP_OUT_BYTES 1024
%define TCP_SEND_BYTES 256
%assign TCP_BUFFER_BYTES TCP_IN_BYTES+TCP_OUT_BYTES+TCP_SEND_BYTES
%ifdef NO_NIC
    %define NETBUF_BYTES 0
%else
    %assign NETBUF_BYTES TCP_BUFFER_SLOTS*TCP_BUFFER_BYTES
%ifdef CF_NATIVE_SOCKETS
    %assign TCP_LOOP_OFFSET NETBUF_BYTES
    %define TCP_LOOP_BYTES (14+20+24+TCP_SEND_BYTES)
    %assign NETBUF_BYTES NETBUF_BYTES+TCP_LOOP_BYTES
%endif
%endif
