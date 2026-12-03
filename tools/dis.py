#!/usr/bin/env python3
"""Quick linear disassembly: dis.py ROM BANK:ADDR COUNT [m x] (LoROM).
Tracks REP/SEP for the M and X flags; stops nowhere (read the output)."""
import sys, os
sys.path.insert(0, os.path.join(os.path.dirname(__file__), '..', 'snesrecomp', 'recompiler'))
import snes65816 as s
rom = open(sys.argv[1], 'rb').read()
if len(rom) % 1024 == 512: rom = rom[512:]
s.set_rom_mapping('lorom')
bank, addr = (int(v, 16) for v in sys.argv[2].split(':'))
n = int(sys.argv[3]); m = int(sys.argv[4]) if len(sys.argv) > 4 else 1; x = int(sys.argv[5]) if len(sys.argv) > 5 else 1
for _ in range(n):
    off = s.lorom_offset(bank, addr)
    i = s.decode_insn(rom, off, addr, bank, m, x)
    if not i: print(f'{bank:02X}:{addr:04X}  ?? {rom[off]:02X}'); addr += 1; continue
    raw = ' '.join(f'{b:02X}' for b in rom[off:off+i.length])
    print(f'{bank:02X}:{addr:04X}  {raw:<12} {i.mnem} {i.mode} ${i.operand:X}')
    if i.mnem == 'REP': m = 0 if i.operand & 0x20 else m; x = 0 if i.operand & 0x10 else x
    if i.mnem == 'SEP': m = 1 if i.operand & 0x20 else m; x = 1 if i.operand & 0x10 else x
    addr = (addr + i.length) & 0xFFFF
