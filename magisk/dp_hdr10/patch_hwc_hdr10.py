#!/usr/bin/env python3
"""
Binary patcher for Pixel 8 (shiba) /vendor/lib64/libexynosdisplay.so
Unlocks true native BT.2020 HDR10 PQ (ColorMode::BT2100_PQ + HAL_HDR_HDR10)
and BT.2020 HLG (ColorMode::BT2100_HLG + HAL_HDR_HLG)
on External DisplayPort ONLY (internal display is untouched), dynamically
gated by the connected TV's real EDID HDR bitmask (vendor.display.dp_hdr_mask:
bit 0 = HDR10, bit 1 = HLG, 0 = SDR-only TV -> automatic HDR->SDR tone-mapping).

Usage:
    python3 patch_hwc_hdr10.py <stock_libexynosdisplay.so> <patched_libexynosdisplay.so>

Target builds (auto-detected by RX PT_LOAD filesz):
  - Android 17 CP3A.261005.005 (shiba, RX PT_LOAD vaddr=0x84000 filesz=0x1329a0)
  - Android 17 CP4A.261205.008.B2 (shiba, RX PT_LOAD vaddr=0x84000 filesz=0x12fc30)
"""
import os
import re
import struct
import subprocess
import sys
import tempfile

PROFILES = {
    0x1329A0: {
        "name": "CP3A.261005.005",
        "rx_new_sz": 0x132E00,
        "c1": 0x1B69A0, "c1_end": 0x1B6A00,
        "c2": 0x1B6A00, "c2_end": 0x1B6A90,
        "c3": 0x1B6A90, "c3_end": 0x1B6B60,
        "c4": 0x1B6B60, "c4_end": 0x1B6BD0,
        "c5": 0x1B6BD0, "c5_end": 0x1B6C10,
        "c6": 0x1B6C10, "c6_end": 0x1B6C50,
        "helper": 0x1B6C60, "prop_str": 0x1B6C80,
        "plt_prop_get_int32": 0x1AF998,
        "plt_cm_get_render_intents": 0x1B5578,
        "plt_cm_set_cm_intent": 0x1B5590,
        "plt_cm_set_cm": 0x1B5560,
        "hdr_fallthrough": 0xBAB78, "hdr_fallthrough_dst": 0xBABAC,
        "hdr_count_hook": 0xBABD4, "hdr_count_ret": 0xBABD8,
        "hdr_fill_hook": 0xBAB84, "hdr_fill_ok": 0xBAB60, "hdr_fill_err": 0xBABA4,
        "ext_get_cm_hook": 0x17C394,
        "ext_get_ri_hook": 0x17C3B4,
        "ext_set_cm_ri_hook": 0x17C3C4,
        "ext_set_cm_hook": 0x17C3A4,
        "ext_hdr_exc": 0x10BEF0,
        "meta_tbz": 0xCB40C,
    },
    0x12FC30: {
        "name": "CP4A.261205.008.B2",
        "rx_new_sz": 0x130000,
        "rw_vaddr": 0x1C0000, "rw_old_memsz": 0x33700, "rw_new_memsz": 0x33710,
        "g_ext_cm": 0x1F3700,
        "c1": 0x1B3C30, "c1_end": 0x1B3C7C,
        "c2": 0x1B3C7C, "c2_end": 0x1B3CFC,
        "c3": 0x1B3CFC, "c3_end": 0x1B3DA0,
        "c4": 0x1B3DA0, "c4_end": 0x1B3E00,
        "c5": 0x1B3E00, "c5_end": 0x1B3E54,
        "c6": 0x1B3E54, "c6_end": 0x1B3E80,
        "helper": 0x1B3E80, "prop_str": 0x1B3EA0,
        "gamut_str": 0x1B3EBC,
        "gamut_helper": 0x1B3ED8, "gamut_helper_end": 0x1B3EF0,
        "c7": 0x1B3EF0, "c7_end": 0x1B3FA8,
        "c8_check": 0x1B3FA8, "c8_log": 0x1B3FDC, "c8_end": 0x1B4000,
        "plt_prop_get_int32": 0x1ACC10,
        "plt_cm_get_render_intents": 0x1B2808,
        "plt_cm_set_cm_intent": 0x1B2820,
        "plt_cm_set_cm": 0x1B27F0,
        "hdr_fallthrough": 0xBA938, "hdr_fallthrough_dst": 0xBA96C,
        "hdr_count_hook": 0xBA994, "hdr_count_ret": 0xBA998,
        "hdr_fill_hook": 0xBA944, "hdr_fill_ok": 0xBA920, "hdr_fill_err": 0xBA964,
        "ext_get_cm_hook": 0x17A914,
        "ext_get_ri_hook": 0x17A934,
        "ext_set_cm_ri_hook": 0x17A944,
        "ext_set_cm_hook": 0x17A924,
        "get_ct_prop_hook": 0x0B6B14,
        "cm_cmp_hook": 0x16E884, "cm_skip_dst": 0x16E8C8, "cm_log_hook": 0x16E8AC,
        "ext_hdr_exc": 0x10AAC0,
        "meta_tbz": 0xCB2FC,
    },
}


