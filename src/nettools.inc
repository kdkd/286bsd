%include "net-command-tools.inc"

%ifndef CF_COMMAND_OVERLAYS
net_config_commands
net_ping_command
net_lookup_commands
%include "tftp-user.inc"
%endif

cmd_arp:
    sys SYS_ARP
    ret

%ifndef CF_COMMAND_OVERLAYS
net_client_data
%endif

