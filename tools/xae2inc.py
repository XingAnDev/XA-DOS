#!/usr/bin/env python3
"""Validate an XAE v1 image and emit a C initializer include file."""
from __future__ import annotations

import argparse
import pathlib
import struct
import sys

HEADER = struct.Struct("<4sHHIIIIII")
MAGIC = b"XAE1"
VERSION = 1
TARGET_X86_64 = 0x8664
FLAG_VM_BYTECODE = 1
MAX_IMAGE_SIZE = 4096


def fnv1a(data: bytes) -> int:
    value = 2166136261
    for byte in data:
        value = ((value ^ byte) * 16777619) & 0xFFFFFFFF
    return value


def validate_xae(image: bytes) -> None:
    if len(image) < HEADER.size:
        raise ValueError("file is shorter than the 32-byte XAE header")
    if len(image) > MAX_IMAGE_SIZE:
        raise ValueError(f"file is larger than the current {MAX_IMAGE_SIZE}-byte XARFS limit")

    (magic, version, target, header_size, flags, code_size,
     data_size, entry_offset, checksum) = HEADER.unpack_from(image)

    if magic != MAGIC:
        raise ValueError("invalid magic; expected XAE1")
    if version != VERSION:
        raise ValueError(f"unsupported XAE version: {version}")
    if target != TARGET_X86_64:
        raise ValueError(f"unsupported target: 0x{target:04X}")
    if header_size != HEADER.size:
        raise ValueError(f"invalid header size: {header_size}")
    if flags != FLAG_VM_BYTECODE:
        raise ValueError(f"unsupported XAE flags: 0x{flags:08X}")
    if code_size == 0:
        raise ValueError("code segment is empty")
    if entry_offset >= code_size:
        raise ValueError("entry offset is outside the code segment")

    expected_size = header_size + code_size + data_size
    if expected_size != len(image):
        raise ValueError(
            f"segment sizes describe {expected_size} bytes, but file contains {len(image)}"
        )

    payload = image[header_size:]
    actual_checksum = fnv1a(payload)
    if actual_checksum != checksum:
        raise ValueError(
            f"checksum mismatch: header=0x{checksum:08X}, actual=0x{actual_checksum:08X}"
        )


def to_c_initializer(image: bytes, columns: int = 12) -> str:
    lines = []
    for start in range(0, len(image), columns):
        chunk = image[start:start + columns]
        lines.append("    " + ", ".join(f"0x{byte:02X}u" for byte in chunk) + ",")
    return "\n".join(lines) + "\n"


def main() -> int:
    parser = argparse.ArgumentParser(
        description="Validate an XAE v1 executable and convert it to a C byte-array include."
    )
    parser.add_argument("input", type=pathlib.Path, help="input .XAE file")
    parser.add_argument("output", type=pathlib.Path, help="output .inc file")
    parser.add_argument(
        "--force", action="store_true",
        help="overwrite the output include if it already exists",
    )
    args = parser.parse_args()

    try:
        source = args.input.read_bytes()
        validate_xae(source)
        if args.input.resolve() == args.output.resolve():
            raise ValueError("input and output paths must be different")
        if args.output.exists() and not args.force:
            raise ValueError(f"output already exists: {args.output} (pass --force to replace it)")
        args.output.parent.mkdir(parents=True, exist_ok=True)
        with args.output.open("w", encoding="ascii", newline="\n") as output_file:
            output_file.write(to_c_initializer(source))
    except (OSError, ValueError) as exc:
        print(f"xae2inc: error: {exc}", file=sys.stderr)
        return 1

    print(f"XAE v1 validated: {len(source)} bytes")
    print(f"C include written: {args.output}")
    print(f"Byte literals: {len(source)}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
