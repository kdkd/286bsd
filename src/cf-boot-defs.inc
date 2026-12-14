%define CF_BOOT_LBA 128
; After the 256-byte PSP, 127 sectors leave 256 bytes for the entry stack.
%define CF_BOOT_MAX 127
%define CF_BOOT_COM_SEGMENT 0x1000
%define CF_BOOT_SNAPSHOT_SEG 0x0800
%define CF_BOOT_PSP_MAGIC 0x4643
%define CF_SLOT_OFFSET 28672
%define CF_SLOT_VOLUME 32768
