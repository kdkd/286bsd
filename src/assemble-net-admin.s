bits 16
cpu 286
org 0
%include "admin-net-sector.inc"

incbin "/spool/admin-net.bin"
%if ($-$$) > NET_ADMIN_BYTES
    %error Administration overlay exceeds its allocated sectors
%endif
times NET_ADMIN_BYTES-($-$$) db 0
