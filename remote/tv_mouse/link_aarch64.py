#!/usr/bin/env python3
"""Minimal static AArch64 Linux ELF64 linker for a single freestanding .o file."""
import struct
import sys

BASE_ADDR = 0x400000
PAGE_SIZE = 0x1000

def align_up(val, align):
    if align <= 1:
        return val
    return (val + align - 1) & ~(align - 1)

def link(obj_path, out_path):
    data = open(obj_path, "rb").read()
    e_shoff, = struct.unpack_from("<Q", data, 40)
    e_shentsize, e_shnum, e_shstrndx = struct.unpack_from("<HHH", data, 58)

    secs = []
    for i in range(e_shnum):
        off = e_shoff + i * e_shentsize
        fields = struct.unpack_from("<IIQQQQIIQQ", data, off)
        secs.append(fields)

    shstr_off = secs[e_shstrndx][4]
    def getstr(tbl, idx):
        end = data.index(b"\0", tbl + idx)
        return data[tbl + idx : end].decode()

    # Locate symtab
    symtab_idx = next(i for i, s in enumerate(secs) if s[1] == 2)
    sym_s = secs[symtab_idx]
    str_off = secs[sym_s[6]][4]
    syms = []
    for j in range(sym_s[5] // 24):
        so = sym_s[4] + j * 24
        st_name, st_info, st_other, st_shndx, st_val, st_size = struct.unpack_from("<IBBHQQ", data, so)
        name = getstr(str_off, st_name) if st_name else ""
        if st_shndx == 0 and st_name != 0:
            raise RuntimeError(f"Undefined external symbol: {name}")
        syms.append((name, st_shndx, st_val))

    # Lay out SHF_ALLOC sections (flags & 2) into one RX segment and optional RW segment
    rx_secs = []
    rw_secs = []
    for i, s in enumerate(secs):
        flags = s[2]
        if not (flags & 0x2):
            continue
        if flags & 0x1:  # SHF_WRITE
            rw_secs.append(i)
        else:
            rx_secs.append(i)

    # Put .text.entry first
    rx_secs.sort(key=lambda idx: (0 if getstr(shstr_off, secs[idx][0]) == ".text.entry" else 1, idx))

    # File header (64B) + 2 program headers (112B) = 176B -> start RX payload at offset 0x100
    payload_start = 0x100
    cur_off = payload_start
    sec_vaddr = {}
    sec_foff = {}

    # Pack RX sections
    rx_buf = bytearray(payload_start)
    for idx in rx_secs:
        s = secs[idx]
        align = max(1, s[8])
        cur_off = align_up(cur_off, align)
        rx_buf.extend(b"\0" * (cur_off - len(rx_buf)))
        sec_foff[idx] = cur_off
        sec_vaddr[idx] = BASE_ADDR + cur_off
        if s[1] != 8:  # not SHT_NOBITS
            rx_buf.extend(data[s[4] : s[4] + s[5]])
        else:
            rx_buf.extend(b"\0" * s[5])
        cur_off = len(rx_buf)

    rx_filesz = len(rx_buf)
    rx_memsz = rx_filesz

    # Pack RW sections if any (page-aligned in both file and vaddr)
    rw_foff = 0
    rw_vaddr = 0
    rw_filesz = 0
    rw_memsz = 0
    rw_buf = bytearray()
    if rw_secs:
        rw_foff = align_up(rx_filesz, PAGE_SIZE)
        rw_vaddr = BASE_ADDR + rw_foff
        cur = 0
        for idx in rw_secs:
            s = secs[idx]
            align = max(1, s[8])
            cur = align_up(cur, align)
            sec_foff[idx] = rw_foff + cur
            sec_vaddr[idx] = rw_vaddr + cur
            if s[1] != 8:
                rw_buf.extend(b"\0" * (cur - len(rw_buf)))
                rw_buf.extend(data[s[4] : s[4] + s[5]])
                rw_filesz = len(rw_buf)
            cur += s[5]
        rw_memsz = cur

    out = bytearray(rx_buf)
    if rw_secs:
        out.extend(b"\0" * (rw_foff - len(out)))
        out.extend(rw_buf)

    # Apply RELA relocations
    for i, s in enumerate(secs):
        if s[1] != 4:  # SHT_RELA
            continue
        target_sec = s[7]
        if target_sec not in sec_vaddr:
            continue
        for j in range(s[5] // 24):
            ro = s[4] + j * 24
            r_off, r_info, r_add = struct.unpack_from("<QQq", data, ro)
            r_sym = r_info >> 32
            r_type = r_info & 0xFFFFFFFF

            sym_name, sym_shndx, sym_val = syms[r_sym]
            S = sec_vaddr[sym_shndx] + sym_val
            A = r_add
            P = sec_vaddr[target_sec] + r_off
            foff = sec_foff[target_sec] + r_off

            if r_type == 257:  # R_AARCH64_ABS64
                struct.pack_into("<Q", out, foff, (S + A) & 0xFFFFFFFFFFFFFFFF)
                continue

            insn, = struct.unpack_from("<I", out, foff)

            if r_type == 275:  # R_AARCH64_ADR_PREL_PG_HI21
                val = ((S + A) & ~0xFFF) - (P & ~0xFFF)
                imm = (val >> 12) & 0x1FFFFF
                immlo = imm & 0x3
                immhi = (imm >> 2) & 0x7FFFF
                insn = (insn & ~((0x3 << 29) | (0x7FFFF << 5))) | (immlo << 29) | (immhi << 5)
            elif r_type == 277:  # R_AARCH64_ADD_ABS_LO12_NC
                imm12 = (S + A) & 0xFFF
                insn = (insn & ~(0xFFF << 10)) | (imm12 << 10)
            elif r_type == 278:  # R_AARCH64_LDST8_ABS_LO12_NC
                imm12 = (S + A) & 0xFFF
                insn = (insn & ~(0xFFF << 10)) | (imm12 << 10)
            elif r_type in (282, 283):  # JUMP26 / CALL26
                disp = S + A - P
                assert (disp & 3) == 0
                imm26 = (disp >> 2) & 0x3FFFFFF
                insn = (insn & ~0x3FFFFFF) | imm26
            elif r_type == 284:  # LDST16
                imm12 = ((S + A) & 0xFFF) >> 1
                insn = (insn & ~(0xFFF << 10)) | (imm12 << 10)
            elif r_type == 285:  # LDST32
                imm12 = ((S + A) & 0xFFF) >> 2
                insn = (insn & ~(0xFFF << 10)) | (imm12 << 10)
            elif r_type == 286:  # LDST64
                imm12 = ((S + A) & 0xFFF) >> 3
                insn = (insn & ~(0xFFF << 10)) | (imm12 << 10)
            elif r_type == 299:  # LDST128
                imm12 = ((S + A) & 0xFFF) >> 4
                insn = (insn & ~(0xFFF << 10)) | (imm12 << 10)
            else:
                raise RuntimeError(f"Unsupported relocation type {r_type} for {sym_name}")

            struct.pack_into("<I", out, foff, insn)

    # Entry point = _start
    entry_vaddr = None
    for name, shndx, val in syms:
        if name == "_start":
            entry_vaddr = sec_vaddr[shndx] + val
            break
    if entry_vaddr is None:
        raise RuntimeError("_start symbol not found")

    phnum = 2 if rw_secs else 1
    # ELF64 Header (64 bytes)
    ehdr = struct.pack(
        "<16sHHIQQQIHHHHHH",
        b"\x7fELF\x02\x01\x01\x00" + b"\x00" * 8,
        2,              # ET_EXEC
        183,            # EM_AARCH64
        1,              # EV_CURRENT
        entry_vaddr,    # e_entry
        64,             # e_phoff
        0,              # e_shoff
        0,              # e_flags
        64,             # e_ehsize
        56,             # e_phentsize
        phnum,          # e_phnum
        0, 0, 0,
    )
    out[0:64] = ehdr

    # Program Header 0: RX (includes ELF header)
    ph0 = struct.pack(
        "<IIQQQQQQ",
        1,              # PT_LOAD
        5,              # PF_R | PF_X
        0,              # p_offset
        BASE_ADDR,      # p_vaddr
        BASE_ADDR,      # p_paddr
        rx_filesz,      # p_filesz
        rx_memsz,       # p_memsz
        PAGE_SIZE,      # p_align
    )
    out[64:120] = ph0

    if rw_secs:
        ph1 = struct.pack(
            "<IIQQQQQQ",
            1,          # PT_LOAD
            6,          # PF_R | PF_W
            rw_foff,
            rw_vaddr,
            rw_vaddr,
            rw_filesz,
            rw_memsz,
            PAGE_SIZE,
        )
        out[120:176] = ph1

    with open(out_path, "wb") as f:
        f.write(out)
    print(f"Linked {out_path}: {len(out)} bytes, entry={hex(entry_vaddr)}")

if __name__ == "__main__":
    link(sys.argv[1], sys.argv[2])
