#!/usr/bin/env python3
"""
patch_cs5563.py — Surgical RV32IMC HDMI 2.1 FRL HDR10 + Live AVI Patcher for Capstone/ASL CS5563
Target input: Official Hagibis SWC10 stock firmware CS5563_65_69_V20.00.41.01_804101_SW2SHORT.bin (245,760 bytes)
Target output: Patched V20.00.41.03 (0x804103) with all 4 partition CRCs recomputed.

Fixes 4 stock CS5563 HDMI 2.1 FRL bugs while preserving 100% stock behavior for TMDS and non-DP-AVI sources:
  1. AXI slot count overflow (asm 0x0ed94): caps reg(0x68,0x41) = 2 instead of incrementing past limit 6.
  2. Steady-state FRL HDR freeze (asm 0x16706): enables live HDR/AVI polling in state 23 when mode >= 16 (FRL).
  3. Atomic AXI packet update (trampoline 0x22cfc): pauses AXI ch0 via 0xede2(0) before 0x15f7c axi_hdr().
  4. Live FRL AVI forwarding (trampoline 0x22c00): forwards DP AVI (BT.2020/BT.709 + Q=1/Q=2) into HDMI 2.1 FRL
     regs 0x31:0x70..0x79 whenever DP AVI is present (0x47:0x45 & 0x04); falls back to stock 0x1cdb6 otherwise.

Requires LLVM clang + ld.lld + llvm-objcopy + llvm-objdump with riscv32 support (e.g. Android NDK or Homebrew llvm).
"""

import argparse
import os
import re
import shutil
import struct
import subprocess
import tempfile
import zlib

TRAMP_ASM = 0x22C00
TRAMP_FILE = 0x18000 + TRAMP_ASM

EXPECTED_STOCK_APP_CRC = 0xEFE2FF80
EXPECTED_STOCK_CFG_CRC = 0x590B51E9


def find_llvm_tool(name: str, ndk_bin: str | None) -> str:
    if ndk_bin:
        p = os.path.join(ndk_bin, name)
        if os.path.isfile(p):
            return p
    # Search common macOS Android NDK & Homebrew LLVM paths
    candidates = [
        "/opt/homebrew/opt/llvm/bin",
        "/usr/local/opt/llvm/bin",
    ]
    ndk_root = "/opt/homebrew/share/android-commandlinetools/ndk"
    if os.path.isdir(ndk_root):
        for ver in sorted(os.listdir(ndk_root), reverse=True):
            candidates.insert(0, os.path.join(ndk_root, ver, "toolchains/llvm/prebuilt/darwin-x86_64/bin"))
    for d in candidates:
        p = os.path.join(d, name)
        if os.path.isfile(p):
            return p
    w = shutil.which(name)
    if w:
        return w
    raise SystemExit(f"ERROR: Could not find LLVM tool '{name}'. Pass --llvm-bin /path/to/bin.")


def jamcrc(buf: bytes) -> int:
    return (~zlib.crc32(buf)) & 0xFFFFFFFF


def appcrc(buf: bytes) -> int:
    return ((~zlib.crc32(buf)) ^ 0x6BCB71CA) & 0xFFFFFFFF


def enc_jal(rd: int, pc: int, target: int) -> bytes:
    off = target - pc
    if (off & 1) != 0 or not (-1048576 <= off <= 1048574):
        raise ValueError(f"JAL out of range: 0x{pc:x} -> 0x{target:x}")
    imm = off & 0x1FFFFF
    insn = (
        (((imm >> 20) & 1) << 31)
        | (((imm >> 1) & 0x3FF) << 21)
        | (((imm >> 11) & 1) << 20)
        | (((imm >> 12) & 0xFF) << 12)
        | (rd << 7)
        | 0x6F
    )
    return struct.pack("<I", insn)


