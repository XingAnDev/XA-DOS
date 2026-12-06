# XA-DOS Networking Architecture — 1.0.0-dev8

## Status

The dev8 snapshot contains a bounded IPv4 stack, explicitly activated wired NIC drivers, DHCP/DNS clients, a synchronous TCP client exchange path, and a small HTTP/1.0 downloader. It remains an experimental pre-release. Host-side protocol tests are not proof of live TCP/HTTP behavior.

The maintainer manually reported a successful VMware dev6-E1000 runtime path: Intel 82545EM (`8086:100F`) started, link reported up, DHCP reported a configured lease, `PING 8.8.8.8` succeeded, and `google.com` resolved through DNS server `192.168.3.2` to `108.177.97.138`. This is a user-reported dev6 observation; it does **not** verify the new dev8 TCP or HTTP implementation.

## Implemented layers

- Ethernet II parsing/building with fixed-size frames.
- ARP request/reply handling, neighbor-cache updates, and bounded resolution.
- IPv4 validation/routing and ICMPv4 Echo request/reply handling.
- UDP send/receive exchange with source/destination address and port matching.
- Polling PCI NIC backends: Intel 82545EM/E1000 (`8086:100F`) and Realtek RTL8139 (`10EC:8139`). Both use bounded DMA rings/buffers below 4 GiB and explicit start/stop. No interrupt path or Wi-Fi support. E1000 is intentionally limited to the exact 82545EM PCI ID.
- Software loopback `lo` (`127.0.0.1/8`); physical interfaces start down and no external packet is sent automatically at boot.
- DHCP client performs bounded DORA acquisition, validates transaction/client/server identity and lease options, and installs routes.
- DNS client resolves IPv4 A records and bounded CNAME chains. It matches transaction ID, response source and question, and validates compression-pointer bounds/cycles.
- `ifconfig` / `ip addr`, `route`, `ping`, `dhcp`, `dns`, and `nslookup` are connected to live network state.
- A bounded synchronous TCP active-open client exchange: SYN/SYN-ACK/ACK, one request segment, in-order response reception, ACK validation, retransmission/time limits, and best-effort FIN close.
- HTTP/1.0 GET client, bounded HTTP response framing parser, chunked decoder, SHA-256 body fingerprint, and explicit XAPFS commit/read-back path.

## Shell usage

```text
NET START
IFCONFIG
DHCP ETH0
IP ADDR
ROUTE SHOW
PING 8.8.8.8
DNS google.com

DISK PROBE
DISK PARTITIONS N
DISK ARM-WRITE N CONFIRM-WRITES
PFS MOUNT N P
DOWNLOAD http://example.test/file.bin FILE.BIN
PFS LS
NET STOP
```

The PFS volume must already exist and be mounted writable. `DOWNLOAD` does not format, mount, or arm disks. For a new disposable test volume, formatting is a separate destructive operation and must be done only on a disposable virtual disk/partition.

`NET START` / `NET STOP` are case-insensitive and do not take a numeric adapter argument. `NET START` is the explicit hardware-activation boundary. The selector prefers Intel 82545EM (`8086:100F`) then falls back to RTL8139 (`10EC:8139`). The E1000 backend accepts its own unicast and broadcast traffic without promiscuous mode. It enables PCI memory decoding first, keeps Bus Master Enable clear while preparing DMA rings, and enables packet engines only after the descriptors are ready. `NET STOP` disables RX/TX, clears and verifies PCI Bus Master Enable, and only then frees DMA pages; uncertain DMA shutdown quarantines memory and requires safe recovery/reboot.

`PING` currently accepts an IPv4 literal and sends one Echo request. `DHCP` performs initial DORA only; renewal, release and persistent leases are not implemented. `DNS` / `NSLOOKUP` resolve A records and bounded in-response CNAME chains; caching, TCP fallback for truncated responses, AAAA, DNSSEC, DoT and DoH are not implemented.

## TCP client limits

The exported `xa_net_tcp_exchange()` routine is a one-shot synchronous active-open client helper, not a general POSIX socket API. It supports one request segment up to 1,200 bytes, an 8 KiB advertised receive window, in-order response data into a caller-provided bounded buffer, exact ACK matching, bounded retries and a best-effort close. It does not provide persistent socket objects, `listen`/accept, concurrent connections, a socket table, congestion control, SACK, window scaling, timestamps, keepalive, IPv6, fragmentation reassembly or out-of-order buffering. Initial sequence numbers use a timer-mixed local counter rather than a CSPRNG. See [`TCP_SOCKET.md`](TCP_SOCKET.md).

## HTTP download limits

