#!/usr/bin/env python3
"""
patch_cs5563.py — Surgical RV32IMC HDMI 2.1 FRL Firmware Patcher for Capstone/ASL CS5563
Target input:  Official Hagibis SWC10 stock firmware CS5563_65_69_V20.00.41.01_804101_SW2SHORT.bin (245,760 bytes)
Target output: Patched V20.00.41.04 (0x804104) with all 4 partition CRCs recomputed & jump targets verified.

Fixes & upgrades while preserving 100% stock behavior for TMDS and non-DP-AVI/SPD sources:
  1. AXI slot count overflow (asm 0x0ed94): caps reg(0x68,0x41) = 2 instead of incrementing past limit 6.
  2. Steady-state FRL HDR/AVI/SPD polling (asm 0x16706): enables live InfoFrame updates in state 23 when mode >= 16 (FRL).
  3. Atomic AXI packet update (trampoline state23_frl_hook): pauses AXI ch0 via 0xede2(0) before 0x15f7c axi_hdr().
  4. Universal FRL AVI forwarding (trampoline frl_avi_sync): auto-detects both DP 1.3+ (Ver/Len at 0x47:0xF0..F1 -> PB1..5
     at 0xF2..F6) and standard DP 1.2 PB1-first (PB1..5 at 0x47:0xF0..F4), forwarding BT.2020/BT.709 + Q=1/Q=2 live into
     HDMI 2.1 FRL regs 0x31:0x70..0x79; falls back to untouched stock 0x1cdb6 when DP AVI is absent.
  5. FRL 4L6 -> 4L8 (32 Gbps) headroom upgrade (asm 0x13440 -> frl_mode3_bump): when bandwidth <= 24 Gbps (e.g. 4K60 10b RGB
     = 22.28 Gbps) and the TV supports >= 4L8 (sink_max_frl >= 4), trains FRL 4L8 (32 Gbps, +44% link/blanking margin);
     safely keeps 4L6 (24 Gbps) on 24 Gbps-only TVs.
  6. Genuine FRL SPD InfoFrame (0x83) forwarding (trampoline frl_spd_sync): forwards DP SPD (e.g. "Google" / "Google Pixel TV",
     SDI=0x01) into AXI ch0 Slot 2 (0x840) and sets active slot count reg(0x68,0x41) = 3; leaves slot count at 2 if no SPD.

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
TRAMP_MAX_LEN = 0x3AFF0 - TRAMP_FILE  # 1008 bytes before App CRC at 0x3AFF0

EXPECTED_STOCK_APP_CRC = 0xEFE2FF80
EXPECTED_STOCK_CFG_CRC = 0x590B51E9


def find_llvm_tool(name: str, ndk_bin: str | None) -> str:
    if ndk_bin:
        p = os.path.join(ndk_bin, name)
        if os.path.isfile(p):
            return p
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
.globl frl_spd_sync
.globl axi_hdr_tail_hook
.globl state23_frl_hook
.globl frl_mode3_bump

/* ============================================================================
 * 1. frl_avi_sync: Universal DP AVI -> HDMI 2.1 FRL AVI (0x31:0x70..0x79)
 *    Auto-detects DP 1.3+ (DB0=2..4, DB1=0x0D -> PB1..5 at 0xF2..F6) vs
 *    standard DP 1.2 PB1-first (PB1..5 directly at 0xF0..F4).
 *    Falls back to untouched stock 0x1cdb6(0x40023d0) when DP AVI is absent.
 * ============================================================================ */
frl_avi_sync:
    addi sp, sp, -32
    sw   ra, 28(sp)
    sw   s0, 24(sp)
    sw   s1, 20(sp)
    sw   s2, 16(sp)
    sw   s3, 12(sp)
    sw   s4, 8(sp)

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
    /* Clear AVI changed status bit 3 (0x08) */
    li   a0, 0x47
    li   a1, 0x46
    li   a2, 0x08
    jal  ra, reg_write

    /* Auto-detect AVI base: 0xF2 if (0x47:0xF0 in 2..4 && 0x47:0xF1 == 0x0D), else 0xF0 */
    li   s4, 0xF0
    li   a0, 0x47
    li   a1, 0xF0
    jal  ra, reg_read
    andi a0, a0, 0xFF
    addi t0, a0, -2
    li   t1, 2
    bltu t1, t0, .Lavi_hdr
    li   a0, 0x47
    li   a1, 0xF1
    jal  ra, reg_read
    andi a0, a0, 0xFF
    li   t0, 0x0D
    bne  a0, t0, .Lavi_hdr
    li   s4, 0xF2

.Lavi_hdr:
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

    li   s0, 0x91          /* running sum = 0x82 + 0x02 + 0x0D */
    li   s1, 0
    lui  s2, 0x4002
    lw   s3, 0x3d4(s2)     /* output color format Y[1:0] */
    andi s3, s3, 3
    slli s3, s3, 5

.Lavi_loop:
    li   a0, 0x47
    add  a1, s4, s1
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
    lbu  a2, 0x533(s2)     /* fallback VIC if PB4 == 0 */

.Lwrite_pb:
    add  s0, s0, a2
    andi s0, s0, 0xFF
    li   a0, 0x31
    addi a1, s1, 0x75
    jal  ra, reg_write

    addi s1, s1, 1
    li   t0, 5
    blt  s1, t0, .Lavi_loop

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
    lw   s4, 8(sp)
    addi sp, sp, 32
    ret

/* ============================================================================
 * 2. frl_spd_sync: Forward DP SPD InfoFrame (0x83) -> AXI ch0 Slot 2 (0x840)
 *    Returns a0 = 1 if SPD written to Slot 2, 0 if no DP SPD present.
 * ============================================================================ */
frl_spd_sync:
    addi sp, sp, -64
    sw   ra, 60(sp)
    sw   s0, 56(sp)
    sw   s1, 52(sp)
    sw   s2, 48(sp)
    sw   s3, 44(sp)

    /* Check DP SPD/VSIF present (0x47:0x45 bit 1) AND HB1 == 0x83 (SPD) */
    li   a0, 0x47
    li   a1, 0x45
    jal  ra, reg_read
    andi a0, a0, 0x02
    beqz a0, .Lspd_none

    li   a0, 0x47
    li   a1, 0x2E
    jal  ra, reg_read
    andi a0, a0, 0xFF
    li   t0, 0x83
    bne  a0, t0, .Lspd_none

    /* Clear SPD/VSIF changed IRQ bit 4 (0x10) */
    li   a0, 0x47
    li   a1, 0x46
    li   a2, 0x10
    jal  ra, reg_write

    /* Auto-detect payload start: 0x69 if DP 1.3+ (0x47:0x57 == 0x4C) or Ver=1,Len=25 at 0x67..68; else 0x67 */
    li   s2, 0x67
    li   a0, 0x47
    li   a1, 0x57
    jal  ra, reg_read
    andi a0, a0, 0xFF
    li   t0, 0x4C
    beq  a0, t0, .Lspd_dp13

    li   a0, 0x47
    li   a1, 0x67
    jal  ra, reg_read
    andi a0, a0, 0xFF
    li   t0, 1
    bne  a0, t0, .Lspd_build
    li   a0, 0x47
    li   a1, 0x68
    jal  ra, reg_read
    andi a0, a0, 0xFF
    li   t0, 0x19
    bne  a0, t0, .Lspd_build

.Lspd_dp13:
    li   s2, 0x69

.Lspd_build:
    /* Build 32-byte HDMI SPD packet at sp+0..sp+31: HB0=0x83, HB1=0x01, HB2=0x19, pad=0 */
    li   t0, 0x83
    sb   t0, 0(sp)
    li   t0, 0x01
    sb   t0, 1(sp)
    li   t0, 0x19
    sb   t0, 2(sp)
    sb   zero, 3(sp)
    sb   zero, 30(sp)
    sb   zero, 31(sp)

    li   s0, 0x9D          /* running sum = 0x83 + 0x01 + 0x19 */
    li   s1, 0
    addi s3, sp, 5

.Lspd_loop:
    li   a0, 0x47
    add  a1, s2, s1
    jal  ra, reg_read
    andi a0, a0, 0xFF
    add  s0, s0, a0
    andi s0, s0, 0xFF
    add  t0, s3, s1
    sb   a0, 0(t0)
    addi s1, s1, 1
    li   t0, 25
    blt  s1, t0, .Lspd_loop

    neg  s0, s0
    andi s0, s0, 0xFF
    sb   s0, 4(sp)

    /* Copy 8 words (32 bytes) to AXI ch0 Slot 2 (offset 0x840) */
    mv   a0, sp
    li   a1, 8
    li   a2, 0
    li   a3, 2
    jal  ra, ee08_fn
    li   a0, 1
    j    .Lspd_ret

.Lspd_none:
    li   a0, 0

.Lspd_ret:
    lw   ra, 60(sp)
    lw   s0, 56(sp)
    lw   s1, 52(sp)
    lw   s2, 48(sp)
    lw   s3, 44(sp)
    addi sp, sp, 64
    ret

/* ============================================================================
 * 3. axi_hdr_tail_hook: Replaces tail jump `j 0xed42` at 0x16048 (a0=0, a1=1).
 *    Writes Slot 2 SPD while AXI ch0 is still paused, enables AXI ch0 via ed42,
 *    bumps slot count 0x68:0x41 -> 3 if SPD active, then syncs FRL AVI.
 * ============================================================================ */
axi_hdr_tail_hook:
    addi sp, sp, -16
    sw   ra, 12(sp)
    sw   s0, 8(sp)

    jal  ra, frl_spd_sync
    mv   s0, a0

    li   a0, 0
    li   a1, 1
    jal  ra, ed42_fn

    beqz s0, .Ltail_avi
    lui  t0, 0x4000
    li   t1, 3
    sb   t1, 0x464(t0)
    li   a0, 0x68
    li   a1, 0x41
    li   a2, 3
    jal  ra, reg_write

.Ltail_avi:
    jal  ra, frl_avi_sync

    lw   ra, 12(sp)
    lw   s0, 8(sp)
    addi sp, sp, 16
    ret

/* ============================================================================
 * 4. state23_frl_hook: Polls live HDR, AVI, and SPD updates in steady-state FRL.
 * ============================================================================ */
state23_frl_hook:
    addi sp, sp, -16
    sw   ra, 12(sp)

    /* Poll HDR DRM update */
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
    beqz a0, .Lchk_spd
    li   a0, 0x47
    li   a1, 0x45
    jal  ra, reg_read
    andi a0, a0, 0x04
    beqz a0, .Lchk_spd
    jal  ra, frl_avi_sync

.Lchk_spd:
    li   a0, 0x47
    li   a1, 0x46
    jal  ra, reg_read
    andi a0, a0, 0x10
    beqz a0, .Lhook_ret
    jal  ra, frl_spd_sync
    beqz a0, .Lhook_ret
    lui  t0, 0x4000
    li   t1, 3
    sb   t1, 0x464(t0)
    li   a0, 0x68
    li   a1, 0x41
    li   a2, 3
    jal  ra, reg_write

.Lhook_ret:
    lw   ra, 12(sp)
    addi sp, sp, 16
    j    ret_16740

/* ============================================================================
 * 5. frl_mode3_bump: Hooked at 0x13440 inside select_frl_mode(0x131c2).
 *    On entry: a5 = 24000, s0 = required bw, s2 = 0x4001db0 (sink_max_frl in 0xd(s2)[3:0]).
 *    If s0 <= 24000 and sink_max_frl >= 4, upgrades 4L6 (mode 3) -> 4L8 (mode 4, 32 Gbps).
 * ============================================================================ */
frl_mode3_bump:
    bltu a5, s0, .Lfrl_gt_24g
    lbu  a4, 0xd(s2)
    andi a4, a4, 0x0F
    li   a0, 3
    li   a5, 4
    bltu a4, a5, .Lfrl_ret
    li   a0, 4
.Lfrl_ret:
    j    ret_13218
.Lfrl_gt_24g:
    j    cont_13446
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

EXPECTED_EXT_TARGETS = {
    "reg_write": 0x05212,
    "reg_read": 0x05248,
    "ed42_fn": 0x0ED42,
    "ede2_fn": 0x0EDE2,
    "ee08_fn": 0x0EE08,
    "axi_hdr_fn": 0x15F7C,
    "orig_frl_avi": 0x1CDB6,
    "ret_16740": 0x16740,
    "ret_13218": 0x13218,
    "cont_13446": 0x13446,
}


def main():
    ap = argparse.ArgumentParser(description="Patch Hagibis SWC10 CS5563 V20.00.41.01 -> V20.00.41.04")
    ap.add_argument("stock_bin", help="Path to stock CS5563_65_69_V20.00.41.01_804101_SW2SHORT.bin")
    ap.add_argument("out_bin", help="Output path for patched V20.00.41.04 .bin")
    ap.add_argument("--llvm-bin", help="Directory containing clang, ld.lld, llvm-objcopy, llvm-objdump")
    ap.add_argument("--dump-asm", action="store_true", help="Print linked trampoline disassembly")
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
    assert all(b == 0 for b in p[TRAMP_FILE : TRAMP_FILE + TRAMP_MAX_LEN]), "Trampoline region not zero!"

    ld_lines = [f"{name} = 0x{addr:05x};" for name, addr in EXPECTED_EXT_TARGETS.items()]
    ld_script = "\n".join(ld_lines) + f"""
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
            if len(parts) >= 5 and parts[-1] in ("frl_avi_sync", "frl_spd_sync", "axi_hdr_tail_hook", "state23_frl_hook", "frl_mode3_bump"):
                syms[parts[-1]] = int(parts[0], 16)
        disasm = subprocess.check_output([objdump, "-d", elf_path], text=True)
        if args.dump_asm:
            print(disasm)

        # Automated jump-target safety audit: verify EVERY external call/jump hits exact expected address!
        tramp_bytes = open(bin_path, "rb").read()
        assert len(tramp_bytes) <= TRAMP_MAX_LEN, f"Trampoline too big: {len(tramp_bytes)} > {TRAMP_MAX_LEN}"
        valid_targets = set(EXPECTED_EXT_TARGETS.values())
        for ln in disasm.splitlines():
            m = re.search(r"\b(?:jal|j)\s+(?:ra,\s*)?0x([0-9a-f]+)\b", ln)
            if m:
                tgt = int(m.group(1), 16)
                if not (TRAMP_ASM <= tgt < TRAMP_ASM + len(tramp_bytes)):
                    assert tgt in valid_targets, f"UNEXPECTED EXTERNAL JUMP TARGET 0x{tgt:x} in: {ln}"

    # Apply all patches with exact original-byte assertions
    # Patch 1: AXI slot counter cap (0x0ED94)
    assert p[0x18000 + 0x0ED94 : 0x18000 + 0x0ED96] == bytes.fromhex("0507")
    p[0x18000 + 0x0ED94 : 0x18000 + 0x0ED96] = bytes.fromhex("0947")

    # Patch 2: Steady-state FRL polling in state 23 (0x16706..0x16719)
    assert p[0x18000 + 0x16706 : 0x18000 + 0x1671A] == bytes.fromhex("dd47630cf702b727000403c7d7dbbd4763f6e716")
    p[0x18000 + 0x16706 : 0x18000 + 0x1671A] = PATCH2_BYTES

    # Trampoline payload at 0x22C00
    p[TRAMP_FILE : TRAMP_FILE + len(tramp_bytes)] = tramp_bytes

    # Hook 1: axi_hdr tail -> axi_hdr_tail_hook (0x16048)
    assert p[0x18000 + 0x16048 : 0x18000 + 0x1604C] == bytes.fromhex("6f80bfcf")
    p[0x18000 + 0x16048 : 0x18000 + 0x1604C] = enc_jal(0, 0x16048, syms["axi_hdr_tail_hook"])

    # Hook 2: FRL startup AVI -> frl_avi_sync (0x19A7E)
    assert p[0x18000 + 0x19A7E : 0x18000 + 0x19A82] == bytes.fromhex("ef308033")
    p[0x18000 + 0x19A7E : 0x18000 + 0x19A82] = enc_jal(1, 0x19A7E, syms["frl_avi_sync"])

    # Hook 3: state 23 FRL loop -> state23_frl_hook (0x1671A)
    assert p[0x18000 + 0x1671A : 0x18000 + 0x1671E] == bytes.fromhex("93056004")
    p[0x18000 + 0x1671A : 0x18000 + 0x1671E] = enc_jal(0, 0x1671A, syms["state23_frl_hook"])

    # Hook 4: select_frl_mode 4L6 -> 4L8 bump when TV supports >= 4L8 (0x13440..0x13445: li a0,3; bgeu a5,s0,0x13218)
    assert p[0x18000 + 0x13440 : 0x18000 + 0x13446] == bytes.fromhex("0d45e3fb87dc")
    p[0x18000 + 0x13440 : 0x18000 + 0x13446] = enc_jal(0, 0x13440, syms["frl_mode3_bump"]) + bytes.fromhex("0100")

    # Bump version 0x804101 -> 0x804104 (V20.00.41.04)
    assert p[0x3B671] == 0x01
    p[0x3B671] = 0x04

    # Recompute CRCs
    struct.pack_into("<I", p, 0x3AFF0, appcrc(p[0x1C000:0x3AFF0]))
    struct.pack_into("<I", p, 0x3BFFC, jamcrc(p[0x3B000:0x3BFFC]))

    # Final verification of all 4 partition CRCs
    assert struct.unpack_from("<I", p, 0x0BFFC)[0] == jamcrc(p[:0x0BFFC])
    assert struct.unpack_from("<I", p, 0x1BFFC)[0] == jamcrc(p[0x18000:0x1BFFC])
    assert struct.unpack_from("<I", p, 0x3AFF0)[0] == appcrc(p[0x1C000:0x3AFF0])
    assert struct.unpack_from("<I", p, 0x3BFFC)[0] == jamcrc(p[0x3B000:0x3BFFC])

    open(args.out_bin, "wb").write(p)
    print(f"[OK] Wrote patched V20.00.41.04_804104 ({len(p)} bytes, tramp={len(tramp_bytes)}/{TRAMP_MAX_LEN}B, all jump targets & 4 CRCs valid) -> {args.out_bin}")
    print("     Symbols:", {k: hex(v) for k, v in syms.items()})


if __name__ == "__main__":
    main()