TRAMP_ASM_SRC = r"""
.section .text.tramp, "ax"
.option rvc
.globl frl_avi_sync
.globl axi_hdr_tail_hook
.globl state23_frl_hook

frl_avi_sync:
    addi sp, sp, -32
    sw   ra, 28(sp)
    sw   s0, 24(sp)
    sw   s1, 20(sp)
    sw   s2, 16(sp)
    sw   s3, 12(sp)

    li   a0, 0x47
    li   a1, 0x45
    jal  ra, reg_read
    andi a0, a0, 0x04
    bnez a0, .Ldp_avi_present

    lui  a0, 0x4002
    addi a0, a0, 0x3d0
    jal  ra, orig_frl_avi
    j    .Lavi_done

.Ldp_avi_present:
    li   a0, 0x47
    li   a1, 0x46
    li   a2, 0x08
    jal  ra, reg_write

    li   a0, 0x31
    li   a1, 0x70
    li   a2, 0x82
    jal  ra, reg_write
    li   a0, 0x31
    li   a1, 0x71
    li   a2, 0x02
    jal  ra, reg_write
    li   a0, 0x31
    li   a1, 0x72
    li   a2, 0x0D
    jal  ra, reg_write

    li   s0, 0x91
    li   s1, 0
    lui  s2, 0x4002
    lw   s3, 0x3d4(s2)
    andi s3, s3, 3
    slli s3, s3, 5

.Lloop:
    li   a0, 0x47
    addi a1, s1, 0xF2
    jal  ra, reg_read
    andi a2, a0, 0xFF

    bnez s1, .Lnot_pb1
    andi a2, a2, 0x1F
    or   a2, a2, s3
    j    .Lwrite_pb

.Lnot_pb1:
    li   t0, 3
    bne  s1, t0, .Lwrite_pb
    bnez a2, .Lwrite_pb
    lbu  a2, 0x533(s2)

.Lwrite_pb:
    add  s0, s0, a2
    andi s0, s0, 0xFF
    li   a0, 0x31
    addi a1, s1, 0x75
    jal  ra, reg_write

    addi s1, s1, 1
    li   t0, 5
    blt  s1, t0, .Lloop

    neg  a2, s0
    andi a2, a2, 0xFF
    li   a0, 0x31
    li   a1, 0x74
    jal  ra, reg_write

    li   a0, 0x31
    li   a1, 0x73
    li   a2, 0x88
    jal  ra, reg_write

.Lavi_done:
    lw   ra, 28(sp)
    lw   s0, 24(sp)
    lw   s1, 20(sp)
    lw   s2, 16(sp)
    lw   s3, 12(sp)
    addi sp, sp, 32
    ret

axi_hdr_tail_hook:
    addi sp, sp, -16
    sw   ra, 12(sp)
    jal  ra, ed42_fn
    jal  ra, frl_avi_sync
    lw   ra, 12(sp)
    addi sp, sp, 16
    ret

state23_frl_hook:
    addi sp, sp, -16
    sw   ra, 12(sp)

    li   a0, 0x47
    li   a1, 0x46
    jal  ra, reg_read
    andi a0, a0, 0x80
    beqz a0, .Lchk_avi
    li   a0, 0x47
    li   a1, 0x45
    jal  ra, reg_read
    andi a0, a0, 0x20
    beqz a0, .Lchk_avi
    li   a0, 0
    jal  ra, ede2_fn
    jal  ra, axi_hdr_fn

.Lchk_avi:
    li   a0, 0x47
    li   a1, 0x46
    jal  ra, reg_read
    andi a0, a0, 0x08
    beqz a0, .Lhook_ret
    li   a0, 0x47
    li   a1, 0x45
    jal  ra, reg_read
    andi a0, a0, 0x04
    beqz a0, .Lhook_ret
    jal  ra, frl_avi_sync

.Lhook_ret:
    lw   ra, 12(sp)
    addi sp, sp, 16
    j    ret_16740
"""

# Patch 2 (asm 0x16706..0x16719, 20 bytes exact):
#   16706: lui  a5, 0x4002          (040027b7)
#   1670a: lbu  a5, -0x243(a5)      (dbd7c783)
#   1670e: addi a5, a5, -0x10       (17c1)
#   16710: bgez a5, 0x1671a         (0007d563)
#   16714: addi a4, a4, -0x17       (1725)
#   16716: beqz a4, 0x16740         (c70d)
#   16718: j    0x16882             (a2ad)
PATCH2_BYTES = bytes.fromhex("b727000483c7d7dbc11763d5070025170dc7ada2")


