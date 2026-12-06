#!/usr/bin/env python3
"""XA-DOS XAS v2 assembler. Emits bounded XA-VM bytecode (not native x86 code)."""
from __future__ import annotations
import argparse, ast, pathlib, re, struct, sys

MAGIC=b"XAE2"; VERSION=2; TARGET=0x8664; FLAGS=3
HEADER=struct.Struct("<4sHHIIIIIII")  # 36 bytes
MAX_IMAGE=16384; MAX_MEMORY=8192
OP={"HALT":0x00,"PRINT":0x01,"PRINTLN":0x01,"PRINTI":0x02,"NEWLINE":0x03,"CLS":0x04,
    "LOCATE":0x05,"PUTCHAR":0x06,"KEYPOLL":0x07,"TIME":0x08,"YIELD":0x09,
    "MOV":0x10,"ADD":0x11,"SUB":0x12,"CMP":0x13,"CMPI":0x14,"MULI":0x15,
    "ADDR":0x16,"SUBR":0x17,"MOVR":0x18,"JMP":0x20,"JNZ":0x21,"JE":0x22,"JNE":0x23,
    "CALL":0x24,"RET":0x25,"JLT":0x26,"JGT":0x27,"LOAD8":0x30,"STORE8":0x31,"LOAD8I":0x32,
    "STORE8I":0x33,"COLOR":0x40,"EXIT":0xFF}

def fnv1a(data:bytes)->int:
    h=2166136261
    for b in data: h=((h^b)*16777619)&0xffffffff
    return h

def split_operands(text:str)->list[str]:
    out=[]; cur=[]; quoted=False; escaped=False
    for ch in text:
        if escaped: cur.append(ch); escaped=False
        elif ch=='\\' and quoted: cur.append(ch); escaped=True
        elif ch=='"': cur.append(ch); quoted=not quoted
        elif ch==',' and not quoted: out.append(''.join(cur).strip()); cur=[]
        else: cur.append(ch)
    if cur or text.strip(): out.append(''.join(cur).strip())
    return out

def reg(t:str,n:int)->int:
    m=re.fullmatch(r"R([0-7])",t.strip().upper())
    if not m: raise ValueError(f"line {n}: register must be R0..R7")
    return int(m.group(1))

def integer(t:str,n:int,maximum:int=0xffffffffffffffff)->int:
    try: v=int(t.strip(),0)
    except ValueError as e: raise ValueError(f"line {n}: invalid integer {t!r}") from e
    if v<0 or v>maximum: raise ValueError(f"line {n}: integer outside 0..{maximum}")
    return v

def string_arg(t:str,n:int)->bytes:
    try: v=ast.literal_eval(t)
    except Exception as e: raise ValueError(f"line {n}: invalid string literal") from e
    if not isinstance(v,str): raise ValueError(f"line {n}: expected quoted string")
    try: return v.encode('ascii')
    except UnicodeEncodeError as e: raise ValueError(f"line {n}: strings must be ASCII") from e

