#!/usr/bin/env python3
"""Validate XAE v1/v2 image and emit a C byte-array include."""
from __future__ import annotations
import argparse, pathlib, struct, sys
V1=struct.Struct("<4sHHIIIIII"); V2=struct.Struct("<4sHHIIIIIII")
TARGET=0x8664; MAX_IMAGE=16384; MAX_MEMORY=8192

def fnv1a(data:bytes)->int:
    h=2166136261
    for b in data: h=((h^b)*16777619)&0xffffffff
    return h

def validate(image:bytes)->None:
    if len(image)<V1.size: raise ValueError("file is shorter than an XAE header")
    magic=image[:4]
    if magic==b"XAE1":
        if len(image)>4096: raise ValueError("XAE v1 exceeds 4096 bytes")
        m,ver,target,hs,flags,cs,ds,entry,checksum=V1.unpack_from(image)
        if ver!=1 or hs!=V1.size or flags!=1: raise ValueError("invalid XAE v1 header")
    elif magic==b"XAE2":
        if len(image)>MAX_IMAGE or len(image)<V2.size: raise ValueError("XAE v2 size out of range")
        m,ver,target,hs,flags,cs,ds,entry,checksum,mem=V2.unpack_from(image)
        if ver!=2 or hs!=V2.size or flags!=3: raise ValueError("invalid XAE v2 header")
        if mem==0 or mem>MAX_MEMORY or ds>mem: raise ValueError("invalid XAE v2 memory declaration")
    else: raise ValueError("invalid XAE magic")
    if target!=TARGET or cs==0 or entry>=cs: raise ValueError("invalid target, code size, or entry")
    if hs+cs+ds!=len(image): raise ValueError("segment sizes do not match file length")
    if fnv1a(image[hs:])!=checksum: raise ValueError("checksum mismatch")

def main()->int:
    ap=argparse.ArgumentParser(description="Validate XAE v1/v2 and convert it to a C initializer")
    ap.add_argument("input",type=pathlib.Path); ap.add_argument("output",type=pathlib.Path); ap.add_argument("--force",action="store_true")
    a=ap.parse_args()
    try:
        b=a.input.read_bytes(); validate(b)
        if a.output.exists() and not a.force: raise ValueError(f"{a.output} exists; pass --force")
        a.output.parent.mkdir(parents=True,exist_ok=True)
        with a.output.open("w",encoding="ascii",newline="\n") as f:
            for i in range(0,len(b),12): f.write("    "+", ".join(f"0x{x:02X}u" for x in b[i:i+12]) + ",\n")
    except (OSError,ValueError) as e: print(f"xae2inc: error: {e}",file=sys.stderr); return 1
    print(f"XAE{b[4]} validated: {len(b)} bytes; include: {a.output}"); return 0
if __name__=="__main__": raise SystemExit(main())
