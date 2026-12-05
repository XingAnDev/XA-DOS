#!/usr/bin/env python3
"""XA-DOS XAE v1 assembler for the XA-VM bytecode format."""
from __future__ import annotations
import argparse
import ast
import pathlib
import re
import struct
import sys

MAGIC = b"XAE1"
VERSION = 1
TARGET_X86_64 = 0x8664
FLAG_VM_BYTECODE = 1
HEADER = struct.Struct("<4sHHIIIIII")

OP = {
    "HALT": 0x00,
    "PRINT": 0x01,
    "PRINTI": 0x02,
    "NEWLINE": 0x03,
    "MOV": 0x10,
    "ADD": 0x11,
    "SUB": 0x12,
    "JMP": 0x20,
    "JNZ": 0x21,
    "EXIT": 0xFF,
}


def fnv1a(data: bytes) -> int:
    value = 2166136261
    for byte in data:
        value = ((value ^ byte) * 16777619) & 0xFFFFFFFF
    return value


def split_operands(text: str) -> list[str]:
    result, current = [], []
    quoted, escaped = False, False
    for ch in text:
        if escaped:
            current.append(ch)
            escaped = False
        elif ch == "\\" and quoted:
            current.append(ch)
            escaped = True
        elif ch == '"':
            current.append(ch)
            quoted = not quoted
        elif ch == "," and not quoted:
            result.append("".join(current).strip())
            current = []
        else:
            current.append(ch)
    if current or text.strip():
        result.append("".join(current).strip())
    return result


def parse_register(token: str, line_no: int) -> int:
    match = re.fullmatch(r"R([0-7])", token.strip().upper())
    if not match:
        raise ValueError(f"line {line_no}: register must be R0..R7")
    return int(match.group(1))


def parse_integer(token: str, line_no: int) -> int:
    try:
        return int(token.strip(), 0)
    except ValueError as exc:
        raise ValueError(f"line {line_no}: invalid integer {token!r}") from exc