def asm_at(code: str) -> bytes:
    with tempfile.NamedTemporaryFile(suffix=".s", mode="w", delete=False) as f:
        f.write(".text\n" + code + "\n")
        s_path = f.name
    obj = s_path + ".o"
    try:
        subprocess.check_call(["clang", "--target=aarch64-linux-gnu", "-c", s_path, "-o", obj])
        out = subprocess.check_output(["objdump", "-d", obj]).decode()
        words = []
        for line in out.splitlines():
            m = re.match(r"^\s*[0-9a-f]+:\s+([0-9a-f]{8})\s", line)
            if m:
                words.append(int(m.group(1), 16).to_bytes(4, "little"))
        return b"".join(words)
    finally:
        for p in (s_path, obj):
            if os.path.exists(p):
                os.unlink(p)


def b_insn(src: int, dst: int) -> bytes:
    diff = dst - src
    assert diff % 4 == 0
    imm26 = (diff >> 2) & 0x03FFFFFF
    return (0x14000000 | imm26).to_bytes(4, "little")


def bl_insn(src: int, dst: int) -> bytes:
    diff = dst - src
    assert diff % 4 == 0
    imm26 = (diff >> 2) & 0x03FFFFFF
    return (0x94000000 | imm26).to_bytes(4, "little")


def bcond_insn(src: int, dst: int, cond: int) -> bytes:
    diff = dst - src
    assert diff % 4 == 0
    imm19 = diff >> 2
    assert -(1 << 18) <= imm19 < (1 << 18), f"B.cond out of range: {diff}"
    return (0x54000000 | ((imm19 & 0x7FFFF) << 5) | (cond & 0xF)).to_bytes(4, "little")


def adrp_insn(src_pc: int, target_va: int, rd: int) -> bytes:
    page_diff = ((target_va & ~0xFFF) - (src_pc & ~0xFFF)) >> 12
    assert -(1 << 20) <= page_diff < (1 << 20)
    imm = page_diff & 0x1FFFFF
    immlo = imm & 0x3
    immhi = (imm >> 2) & 0x7FFFF
    word = 0x90000000 | (immlo << 29) | (immhi << 5) | (rd & 0x1F)
    return word.to_bytes(4, "little")


def adr_insn(src_pc: int, target_va: int, rd: int) -> bytes:
    diff = target_va - src_pc
    assert -(1 << 20) <= diff < (1 << 20)
    imm = diff & 0x1FFFFF
    immlo = imm & 0x3
    immhi = (imm >> 2) & 0x7FFFF
    word = 0x10000000 | (immlo << 29) | (immhi << 5) | (rd & 0x1F)
    return word.to_bytes(4, "little")


