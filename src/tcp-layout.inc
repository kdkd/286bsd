; Offsets within one TCP session. The stack layout needs the final size.
%assign TCP_SESSION_SIZE 0
%macro tcp_field 2
    %assign %1 TCP_SESSION_SIZE
    %assign TCP_SESSION_SIZE TCP_SESSION_SIZE+%2
%endmacro

tcp_field tcp_tty, 2
tcp_field peer_mac, 6
tcp_field peer_ip, 4
tcp_field peer_port, 2
tcp_field tcp_local_port, 2
tcp_field tcp_buffer, 2
tcp_field peer_window, 2
tcp_field tcp_state, 1
tcp_field tcp_close, 1
tcp_field recv_next, 4
tcp_field send_next, 4
tcp_field pending_flags, 1
tcp_field pending_length, 2
tcp_field last_send, 2
tcp_field send_tries, 1
tcp_field ack_needed, 1
tcp_field input_head, 2
tcp_field input_tail, 2
tcp_field input_count, 2
tcp_field output_head, 2
tcp_field output_tail, 2
tcp_field output_count, 2
tcp_field iac_state, 1
tcp_field iac_count, 1
tcp_field iac_data, TERM_NAME_MAX+3
tcp_field term_columns, 2
tcp_field term_rows, 2
tcp_field term_type, TERM_NAME_MAX+1

%unmacro tcp_field 2
