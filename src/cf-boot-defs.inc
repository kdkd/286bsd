%define CF_BOOT_LBA 128
; The bytes must fit in the boot segment after the 256-byte PSP.
%define CF_BOOT_MAX 126
%define CF_BOOT_COM_SEGMENT 0x1000
%define CF_BOOT_SNAPSHOT_SEG 0x0800
%define CF_BOOT_PSP_MAGIC 0x4643
