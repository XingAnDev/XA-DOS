# XA-DOS HTTP Download — 1.0.0-dev8

## Status

The dev8 snapshot adds an experimental HTTP/1.0 GET client over the bounded TCP client transport. It can save a small response body to an explicitly mounted, writable XAPFS volume.

Shell forms:

```text
DOWNLOAD HTTP://HOST[:PORT]/PATH FILE.NAME
HTTP GET URL FILE.NAME
```

The destination is a flat XAPFS filename, not a path. Names are 1–39 ASCII letters, digits, dot, underscore, or hyphen; `.` and `..` are rejected. The current download body limit is 65,536 bytes and the header limit is 4,096 bytes. The Shell input buffer is 128 bytes including NUL, so the complete typed command is limited to 127 bytes even though the internal URL parser permits longer host/path fields.

## Prerequisites

1. Explicitly start a supported network device: `NET START`.
2. Acquire IPv4 configuration: `DHCP ETH0` (or configure a valid static address and route).
3. Probe/select/arm a disposable supported ATA disk when needed, then mount an existing XAPFS volume writable with `PFS MOUNT`.
4. Run the download command explicitly.

The downloader checks for an already-mounted writable XAPFS volume before performing DNS or TCP network activity. It never formats a disk or mounts a volume automatically.

## HTTP behavior

- `http://` URLs only. `https://` is explicitly refused; there is no silent downgrade.
- IPv4 literals and DNS A-record hostnames are supported. DNS uses the configured DHCP DNS server.
- Optional TCP port is supported; default is port 80.
- Sends `GET` with HTTP/1.0, `Host`, `Accept: */*`, `Accept-Encoding: identity`, and `Connection: close`.
- Accepts status 200 only. Redirects are not followed; 3xx, 4xx, and 5xx responses are not committed.
- Supports a single `Content-Length`, `Transfer-Encoding: chunked`, or close-delimited body. `Content-Length` plus `Transfer-Encoding` is rejected as ambiguous. Chunk sizes, terminators, and trailer bounds are validated.
- Compressed transfer/content encodings, multipart ranges, redirects, cookies, authentication, proxies, IPv6 literals, and resume are not implemented.
- The response must fit the fixed 4 KiB header + 64 KiB body staging buffer and TCP response capacity.

## XAPFS commit and verification

The downloader keeps the response in a bounded staging buffer until the HTTP response has been fully received and parsed. It computes SHA-256 over the body and prints the digest as a local fingerprint.

The current XAPFS writer uses copy-on-write data extents and alternate metadata/superblock generations: data is written and read back before the new metadata generation is committed. The download command then reads the committed file back and verifies the XAPFS CRC32. If the post-commit read-back check fails, the mounted volume is marked unavailable and must be remounted and inspected before another write attempt.

There is no visible `.part` file. The temporary/staging data is held in memory, and the persistent update becomes visible at the XAPFS metadata commit point. The implementation is limited to the current XAPFS layout and is not a general transactional filesystem guarantee.

**SHA-256 is not remote authenticity verification here.** There is no trusted server-supplied digest or TLS certificate validation. An attacker able to modify plaintext HTTP traffic can also modify the downloaded content and its locally calculated hash. CRC32 only checks accidental corruption during local storage/read-back; it is not a cryptographic authenticity mechanism.

## Security boundaries and limitations

- Plain HTTP is unencrypted and unauthenticated. Use only for non-sensitive testing/content whose integrity is checked through an independently trusted channel. Do not download credentials, secrets, executable updates, or security-sensitive files.
- HTTPS is refused until a TLS implementation can validate certificate chains, hostnames, validity time, and trust anchors.
- No redirects are followed, preventing an HTTP URL from silently moving to another origin or scheme.
- No downloaded file is executed automatically.
- Maximum body size is 64 KiB; the XAPFS per-file limit is larger, but the downloader intentionally uses the smaller bound.
- A non-200 status, malformed/incomplete framing, timeout, invalid URL, missing writable volume, or storage error fails the operation.
- If commit/read-back status is uncertain, inspect/remount the volume before retrying. Do not assume a failed command means no metadata commit occurred.

## Host tests

`http_response_test` covers content-length, chunked decoding, ambiguous framing, incomplete bodies, malformed chunks, bad status, header bounds, and invalid chunk-extension control bytes.

`http_download_test` uses mocked DNS, TCP, memory, and storage services. It checks URL/path case preservation, Host/request construction, HTTPS refusal, non-200 refusal, XAPFS mount gating, invalid URL controls, and filename traversal rejection. It does not perform a live HTTP download.