def main() -> None:
    if len(sys.argv) != 3:
        print(f"Usage: {sys.argv[0]} <stock_libexynosdisplay.so> <patched_libexynosdisplay.so>")
        sys.exit(1)

    src_path, dst_path = sys.argv[1], sys.argv[2]
    with open(src_path, "rb") as f:
        data = bytearray(f.read())

    # 0. Auto-detect build profile from RX PT_LOAD (vaddr=0x84000) and bump filesz/memsz into page slack
    e_phoff = struct.unpack_from("<Q", data, 32)[0]
    e_phentsize, e_phnum = struct.unpack_from("<HH", data, 54)
    p = None
    for i in range(e_phnum):
        off = e_phoff + i * e_phentsize
        p_type, _flags, _off, p_vaddr, _paddr, p_filesz, p_memsz, _align = struct.unpack_from(
            "<IIQQQQQQ", data, off
        )
        if p_type == 1 and p_vaddr == 0x84000:
            if p_filesz != p_memsz or p_filesz not in PROFILES:
                raise RuntimeError(
                    f"Unexpected RX PT_LOAD size 0x{p_filesz:x}/0x{p_memsz:x} — supported: {[hex(k) for k in PROFILES]}"
                )
            p = PROFILES[p_filesz]
            struct.pack_into("<QQ", data, off + 32, p["rx_new_sz"], p["rx_new_sz"])
            print(f"Detected {p['name']}; bumped RX PT_LOAD filesz/memsz -> 0x{p['rx_new_sz']:x}")
    assert p is not None, "RX PT_LOAD segment at 0x84000 not found"

    has_gamut = "g_ext_cm" in p
    if has_gamut:
        bumped_bss = False
        for i in range(e_phnum):
            off = e_phoff + i * e_phentsize
            p_type, _flags, _off, p_vaddr, _paddr, _p_filesz, p_memsz, _align = struct.unpack_from(
                "<IIQQQQQQ", data, off
            )
            if p_type == 1 and p_vaddr == p["rw_vaddr"]:
                assert p_memsz == p["rw_old_memsz"], f"Unexpected RW memsz 0x{p_memsz:x}"
                struct.pack_into("<Q", data, off + 40, p["rw_new_memsz"])
                bumped_bss = True
                print(f"Bumped RW PT_LOAD memsz 0x{p_memsz:x} -> 0x{p['rw_new_memsz']:x} for g_ext_cm @ 0x{p['g_ext_cm']:x}")
        assert bumped_bss, "RW PT_LOAD segment for g_ext_cm not found"

    # Helper: get_dp_hdr_mask() -> w0 = property_get_int32("vendor.display.dp_hdr_mask", 3) & 3
    # bit 0 = HDR10 PQ, bit 1 = HLG, 0 = SDR-only TV (forces automatic SurfaceFlinger HDR->SDR tone-mapping!)
    HELPER_ADDR = p["helper"]
    PROP_STR_ADDR = p["prop_str"]
    prop_bytes = b"vendor.display.dp_hdr_mask\x00"
    cave_end = p["c8_end"] if "c8_end" in p else (p["gamut_helper_end"] if "gamut_helper_end" in p else (p["c7_end"] if has_gamut else (PROP_STR_ADDR + len(prop_bytes))))
    assert all(b == 0 for b in data[p["c1"] : cave_end]), "Code cave region is not zero!"
    data[PROP_STR_ADDR : PROP_STR_ADDR + len(prop_bytes)] = prop_bytes

    helper = bytearray(
        asm_at(
            """
            stp x29, x30, [sp, #-16]!
            adr x0, .+28
            mov w1, #3
            nop
            and w0, w0, #3
            ldp x29, x30, [sp], #16
            ret
            """
        )
    )
    assert (HELPER_ADDR + 4 + 28) == PROP_STR_ADDR
    helper[12:16] = bl_insn(HELPER_ADDR + 12, p["plt_prop_get_int32"])
    assert HELPER_ADDR + len(helper) <= PROP_STR_ADDR
    data[HELPER_ADDR : HELPER_ADDR + len(helper)] = helper

    # 1. ExynosDisplay::getHdrCapabilities
    # Fall through when external DP updateHdrCapabilities() returns non-zero;
    # dynamically report [HAL_HDR_HDR10(2), HAL_HDR_HLG(3)] based on vendor.display.dp_hdr_mask (0 -> 0 types!)
    ft = p["hdr_fallthrough"]
    data[ft : ft + 12] = (
        (0xD503201F).to_bytes(4, "little")
        + (0x2A1F03E0).to_bytes(4, "little")
        + b_insn(ft + 8, p["hdr_fallthrough_dst"])
    )
    data[p["hdr_count_hook"] : p["hdr_count_hook"] + 4] = b_insn(p["hdr_count_hook"], p["c1"])
    data[p["hdr_fill_hook"] : p["hdr_fill_hook"] + 4] = b_insn(p["hdr_fill_hook"], p["c2"])

    # c1: count query (outTypes == NULL)
    c1 = bytearray(
        asm_at(
            """
            cbnz w8, 1f
            nop
            cbz w0, 2f
            movz w8, #0x447a, lsl #16
            str w8, [x23]
            str w8, [x22]
            movz w8, #0xd70a
            movk w8, #0x3ba3, lsl #16
            str w8, [x21]
            and w8, w0, #1
            lsr w9, w0, #1
            add w8, w8, w9
            mov w0, wzr
            b 1f
        2:
            mov w8, wzr
            mov w0, wzr
        1:
            str w8, [x19]
            nop
            """
        )
    )
    c1[4:8] = bl_insn(p["c1"] + 4, HELPER_ADDR)
    c1[-4:] = b_insn(p["c1"] + len(c1) - 4, p["hdr_count_ret"])
    assert p["c1"] + len(c1) <= p["c1_end"]
    data[p["c1"] : p["c1"] + len(c1)] = c1

    # c2: fill outTypes[] (outTypes != NULL) when x5 == 0 (External Display)
    c2 = bytearray(
        asm_at(
            """
            cbnz x5, 9f
            stp x4, x5, [sp, #-16]!
            nop
            ldp x4, x5, [sp], #16
            and w10, w0, #1
            lsr w11, w0, #1
            add w10, w10, w11
            cbz w10, 9f
            cmp w4, w10
            b.lo 9f
            movz w8, #0x447a, lsl #16
            str w8, [x23]
            str w8, [x22]
            movz w8, #0xd70a
            movk w8, #0x3ba3, lsl #16
            str w8, [x21]
            mov x9, xzr
            tbz w0, #0, 1f
            mov w8, #2
            str w8, [x20, x9, lsl #2]
            add x9, x9, #1
        1:
            tbz w0, #1, 2f
            mov w8, #3
            str w8, [x20, x9, lsl #2]
            add x9, x9, #1
        2:
            str w9, [x19]
            nop
        9:
            nop
            """
        )
    )
    c2[8:12] = bl_insn(p["c2"] + 8, HELPER_ADDR)
    c2[-8:-4] = b_insn(p["c2"] + len(c2) - 8, p["hdr_fill_ok"])
    c2[-4:] = b_insn(p["c2"] + len(c2) - 4, p["hdr_fill_err"])
    assert p["c2"] + len(c2) <= p["c2_end"]
    data[p["c2"] : p["c2"] + len(c2)] = c2

    # 2. gs101::ExynosExternalDisplayModule::getColorModes:
    #    dynamically expose [NATIVE(0), SRGB(7), DISPLAY_P3(9)] + optional BT2100_PQ(11) & BT2100_HLG(12)
    data[p["ext_get_cm_hook"] : p["ext_get_cm_hook"] + 4] = b_insn(p["ext_get_cm_hook"], p["c3"])
    c3 = bytearray(
        asm_at(
            """
            cbz x1, 8f
            stp x29, x30, [sp, #-32]!
            stp x1, x2, [sp, #16]
            nop
            mov w9, w0
            ldp x1, x2, [sp, #16]
            and w10, w9, #1
            lsr w11, w9, #1
            add w10, w10, w11
            add w10, w10, #3
            cbnz x2, 1f
            str w10, [x1]
            mov w0, wzr
            ldp x29, x30, [sp], #32
            ret
        1:
            ldr w8, [x1]
            cmp w8, w10
            b.lo 7f
            str wzr, [x2, #0]
            mov w8, #7
            str w8, [x2, #4]
            mov w8, #9
            str w8, [x2, #8]
            mov x11, #3
            tbz w9, #0, 2f
            mov w8, #11
            str w8, [x2, x11, lsl #2]
            add x11, x11, #1
        2:
            tbz w9, #1, 3f
            mov w8, #12
            str w8, [x2, x11, lsl #2]
            add x11, x11, #1
        3:
            str w10, [x1]
            mov w0, wzr
            ldp x29, x30, [sp], #32
            ret
        7:
            mov w0, #4
            ldp x29, x30, [sp], #32
            ret
        8:
            mov w0, #4
            ret
            """
        )
    )
    c3[12:16] = bl_insn(p["c3"] + 12, HELPER_ADDR)
    assert p["c3"] + len(c3) <= p["c3_end"]
    data[p["c3"] : p["c3"] + len(c3)] = c3

    # 3. gs101::ExynosExternalDisplayModule::getRenderIntents:
    #    return [COLORIMETRIC(0)] for BT2100_PQ(11) and BT2100_HLG(12)
    data[p["ext_get_ri_hook"] : p["ext_get_ri_hook"] + 4] = b_insn(p["ext_get_ri_hook"], p["c4"])
    c4 = bytearray(
        asm_at(
            """
            cmp w1, #11
            b.eq 0f
            cmp w1, #12
            b.ne 3f
        0:
            cbz x2, 2f
            cbnz x3, 1f
            mov w8, #1
            str w8, [x2]
            mov w0, wzr
            ret
        1:
            ldr w8, [x2]
            cmp w8, #1
            b.lo 2f
            str wzr, [x3]
            mov w8, #1
            str w8, [x2]
            mov w0, wzr
            ret
        2:
            mov w0, #4
            ret
        3:
            mov w8, #0xe9d0
            ldr x0, [x0, x8]
            nop
            """
        )
    )
    c4[-4:] = b_insn(p["c4"] + len(c4) - 4, p["plt_cm_get_render_intents"])
    assert p["c4"] + len(c4) <= p["c4_end"]
    data[p["c4"] : p["c4"] + len(c4)] = c4

    # 4. gs101::ExynosExternalDisplayModule::setColorModeWithRenderIntent:
    #    save raw requested external colorMode -> g_ext_cm (when supported), map BT2100_PQ(11)/HLG(12) -> NATIVE(0),
    #    and optionally map SDR modes SRGB(7) & DISPLAY_P3(9) -> NATIVE(0) when vendor.display.dp_hdr_gamut bit 3 (8)
    #    is set (clean 1:1 SDR bypass + prevents Tensor G3 10-bit DISPLAY_P3 exynos_dither_update solarization!).
    data[p["ext_set_cm_ri_hook"] : p["ext_set_cm_ri_hook"] + 4] = b_insn(p["ext_set_cm_ri_hook"], p["c5"])
    if has_gamut and "gamut_helper" in p:
        g_off = p["g_ext_cm"] & 0xFFF
        c5 = bytearray(
            asm_at(
                f"""
                nop
                str w1, [x9, #{g_off}]
                cbz w1, 1f
                cmp w1, #11
                b.eq 0f
                cmp w1, #12
                b.eq 0f
                stp x29, x30, [sp, #-48]!
                stp x0, x1, [sp, #16]
                str x2, [sp, #32]
                nop
                mov w9, w0
                ldr x2, [sp, #32]
                ldp x0, x1, [sp, #16]
                ldp x29, x30, [sp], #48
                tbz w9, #3, 1f
            0:
                mov w1, wzr
                mov w2, wzr
            1:
                mov w8, #0xe9d0
                ldr x0, [x0, x8]
                nop
                """
            )
        )
        c5[0:4] = adrp_insn(p["c5"], p["g_ext_cm"], 9)
        assert c5[40:44] == (0xD503201F).to_bytes(4, "little")
        c5[40:44] = bl_insn(p["c5"] + 40, p["gamut_helper"])
    elif has_gamut:
        g_off = p["g_ext_cm"] & 0xFFF
        c5 = bytearray(
            asm_at(
                f"""
                nop
                str w1, [x9, #{g_off}]
                cmp w1, #11
                b.eq 0f
                cmp w1, #12
                b.ne 1f
            0:
                mov w1, wzr
                mov w2, wzr
            1:
                mov w8, #0xe9d0
                ldr x0, [x0, x8]
                nop
                """
            )
        )
        c5[0:4] = adrp_insn(p["c5"], p["g_ext_cm"], 9)
    else:
        c5 = bytearray(
            asm_at(
                """
                cmp w1, #11
                b.eq 0f
                cmp w1, #12
                b.ne 1f
            0:
                mov w1, wzr
                mov w2, wzr
            1:
                mov w8, #0xe9d0
                ldr x0, [x0, x8]
                nop
                """
            )
        )
    c5[-4:] = b_insn(p["c5"] + len(c5) - 4, p["plt_cm_set_cm_intent"])
    assert p["c5"] + len(c5) <= p["c5_end"]
    data[p["c5"] : p["c5"] + len(c5)] = c5

    # 5. gs101::ExynosExternalDisplayModule::setColorMode:
    #    save raw requested external colorMode -> g_ext_cm (when supported), then map BT2100_PQ(11)/HLG(12) -> NATIVE(0)
    data[p["ext_set_cm_hook"] : p["ext_set_cm_hook"] + 4] = b_insn(p["ext_set_cm_hook"], p["c6"])
    if has_gamut:
        g_off = p["g_ext_cm"] & 0xFFF
        c6 = bytearray(
            asm_at(
                f"""
                nop
                str w1, [x9, #{g_off}]
                cmp w1, #11
                b.eq 0f
                cmp w1, #12
                b.ne 1f
            0:
                mov w1, wzr
            1:
                mov w8, #0xe9d0
                ldr x0, [x0, x8]
                nop
                """
            )
        )
        c6[0:4] = adrp_insn(p["c6"], p["g_ext_cm"], 9)
    else:
        c6 = bytearray(
            asm_at(
                """
                cmp w1, #11
                b.eq 0f
                cmp w1, #12
                b.ne 1f
            0:
                mov w1, wzr
            1:
                mov w8, #0xe9d0
                ldr x0, [x0, x8]
                nop
                """
            )
        )
    c6[-4:] = b_insn(p["c6"] + len(c6) - 4, p["plt_cm_set_cm"])
    assert p["c6"] + len(c6) <= p["c6_end"]
    data[p["c6"] : p["c6"] + len(c6)] = c6

    # 6. ExynosDisplay::getClientTargetProperty (live-switchable FP32 GPU HDR gamut conversion):
    #    Reads vendor.display.dp_hdr_gamut on ExternalDisplay ONLY (internal display untouched; default 0 = stock BT.2020):
    #      bits[1:0]: 0=BT.2020 (stock), 1=DCI-P3 PQ/HLG (for VIA VL605 + OLED Native), 2=BT.709 PQ/HLG
    #      bit[2] (4): 0=RGBA_8888 (1), 4=RGBA_1010102 (43)
    if has_gamut:
        gamut_bytes = b"vendor.display.dp_hdr_gamut\x00"
        assert all(b == 0 for b in data[p["gamut_str"] : p["gamut_str"] + len(gamut_bytes)]), "gamut_str region not zero!"
        data[p["gamut_str"] : p["gamut_str"] + len(gamut_bytes)] = gamut_bytes

        g_off = p["g_ext_cm"] & 0xFFF
        c7 = bytearray(
            asm_at(
                f"""
                ldr w8, [x0, #0xc]
                cmp w8, #1
                b.ne default_ret
                stp x29, x30, [sp, #-32]!
                stp x1, x2, [sp, #16]
                nop
                mov w1, wzr
                nop
                ldp x1, x2, [sp, #16]
                ldp x29, x30, [sp], #32
                cbz w0, default_ret
                nop
                ldr w9, [x8, #{g_off}]
                cmp w9, #11
                b.eq is_pq
                cmp w9, #12
                b.eq is_hlg
                tbz w0, #2, default_ret
                mov w8, #1
                movz w9, #0x0881, lsl #16
                b store_ret
            is_pq:
                movz w10, #0x09C0, lsl #16
                b pick_gamut
            is_hlg:
                movz w10, #0x0A00, lsl #16
            pick_gamut:
                and w11, w0, #3
                movz w9, #0x0006, lsl #16
                cmp w11, #1
                b.ne chk_709
                movz w9, #0x000A, lsl #16
                b combine_ds
            chk_709:
                cmp w11, #2
                b.ne combine_ds
                movz w9, #0x0001, lsl #16
            combine_ds:
                orr w9, w10, w9
                mov w8, #1
                mov w10, #43
                tst w0, #4
                csel w8, w10, w8, ne
            store_ret:
                stp w8, w9, [x1]
                cbz x2, ret_ok
                str wzr, [x2]
            ret_ok:
                mov w0, wzr
                ret
            default_ret:
                mov w8, #1
                mov w9, wzr
                b store_ret
                """
            )
        )
        assert p["c7"] + len(c7) <= p["c7_end"]
        assert c7[20:24] == (0xD503201F).to_bytes(4, "little")
        assert c7[28:32] == (0xD503201F).to_bytes(4, "little")
        assert c7[44:48] == (0xD503201F).to_bytes(4, "little")
        c7[20:24] = adr_insn(p["c7"] + 20, p["gamut_str"], 0)
        c7[28:32] = bl_insn(p["c7"] + 28, p["plt_prop_get_int32"])
        c7[44:48] = adrp_insn(p["c7"] + 44, p["g_ext_cm"], 8)
        data[p["c7"] : p["c7"] + len(c7)] = c7

        hook = p["get_ct_prop_hook"]
        assert data[hook - 4 : hook] == (0xD503245F).to_bytes(4, "little"), f"Missing bti c before 0x{hook:x}"
        data[hook : hook + 4] = b_insn(hook, p["c7"])

    # 6b. Helper get_dp_hdr_gamut() -> w0 = property_get_int32("vendor.display.dp_hdr_gamut", 0)
    #     Used by c5 to live-toggle SDR SRGB(7) -> NATIVE(0) bypass via bit 3 (value +8, e.g. 13 = 10b DCI-P3 HDR + 1:1 NATIVE SDR).
    if "gamut_helper" in p:
        gh = bytearray(
            asm_at(
                """
                stp x29, x30, [sp, #-16]!
                nop
                mov w1, wzr
                nop
                ldp x29, x30, [sp], #16
                ret
                """
            )
        )
        assert len(gh) == 24 and p["gamut_helper"] + len(gh) <= p["gamut_helper_end"]
        gh[4:8] = adr_insn(p["gamut_helper"] + 4, p["gamut_str"], 0)
        gh[12:16] = bl_insn(p["gamut_helper"] + 12, p["plt_prop_get_int32"])
        data[p["gamut_helper"] : p["gamut_helper"] + len(gh)] = gh

    # 6c. gs101::ColorManager::setColorModeWithRenderIntent:
    #     On ExternalDisplay (mType == 1), detect changes using raw requested g_ext_cm vs g_ext_cm_prev
    #     so mapping BOTH SRGB(7) -> NATIVE(0) and BT2100_PQ(11)/HLG(12) -> NATIVE(0) STILL triggers
    #     setGeometryChanged(0x4000000) (instant ClientTarget reallocation) and logs the TRUE raw mode
    #     (mode(11)/mode(12)/mode(7)) for zero-latency auto_hdr switching!
    if "cm_cmp_hook" in p:
        g_off = p["g_ext_cm"] & 0xFFF
        gp_off = (p["g_ext_cm"] + 4) & 0xFFF
        cm_cmp = p["cm_cmp_hook"]
        cm_skip = p["cm_skip_dst"]
        cm_log = p["cm_log_hook"]
        assert data[cm_cmp : cm_cmp + 4] == (0x6B14013F).to_bytes(4, "little"), "Unexpected insn at cm_cmp_hook"
        assert data[cm_log : cm_log + 4] == (0x2A1403E5).to_bytes(4, "little"), "Unexpected insn at cm_log_hook"

        c8_chk = bytearray(
            asm_at(
                f"""
                ldr w10, [x8, #0xc]
                cmp w10, #1
                b.ne prim_chk
                nop
                ldr w10, [x12, #{g_off}]
                ldr w11, [x12, #{gp_off}]
                str w10, [x12, #{gp_off}]
                cmp w11, w10
                b.ne do_log
                nop
            do_log:
                nop
            prim_chk:
                cmp w9, w20
                nop
                """
            )
        )
        assert len(c8_chk) == 52 and p["c8_check"] + len(c8_chk) <= p["c8_log"]
        for off in (12, 36, 40, 48):
            assert c8_chk[off : off + 4] == (0xD503201F).to_bytes(4, "little"), f"Expected nop at {off}"
        c8_chk[12:16] = adrp_insn(p["c8_check"] + 12, p["g_ext_cm"], 12)
        c8_chk[36:40] = b_insn(p["c8_check"] + 36, cm_skip)
        c8_chk[40:44] = b_insn(p["c8_check"] + 40, cm_cmp + 8)
        c8_chk[48:52] = b_insn(p["c8_check"] + 48, cm_cmp + 4)
        data[p["c8_check"] : p["c8_check"] + len(c8_chk)] = c8_chk

        c8_lg = bytearray(
            asm_at(
                f"""
                mov w5, w20
                ldr x8, [x21]
                ldr w9, [x8, #0xc]
                cmp w9, #1
                b.ne done_log
                nop
                ldr w5, [x8, #{g_off}]
            done_log:
                nop
                """
            )
        )
        assert len(c8_lg) == 32 and p["c8_log"] + len(c8_lg) <= p["c8_end"]
        for off in (20, 28):
            assert c8_lg[off : off + 4] == (0xD503201F).to_bytes(4, "little"), f"Expected nop at {off}"
        c8_lg[20:24] = adrp_insn(p["c8_log"] + 20, p["g_ext_cm"], 8)
        c8_lg[28:32] = b_insn(p["c8_log"] + 28, cm_log + 4)
        data[p["c8_log"] : p["c8_log"] + len(c8_lg)] = c8_lg

        data[cm_cmp : cm_cmp + 4] = b_insn(cm_cmp, p["c8_check"])
        data[cm_log : cm_log + 4] = b_insn(cm_log, p["c8_log"])

    # 7. ExynosExternalDisplay::getHDRException: force GPU RenderEngine CLIENT composition for HDR layers
    # on External Display so HDR10/HLG video stays 1:1 while SDR UI/subtitles convert cleanly into the active HDR space
    hdr_exc = asm_at(
        """
        bti c
        mov w0, #1
        ret
        """
    )
    data[p["ext_hdr_exc"] : p["ext_hdr_exc"] + len(hdr_exc)] = hdr_exc

    # 8. ExynosLayer::setLayerPerFrameMetadata: always emit HWC2 per-frame HDR10 metadata log
    # (SMPTE 2086 mastering primaries/luminance + CTA-861.3 MaxCLL/MaxFALL; cached by SurfaceFlinger so only fires on change)
    assert struct.unpack_from("<I", data, p["meta_tbz"])[0] == 0x36500128, (
        f"Unexpected instruction at 0x{p['meta_tbz']:x}"
    )
    data[p["meta_tbz"] : p["meta_tbz"] + 4] = (0xD503201F).to_bytes(4, "little")  # nop

    with open(dst_path, "wb") as f:
        f.write(data)
    print(f"Successfully wrote {dst_path}")


if __name__ == "__main__":
    main()