def main():
    ap = argparse.ArgumentParser(description="Patch Hagibis SWC10 CS5563 V20.00.41.01 -> V20.00.41.03")
    ap.add_argument("stock_bin", help="Path to stock CS5563_65_69_V20.00.41.01_804101_SW2SHORT.bin")
    ap.add_argument("out_bin", help="Output path for patched V20.00.41.03 .bin")
    ap.add_argument("--llvm-bin", help="Directory containing clang, ld.lld, llvm-objcopy, llvm-objdump")
    args = ap.parse_args()

    clang = find_llvm_tool("clang", args.llvm_bin)
    lld = find_llvm_tool("ld.lld", args.llvm_bin)
    objcopy = find_llvm_tool("llvm-objcopy", args.llvm_bin)
    objdump = find_llvm_tool("llvm-objdump", args.llvm_bin)

    p = bytearray(open(args.stock_bin, "rb").read())
    if len(p) != 245760:
        raise SystemExit(f"ERROR: expected 245760 bytes, got {len(p)}")
    if struct.unpack_from("<I", p, 0x3AFF0)[0] != EXPECTED_STOCK_APP_CRC or struct.unpack_from("<I", p, 0x3BFFC)[0] != EXPECTED_STOCK_CFG_CRC:
        raise SystemExit("ERROR: input binary does not match stock CS5563 V20.00.41.01_804101!")
    assert all(b == 0 for b in p[TRAMP_FILE : TRAMP_FILE + 512]), "Trampoline region not zero!"

    ld_script = f"""
reg_write    = 0x05212;
reg_read     = 0x05248;
ed42_fn      = 0x0ed42;
ede2_fn      = 0x0ede2;
axi_hdr_fn   = 0x15f7c;
orig_frl_avi = 0x1cdb6;
ret_16740    = 0x16740;
SECTIONS {{
  . = 0x{TRAMP_ASM:x};
  .text : {{ *(.text.tramp) }}
}}
"""
    with tempfile.TemporaryDirectory() as td:
        s_path = os.path.join(td, "tramp.s")
        o_path = os.path.join(td, "tramp.o")
        ld_path = os.path.join(td, "tramp.ld")
        elf_path = os.path.join(td, "tramp.elf")
        bin_path = os.path.join(td, "tramp.bin")
        open(s_path, "w").write(TRAMP_ASM_SRC)
        open(ld_path, "w").write(ld_script)

        subprocess.check_call([clang, "--target=riscv32-unknown-elf", "-march=rv32imc", "-mabi=ilp32", "-c", s_path, "-o", o_path])
        subprocess.check_call([lld, "-T", ld_path, o_path, "-o", elf_path])
        subprocess.check_call([objcopy, "-O", "binary", elf_path, bin_path])

        syms = {}
        for ln in subprocess.check_output([objdump, "-t", elf_path], text=True).splitlines():
            parts = ln.split()
            if len(parts) >= 5 and parts[-1] in ("frl_avi_sync", "axi_hdr_tail_hook", "state23_frl_hook"):
                syms[parts[-1]] = int(parts[0], 16)
        tramp_bytes = open(bin_path, "rb").read()

    # Apply patches with exact original-byte assertions
    assert p[0x18000 + 0x0ED94 : 0x18000 + 0x0ED96] == bytes.fromhex("0507")
    p[0x18000 + 0x0ED94 : 0x18000 + 0x0ED96] = bytes.fromhex("0947")

    assert p[0x18000 + 0x16706 : 0x18000 + 0x1671A] == bytes.fromhex("dd47630cf702b727000403c7d7dbbd4763f6e716")
    p[0x18000 + 0x16706 : 0x18000 + 0x1671A] = PATCH2_BYTES

    p[TRAMP_FILE : TRAMP_FILE + len(tramp_bytes)] = tramp_bytes

    assert p[0x18000 + 0x16048 : 0x18000 + 0x1604C] == bytes.fromhex("6f80bfcf")
    p[0x18000 + 0x16048 : 0x18000 + 0x1604C] = enc_jal(0, 0x16048, syms["axi_hdr_tail_hook"])

    assert p[0x18000 + 0x19A7E : 0x18000 + 0x19A82] == bytes.fromhex("ef308033")
    p[0x18000 + 0x19A7E : 0x18000 + 0x19A82] = enc_jal(1, 0x19A7E, syms["frl_avi_sync"])

    assert p[0x18000 + 0x1671A : 0x18000 + 0x1671E] == bytes.fromhex("93056004")
    p[0x18000 + 0x1671A : 0x18000 + 0x1671E] = enc_jal(0, 0x1671A, syms["state23_frl_hook"])

    # Bump version 0x804101 -> 0x804103 (V20.00.41.03)
    assert p[0x3B671] == 0x01
    p[0x3B671] = 0x03

    # Recompute CRCs
    struct.pack_into("<I", p, 0x3AFF0, appcrc(p[0x1C000:0x3AFF0]))
    struct.pack_into("<I", p, 0x3BFFC, jamcrc(p[0x3B000:0x3BFFC]))

    # Final verification of all 4 partition CRCs
    assert struct.unpack_from("<I", p, 0x0BFFC)[0] == jamcrc(p[:0x0BFFC])
    assert struct.unpack_from("<I", p, 0x1BFFC)[0] == jamcrc(p[0x18000:0x1BFFC])
    assert struct.unpack_from("<I", p, 0x3AFF0)[0] == appcrc(p[0x1C000:0x3AFF0])
    assert struct.unpack_from("<I", p, 0x3BFFC)[0] == jamcrc(p[0x3B000:0x3BFFC])

    open(args.out_bin, "wb").write(p)
    print(f"[OK] Wrote patched V20.00.41.03_804103 ({len(p)} bytes, all 4 CRCs valid) -> {args.out_bin}")


if __name__ == "__main__":
    main()