def assemble(source:str)->bytes:
    stmts=[]; labels={}; data=bytearray(); offsets={}; code_off=0; mem_size=1024
    lines=[]
    for ln,raw in enumerate(source.splitlines(),1):
        t=raw.strip()
        if not t or t.startswith(';') or t.startswith('#'): continue
        lm=re.match(r"^([A-Za-z_][A-Za-z0-9_]*):(?:\s*(.*))?$",t)
        if lm:
            name=lm.group(1).upper()
            if name in labels: raise ValueError(f"line {ln}: duplicate label {name}")
            labels[name]=code_off; t=(lm.group(2) or '').strip()
            if not t: continue
        parts=t.split(None,1); op=parts[0].upper(); args=split_operands(parts[1]) if len(parts)>1 else []
        if op=="MEMORY":
            if len(args)!=1: raise ValueError(f"line {ln}: MEMORY needs one size")
            mem_size=integer(args[0],ln,MAX_MEMORY)
            if mem_size==0: raise ValueError(f"line {ln}: MEMORY must be > 0")
            continue
        if op=="DB":
            if not args: raise ValueError(f"line {ln}: DB needs bytes or strings")
            chunk=bytearray()
            for a in args:
                if a.startswith('"'): chunk.extend(string_arg(a,ln))
                else: chunk.append(integer(a,ln,255))
            offsets[len(stmts)]=len(data); data.extend(chunk); stmts.append((ln,op,args)); continue
        size=0
        if op in ("HALT","NEWLINE","CLS","RET"): 
            if args: raise ValueError(f"line {ln}: {op} takes no operands")
            size=1
        elif op in ("PRINT","PRINTLN"):
            if len(args)!=1: raise ValueError(f"line {ln}: {op} needs one string")
            offsets[len(stmts)]=len(data); b=string_arg(args[0],ln)
            if len(b)>65535 or len(data)+len(b)>65535: raise ValueError(f"line {ln}: data segment too large")
            data.extend(b); size=5+(1 if op=="PRINTLN" else 0)
        elif op in ("PRINTI","PUTCHAR","KEYPOLL","TIME"):
            if len(args)!=1: raise ValueError(f"line {ln}: {op} needs one register")
            reg(args[0],ln); size=2
        elif op=="LOCATE":
            if len(args)!=2: raise ValueError(f"line {ln}: LOCATE needs column register, row register")
            reg(args[0],ln); reg(args[1],ln); size=3
        elif op in ("MOV","ADD","SUB","MULI","CMPI"):
            if len(args)!=2: raise ValueError(f"line {ln}: {op} needs register, immediate")
            reg(args[0],ln); integer(args[1],ln); size=10
        elif op in ("CMP","ADDR","SUBR","MOVR"):
            if len(args)!=2: raise ValueError(f"line {ln}: {op} needs two registers")
            reg(args[0],ln); reg(args[1],ln); size=3
        elif op in ("JMP","JE","JNE","CALL","JLT","JGT"):
            if len(args)!=1: raise ValueError(f"line {ln}: {op} needs one label")
            size=3
        elif op=="JNZ":
            if len(args)!=2: raise ValueError(f"line {ln}: JNZ needs register, label")
            reg(args[0],ln); size=4
        elif op=="YIELD":
            if len(args)!=1: raise ValueError(f"line {ln}: YIELD needs milliseconds")
            integer(args[0],ln,1000); size=3
        elif op=="LOAD8":
            if len(args)!=2: raise ValueError(f"line {ln}: LOAD8 needs destination register, address register")
            reg(args[0],ln); reg(args[1],ln); size=3
        elif op=="STORE8":
            if len(args)!=2: raise ValueError(f"line {ln}: STORE8 needs address register, source register")
            reg(args[0],ln); reg(args[1],ln); size=3
        elif op=="LOAD8I":
            if len(args)!=2: raise ValueError(f"line {ln}: LOAD8I needs destination register, address")
            reg(args[0],ln); integer(args[1],ln,65535); size=4
        elif op=="STORE8I":
            if len(args)!=2: raise ValueError(f"line {ln}: STORE8I needs address, source register")
            integer(args[0],ln,65535); reg(args[1],ln); size=4
        elif op=="COLOR":
            if len(args)!=2: raise ValueError(f"line {ln}: COLOR needs foreground, background")
            integer(args[0],ln,15); integer(args[1],ln,15); size=3
        elif op=="EXIT":
            if len(args)!=1: raise ValueError(f"line {ln}: EXIT needs an 8-bit code")
            integer(args[0],ln,255); size=2
        else: raise ValueError(f"line {ln}: unknown instruction {op}")
        stmts.append((ln,op,args)); code_off+=size
    if not stmts or next((x[1] for x in reversed(stmts) if x[1]!="DB"),"") not in ("HALT","EXIT"):
        raise ValueError("program must end with HALT or EXIT")
    if len(data)>mem_size: raise ValueError(f"data segment ({len(data)}) exceeds MEMORY ({mem_size})")
    code=bytearray()
    for idx,(ln,op,args) in enumerate(stmts):
        if op=="DB": continue
        code.append(OP[op])
        if op in ("PRINT","PRINTLN"):
            off=offsets[idx]; lnbytes=string_arg(args[0],ln)
            code.extend(struct.pack('<HH',off,len(lnbytes)))
            if op=="PRINTLN": code.append(OP["NEWLINE"])
        elif op in ("PRINTI","PUTCHAR","KEYPOLL","TIME"):
            code.append(reg(args[0],ln))
        elif op=="LOCATE": code.extend((reg(args[0],ln),reg(args[1],ln)))
        elif op in ("MOV","ADD","SUB","MULI","CMPI"):
            code.append(reg(args[0],ln)); code.extend(struct.pack('<Q',integer(args[1],ln)))
        elif op in ("CMP","ADDR","SUBR","MOVR"):
            code.extend((reg(args[0],ln),reg(args[1],ln)))
        elif op in ("JMP","JE","JNE","CALL","JLT","JGT"):
            dest=labels.get(args[0].upper())
            if dest is None: raise ValueError(f"line {ln}: undefined label {args[0]}")
            rel=dest-(len(code)+2)
            if not -32768<=rel<=32767: raise ValueError(f"line {ln}: branch out of range")
            code.extend(struct.pack('<h',rel))
        elif op=="JNZ":
            dest=labels.get(args[1].upper())
            if dest is None: raise ValueError(f"line {ln}: undefined label {args[1]}")
            rel=dest-(len(code)+3)
            if not -32768<=rel<=32767: raise ValueError(f"line {ln}: branch out of range")
            code.append(reg(args[0],ln)); code.extend(struct.pack('<h',rel))
        elif op=="YIELD": code.extend(struct.pack('<H',integer(args[0],ln,1000)))
        elif op in ("LOAD8","STORE8"): code.extend((reg(args[0],ln),reg(args[1],ln)))
        elif op=="LOAD8I": code.append(reg(args[0],ln)); code.extend(struct.pack('<H',integer(args[1],ln,65535)))
        elif op=="STORE8I": code.extend(struct.pack('<H',integer(args[0],ln,65535))); code.append(reg(args[1],ln))
        elif op=="COLOR": code.extend((integer(args[0],ln,15),integer(args[1],ln,15)))
        elif op=="EXIT": code.append(integer(args[0],ln,255))
    if len(code)==0 or len(code)>65535: raise ValueError("code size outside supported range")
    payload=bytes(code)+bytes(data)
    if HEADER.size+len(payload)>MAX_IMAGE: raise ValueError(f"XAE v2 image exceeds {MAX_IMAGE} bytes")
    return HEADER.pack(MAGIC,VERSION,TARGET,HEADER.size,FLAGS,len(code),len(data),0,fnv1a(payload),mem_size)+payload

def main()->int:
    ap=argparse.ArgumentParser(description="Assemble XAS v2 to XAE v2 bytecode")
    ap.add_argument("source",type=pathlib.Path); ap.add_argument("output",type=pathlib.Path)
    ns=ap.parse_args()
    try:
        binary=assemble(ns.source.read_text(encoding="utf-8")); ns.output.parent.mkdir(parents=True,exist_ok=True); ns.output.write_bytes(binary)
    except (OSError,ValueError) as e:
        print(f"xaecc: error: {e}",file=sys.stderr); return 1
    print(f"XAE v2: {len(binary)} bytes -> {ns.output}"); return 0
if __name__=="__main__": raise SystemExit(main())
