# Native networking

The disk-loaded server supports IPv4 datagram sockets through
`socket`, `bind`, `sendto`, `recvfrom`, and `close`. A listener can bind
the interface address, loopback, or all local addresses. Each socket can
hold one datagram of up to 516 bytes while its process runs or is swapped
out. Ethernet and loopback both handle a full TFTP data block and header.
The address buffer is a 16-byte `sockaddr_in`, including its length and
family bytes. The port and address use network byte order. With
`MSG_DONTWAIT`, a call returns -2 when it would block. A blocking send
allows two seconds for ARP and transmit retries. `netstat` lists bound ports.
[FreeBSD 2.2.8 send(2)](https://man.freebsd.org/cgi/man.cgi?manpath=FreeBSD+2.2.8-RELEASE&query=send&sektion=2)

Native server programs can use `resolve(host, address)` from `<netdb.h>`.
It parses an IPv4 literal or uses the system DNS resolver for an A
record. It writes four network-order bytes on success and returns zero.
Errors return -1 for invalid input or an unavailable route, -3 for timeout,
-4 when another query is active, or -5 when there is no matching A
record or the alias limit is reached. Lookups and canonical targets share
the shell `host` command's 64-byte wire-name limit.
[RFC 1035 DNS messages](https://datatracker.ietf.org/doc/html/rfc1035#section-4.1)

Use `socket(AF_INET, SOCK_STREAM, IPPROTO_TCP)` and `connect(fd, addr, 16)`
to open a TCP connection to an IPv4 address. Connections to `127.0.0.1`
or the machine's own interface address stay inside the kernel. Loopback
also works without an NE2000. Put `index.html` in `/spool/www`, then run
`fetch http://127.0.0.1/` to read it from the guest shell. The server
reserves four slots for native TCP alongside its Telnet, FTP, and HTTP
services. Use `read`, `write`, and `close` on the descriptor. Reads can
return short counts and return zero after the peer closes its sending side
and the receive queue is empty. A blocked reader sleeps until data,
EOF, or a reset arrives. Writes can return short counts when the
send queue fills. Closing queues FIN after pending output.
`shutdown(fd, SHUT_WR)` queues FIN and keeps reads available.
`SHUT_RD` discards pending input and makes subsequent reads return EOF.
`SHUT_RDWR` applies both operations.

To receive TCP connections, bind a stream socket to a port with
`bind(fd, addr, 16)`, then call `listen(fd, 1)` and
`accept(fd, peer, peer_len)`. Bind to `127.0.0.1` to accept connections
only from the local machine. A wildcard listener also accepts connections
to the interface address. The peer address and length can be zero
when the program only needs the new descriptor. Multiple listening
descriptors can stay open on separate ports. Each queues one connection
for acceptance at a time. Pending, accepted, and outbound connections
share those four slots. Closing a listener frees its pending
slot and keeps accepted connections usable.
[OpenBSD accept(2)](https://man.openbsd.org/accept.2)

On split-shell CF builds, call `poll(records, count, timeout_ms)` to wait
for activity on terminals, files, or pipes. The server also supports sockets.
Each of up to 32 records holds three 16-bit words for the descriptor,
requested events, and reported events. Pass an `int` array with the native
compiler. A zero timeout checks immediately, and -1 waits indefinitely.
Positive timeouts use the 10 ms kernel tick. The event flags are in
`<poll.h>`. [OpenBSD poll(2)](https://man.openbsd.org/poll.2)