`DOWNLOAD HTTP://HOST[:PORT]/PATH FILE.NAME` and `HTTP GET URL FILE.NAME` issue one HTTP/1.0 GET. Only `http://` is supported. `https://` is explicitly refused; there is no TLS and no silent downgrade. DNS names use the DHCP-provided DNS server. The client accepts status 200 only, does not follow redirects, and supports a single `Content-Length`, `Transfer-Encoding: chunked`, or close-delimited body. Header size is limited to 4 KiB and body size to 64 KiB. Destination names are flat XAPFS names (1–39 ASCII characters).

The complete response is staged in bounded RAM before XAPFS is changed. The Shell input buffer is 128 bytes including NUL, so a complete command line (including command and destination name) can contain at most 127 typed bytes. XAPFS writes data into a new extent, reads it back, then commits an alternate metadata generation; after commit, the downloader reads the named file back and verifies the filesystem CRC32. If post-commit verification fails, the mounted volume is marked unavailable and must be remounted/inspected before retrying. The data is not exposed through a temporary `.part` filename; the persistent visibility point is the XAPFS metadata commit.

The client computes SHA-256 and prints it as a local fingerprint. This is **not** server authentication: there is no trusted remote digest and plaintext HTTP can be modified in transit. CRC32 checks accidental local corruption, not malicious tampering. Do not download secrets, executable updates, credentials, or security-sensitive files over HTTP. No downloaded content is executed automatically. See [`HTTP_DOWNLOAD.md`](HTTP_DOWNLOAD.md).

## Explicit limitations

- Live NIC backends support only Intel 82545EM copper (`8086:100F`) and Realtek RTL8139 (`10EC:8139`). Other E1000/E1000e IDs, VMware VMXNET3, RTL8125, Wi-Fi, USB NICs and other controllers are unsupported.
- NIC drivers are polling-only. No IRQ/NAPI path, concurrency, multi-queue, VLAN management, promiscuous mode, IPv6, IP fragmentation/reassembly or multicast membership management.
- TCP is a bounded single synchronous client exchange, not a full socket subsystem. No server sockets, simultaneous connections, `netstat`, `telnet`, `nc`, `traceroute`, congestion control or hardened random ISN generation.
- HTTP supports plaintext only, maximum 64 KiB body, status 200 only, no redirects, no compression, no IPv6, no resume, and no authentication. HTTPS/TLS is not implemented and is refused.
- TFTP is not implemented. DHCP renewal/release, DNS cache, DNSSEC, AAAA and DNS-over-TLS/HTTPS are not implemented.
- No automatic network start, DHCP/DNS request, background updater or listening service occurs at boot.
- Routes, interfaces and ARP cache are fixed-capacity single-core structures, not SMP/interrupt-safe.
- The dev6 E1000/DHCP/DNS live path was reported by the maintainer as working in VMware. The dev8 TCP client and HTTP downloader have only deterministic host tests in this development snapshot; VMware/public-server TCP and download interop remain unverified.

## Host-side tests

Run `tools/run-host-tests.sh`. The dev8 runner contains 19 ASan/UBSan groups. New coverage includes TCP SYN/SYN-ACK, ACK validation, segmented response, FIN/close; HTTP response `Content-Length` and chunked framing; HTTPS refusal; HTTP URL/request handling; and the writable-XAPFS gate. The TCP, DNS and HTTP client tests use fake peers/mocked services and do not establish Internet interoperability.

## Security requirements and behavior

- Validate received frame/protocol lengths, checksums, source/destination addresses, ports, DNS/DHCP identities and HTTP framing before use.
- Peer-controlled data never chooses an unbounded allocation; fixed limits and time budgets are enforced.
- Physical interfaces start down. No boot-time network traffic, automatic DNS, DHCP, remote update or listening service occurs.
- Bus mastering is enabled only by explicit supported NIC start after DMA buffers are allocated and checked. Drivers must prove Bus Master is disabled before releasing DMA memory; otherwise memory stays quarantined.
- HTTP is plaintext and untrusted. HTTPS fails closed. SHA-256 is informational unless compared with a separately trusted value. Downloaded files are never executed automatically.
- A writable XAPFS volume must be explicitly selected, armed and mounted. Download failures with uncertain commit/read-back state require remount and inspection before retrying.

## Intel 82545EM / E1000

The backend is intentionally limited to PCI `8086:100F` (Intel 82545EM copper), which is the adapter model reported by the maintainer's VMware guest. `NET START` prefers this controller and falls back to RTL8139 only when E1000 is not active. It uses uncached MMIO, fixed 16-entry RX/TX descriptor rings and a contiguous DMA region below 4 GiB. Stop clears and verifies Bus Master Enable before freeing DMA pages; if verification fails, DMA pages and MMIO mapping remain quarantined.
