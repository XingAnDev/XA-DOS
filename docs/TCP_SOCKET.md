# XA-DOS TCP Client Transport — 1.0.0-dev8

## Status

The dev8 snapshot adds a bounded, synchronous TCP active-open client transport used by the HTTP downloader. This is **not** a general POSIX socket implementation and must not be described as a complete or production TCP stack.

The exported kernel entry point is:

```c
bool xa_net_tcp_exchange(const uint8_t destination_ip[4], uint16_t destination_port,
                        const void *request, size_t request_length,
                        uint8_t *response, size_t response_capacity,
                        size_t *response_length, uint32_t timeout_ms);
```

It performs one connect / send / receive / best-effort close transaction. The caller owns the request and response buffers. The function does not retain a socket object after returning.

## Current behavior

- Active open with SYN, SYN-ACK validation, and ACK.
- A single request segment, limited to 1,200 bytes.
- In-order receive into a caller-supplied bounded response buffer.
- ACK validation against the exact outstanding request sequence; tuple-matching segments with an unexpected ACK are ignored.
- TCP pseudo-header checksum validation through the packet parser.
- Bounded SYN retries, request retransmission, overall timeout, and idle close handling.
- FIN acknowledgement and best-effort local FIN close.
- Ephemeral source ports from the dynamic/private range.
- Fixed advertised receive window of 8 KiB.

The TCP client runs synchronously on the single CPU execution path. It does not allocate per-connection state dynamically, start background services, or accept inbound connections.

## Deliberate limitations

- No persistent public `socket/open/connect/send/recv/close` object API; the current API is a one-shot exchange helper.
- No listening sockets, passive open, concurrent connections, `select`/poll API, or `netstat` socket table.
- No congestion control, slow start, fast retransmit/recovery, SACK, window scaling, timestamps, keepalive, or PMTU discovery.
- No IPv6, IP fragment reassembly, out-of-order TCP reassembly, or TCP options negotiation.
- The request is sent as one segment; request payloads above 1,200 bytes are rejected.
- Response data must arrive in order and fit the caller's supplied capacity. Duplicates/out-of-order segments are not buffered; the current receive sequence is ACKed so a peer can retransmit.
- Close is best-effort; the client waits a bounded interval for an ACK but does not implement a full TIME_WAIT state or connection table.
- Initial sequence numbers use a local counter mixed with the system timer, not a cryptographically secure random generator. This is not a hardened hostile-network TCP implementation.

## Host tests

`tcp_client_test` uses a synthetic E1000 queue and peer script. It exercises ARP resolution, SYN/SYN-ACK, request acknowledgement, rejection of a matching tuple with an invalid ACK, segmented in-order response data, FIN, and close. It is a deterministic host-side test, not a real remote TCP interoperability test.

## Security notes

- Packet lengths, checksums, source/destination IPv4 addresses, and ports are validated before accepting a segment.
- RST is accepted only with an ACK matching the outstanding sequence in the active connection phase.
- Unexpected ACK values are ignored; peer-controlled lengths never trigger heap allocation.
- The fixed request/response bounds and timeout are part of the API contract.
- This transport must not be used as evidence that TLS, secure remote authentication, or a complete TCP implementation exists.