def assemble(source: str) -> bytes:
    statements: list[tuple[int, str, list[str]]] = []
    labels: dict[str, int] = {}
    data = bytearray()
    offset = 0

    def emit_size(op: str, args: list[str], line_no: int) -> int:
        op = op.upper()
        if op in ("HALT", "NEWLINE"):
            if args: raise ValueError(f"line {line_no}: {op} takes no operands")
            return 1
        if op in ("PRINT", "PRINTLN"):
            if len(args) != 1: raise ValueError(f"line {line_no}: {op} needs one quoted string")
            try: value = ast.literal_eval(args[0])
            except Exception as exc: raise ValueError(f"line {line_no}: invalid string literal") from exc
            if not isinstance(value, str): raise ValueError(f"line {line_no}: expected string")
            encoded = value.encode("ascii")
            if len(encoded) > 0xFFFF: raise ValueError(f"line {line_no}: string too long")
            return 5 + (1 if op == "PRINTLN" else 0)
        if op == "PRINTI":
            if len(args) != 1: raise ValueError(f"line {line_no}: PRINTI needs R0..R7")
            parse_register(args[0], line_no); return 2
        if op in ("MOV", "ADD", "SUB"):
            if len(args) != 2: raise ValueError(f"line {line_no}: {op} needs register, integer")
            parse_register(args[0], line_no)
            value = parse_integer(args[1], line_no)
            if value < 0 or value > 0xFFFFFFFFFFFFFFFF: raise ValueError(f"line {line_no}: immediate out of range")
            return 10
        if op == "JMP":
            if len(args) != 1: raise ValueError(f"line {line_no}: JMP needs a label")
            return 3
        if op == "JNZ":
            if len(args) != 2: raise ValueError(f"line {line_no}: JNZ needs register, label")
            parse_register(args[0], line_no); return 4
        if op == "EXIT":
            if len(args) != 1: raise ValueError(f"line {line_no}: EXIT needs an 8-bit code")
            value = parse_integer(args[0], line_no)
            if not 0 <= value <= 255: raise ValueError(f"line {line_no}: exit code must be 0..255")
            return 2
        raise ValueError(f"line {line_no}: unknown instruction {op}")

    for line_no, original in enumerate(source.splitlines(), 1):
        text = original.strip()
        if not text or text.startswith(";") or text.startswith("#"):
            continue
        label_match = re.match(r"^([A-Za-z_][A-Za-z0-9_]*):(?:\s*(.*))?$", text)
        if label_match:
            key = label_match.group(1).upper()
            if key in labels: raise ValueError(f"line {line_no}: duplicate label {key}")
            labels[key] = offset
            text = (label_match.group(2) or "").strip()
            if not text: continue
        pieces = text.split(None, 1)
        mnemonic = pieces[0].upper()
        args = split_operands(pieces[1]) if len(pieces) > 1 else []
        statements.append((line_no, mnemonic, args))
        offset += emit_size(mnemonic, args, line_no)

    code = bytearray()
    for line_no, mnemonic, args in statements:
        op = mnemonic.upper()
        if op in ("HALT", "NEWLINE"):
            code.append(OP[op])
        elif op in ("PRINT", "PRINTLN"):
            value = ast.literal_eval(args[0]).encode("ascii")
            data_offset = len(data)
            if data_offset + len(value) > 0xFFFF: raise ValueError(f"line {line_no}: data segment too large")
            data.extend(value)
            code.append(OP["PRINT"])
            code.extend(struct.pack("<HH", data_offset, len(value)))
            if op == "PRINTLN": code.append(OP["NEWLINE"])
        elif op == "PRINTI":
            code.extend((OP[op], parse_register(args[0], line_no)))
        elif op in ("MOV", "ADD", "SUB"):
            code.append(OP[op])
            code.append(parse_register(args[0], line_no))
            code.extend(struct.pack("<Q", parse_integer(args[1], line_no)))
        elif op == "JMP":
            target = labels.get(args[0].upper())
            if target is None: raise ValueError(f"line {line_no}: undefined label {args[0]}")
            relative = target - (len(code) + 3)
            if not -32768 <= relative <= 32767: raise ValueError(f"line {line_no}: jump out of range")
            code.append(OP[op]); code.extend(struct.pack("<h", relative))
        elif op == "JNZ":
            target = labels.get(args[1].upper())
            if target is None: raise ValueError(f"line {line_no}: undefined label {args[1]}")
            relative = target - (len(code) + 4)
            if not -32768 <= relative <= 32767: raise ValueError(f"line {line_no}: jump out of range")
            code.extend((OP[op], parse_register(args[0], line_no)))
            code.extend(struct.pack("<h", relative))
        elif op == "EXIT":
            code.extend((OP[op], parse_integer(args[0], line_no)))

    if not statements or statements[-1][1].upper() not in ("HALT", "EXIT"):
        raise ValueError("program must end with HALT or EXIT")
    image = bytes(code) + bytes(data)
    if HEADER.size + len(image) > 4096:
        raise ValueError("XAE image exceeds the current 4096-byte RAMFS file limit")
    header = HEADER.pack(MAGIC, VERSION, TARGET_X86_64, HEADER.size,
                         FLAG_VM_BYTECODE, len(code), len(data), 0, fnv1a(image))
    return header + image


def main() -> int:
    parser = argparse.ArgumentParser(description="Assemble XA-DOS XAE v1 bytecode")
    parser.add_argument("source", type=pathlib.Path)
    parser.add_argument("output", type=pathlib.Path)
    args = parser.parse_args()
    try:
        binary = assemble(args.source.read_text(encoding="utf-8"))
        args.output.write_bytes(binary)
    except (OSError, ValueError) as exc:
        print(f"xaecc: error: {exc}", file=sys.stderr)
        return 1
    print(f"XAE v1: {len(binary)} bytes -> {args.output}")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
