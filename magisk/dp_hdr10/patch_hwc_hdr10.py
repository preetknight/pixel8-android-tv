#!/usr/bin/env python3
"""
Binary patcher for Pixel 8 (shiba) /vendor/lib64/libexynosdisplay.so
Unlocks true native BT.2020 HDR10 PQ (ColorMode::BT2100_PQ + HAL_HDR_HDR10)
and BT.2020 HLG (ColorMode::BT2100_HLG + HAL_HDR_HLG)
on External DisplayPort ONLY (internal display is untouched).

Usage:
    python3 patch_hwc_hdr10.py <stock_libexynosdisplay.so> <patched_libexynosdisplay.so>

Target build: Android 17 CP3A.261005.005 (shiba, RX PT_LOAD vaddr=0x84000 filesz=0x1329a0)
"""
import os
import re
import struct
import subprocess
import sys
import tempfile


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


def main() -> None:
    if len(sys.argv) != 3:
        print(f"Usage: {sys.argv[0]} <stock_libexynosdisplay.so> <patched_libexynosdisplay.so>")
        sys.exit(1)

    src_path, dst_path = sys.argv[1], sys.argv[2]
    with open(src_path, "rb") as f:
        data = bytearray(f.read())

    # 0. Bump RX PT_LOAD (vaddr=0x84000) filesz/memsz from 0x1329a0 -> 0x132e00 (stays within 0x1b7000 page)
    e_phoff = struct.unpack_from("<Q", data, 32)[0]
    e_phentsize, e_phnum = struct.unpack_from("<HH", data, 54)
    bumped = False
    for i in range(e_phnum):
        off = e_phoff + i * e_phentsize
        p_type, _flags, _off, p_vaddr, _paddr, p_filesz, p_memsz, _align = struct.unpack_from(
            "<IIQQQQQQ", data, off
        )
        if p_type == 1 and p_vaddr == 0x84000:
            if p_filesz != 0x1329A0 or p_memsz != 0x1329A0:
                raise RuntimeError(
                    f"Unexpected RX PT_LOAD size 0x{p_filesz:x}/0x{p_memsz:x} — offsets are specific to CP3A.261005.005"
                )
            struct.pack_into("<QQ", data, off + 32, 0x132E00, 0x132E00)
            bumped = True
            print("Bumped RX PT_LOAD filesz/memsz -> 0x132e00")
    assert bumped, "RX PT_LOAD segment at 0x84000 not found"

    # 1. ExynosDisplay::getHdrCapabilities (0xbaa80)
    # Fall through when external DP updateHdrCapabilities() returns non-zero;
    # report 2 types: HAL_HDR_HDR10 (2) and HAL_HDR_HLG (3)
    # Luminance: max=1000.0, maxAvg=1000.0, min=0.005 nits (only when mHdrTypes is empty, i.e. External Display)
    data[0xBAB78:0xBAB84] = (
        (0xD503201F).to_bytes(4, "little")
        + (0x2A1F03E0).to_bytes(4, "little")
        + b_insn(0xBAB80, 0xBABAC)
    )
    data[0xBABD4:0xBABD8] = b_insn(0xBABD4, 0x1B69A0)
    data[0xBAB84:0xBAB88] = b_insn(0xBAB84, 0x1B69E0)

    c1 = asm_at(
        """
        cbnz w8, 1f
        movz w8, #0x447a, lsl #16
        str w8, [x23]
        str w8, [x22]
        movz w8, #0xd70a
        movk w8, #0x3ba3, lsl #16
        str w8, [x21]
        mov w8, #2
    1:
        str w8, [x19]
        """
    ) + b_insn(0x1B69A0 + 36, 0xBABD8)
    assert len(c1) == 40
    data[0x1B69A0 : 0x1B69A0 + len(c1)] = c1

    c2 = bytearray(
        asm_at(
            """
            cbnz x5, 1f
            cmp w4, #2
            b.lo 1f
            movz w8, #0x447a, lsl #16
            str w8, [x23]
            str w8, [x22]
            movz w8, #0xd70a
            movk w8, #0x3ba3, lsl #16
            str w8, [x21]
            mov w8, #2
            str w8, [x20, #0]
            mov w8, #3
            str w8, [x20, #4]
            mov w8, #2
            str w8, [x19]
            nop
        1:
            nop
            """
        )
    )
    c2[-8:-4] = b_insn(0x1B69E0 + len(c2) - 8, 0xBAB60)
    c2[-4:] = b_insn(0x1B69E0 + len(c2) - 4, 0xBABA4)
    assert 0x1B69E0 + len(c2) <= 0x1B6A30
    data[0x1B69E0 : 0x1B69E0 + len(c2)] = c2

    # 2. gs101::ExynosExternalDisplayModule::getColorModes (0x17c390):
    #    expose [NATIVE(0), SRGB(7), DISPLAY_P3(9), BT2100_PQ(11), BT2100_HLG(12)]
    data[0x17C394:0x17C398] = b_insn(0x17C394, 0x1B6A30)
    c3 = asm_at(
        """
        cbz x1, 2f
        cbnz x2, 1f
        mov w8, #5
        str w8, [x1]
        mov w0, wzr
        ret
    1:
        ldr w8, [x1]
        cmp w8, #5
        b.lo 2f
        str wzr, [x2, #0]
        mov w8, #7
        str w8, [x2, #4]
        mov w8, #9
        str w8, [x2, #8]
        mov w8, #11
        str w8, [x2, #12]
        mov w8, #12
        str w8, [x2, #16]
        mov w8, #5
        str w8, [x1]
        mov w0, wzr
        ret
    2:
        mov w0, #4
        ret
        """
    )
    assert 0x1B6A30 + len(c3) <= 0x1B6AA0
    data[0x1B6A30 : 0x1B6A30 + len(c3)] = c3

    # 3. gs101::ExynosExternalDisplayModule::getRenderIntents (0x17c3b0):
    #    return [COLORIMETRIC(0)] for BT2100_PQ(11) and BT2100_HLG(12)
    data[0x17C3B4:0x17C3B8] = b_insn(0x17C3B4, 0x1B6AA0)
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
    c4[-4:] = b_insn(0x1B6AA0 + len(c4) - 4, 0x1B5578)  # ColorManager::getRenderIntents@plt
    assert 0x1B6AA0 + len(c4) <= 0x1B6B10
    data[0x1B6AA0 : 0x1B6AA0 + len(c4)] = c4

    # 4. gs101::ExynosExternalDisplayModule::setColorModeWithRenderIntent (0x17c3c0):
    #    map BT2100_PQ(11) and BT2100_HLG(12) -> NATIVE(0) passthrough
    data[0x17C3C4:0x17C3C8] = b_insn(0x17C3C4, 0x1B6B10)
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
    c5[-4:] = b_insn(0x1B6B10 + len(c5) - 4, 0x1B5590)  # ColorManager::setColorModeWithRenderIntent@plt
    assert 0x1B6B10 + len(c5) <= 0x1B6B50
    data[0x1B6B10 : 0x1B6B10 + len(c5)] = c5

    # 5. gs101::ExynosExternalDisplayModule::setColorMode (0x17c3a0):
    #    map BT2100_PQ(11) and BT2100_HLG(12) -> NATIVE(0) passthrough
    data[0x17C3A4:0x17C3A8] = b_insn(0x17C3A4, 0x1B6B50)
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
    c6[-4:] = b_insn(0x1B6B50 + len(c6) - 4, 0x1B5560)  # ColorManager::setColorMode@plt
    assert 0x1B6B50 + len(c6) <= 0x1B6B90
    data[0x1B6B50 : 0x1B6B50 + len(c6)] = c6

    # 6. ExynosExternalDisplay::getHDRException (0x10bef0): force GPU RenderEngine CLIENT composition for HDR layers
    # on External Display so HDR10 video stays 1:1 BT2020_PQ while SDR UI/subtitles convert cleanly into BT2020_PQ
    c7 = asm_at(
        """
        bti c
        mov w0, #1
        ret
        """
    )
    data[0x10BEF0 : 0x10BEF0 + len(c7)] = c7

    # 7. ExynosLayer::setLayerPerFrameMetadata (0xcb40c): always emit HWC2 per-frame HDR10 metadata log
    # (SMPTE 2086 mastering primaries/luminance + CTA-861.3 MaxCLL/MaxFALL; cached by SurfaceFlinger so only fires on change)
    assert struct.unpack_from("<I", data, 0xCB40C)[0] == 0x36500128, "Unexpected instruction at 0xcb40c"
    data[0xCB40C:0xCB410] = (0xD503201F).to_bytes(4, "little")  # nop

    with open(dst_path, "wb") as f:
        f.write(data)
    print(f"Successfully wrote {dst_path}")


if __name__ == "__main__":
    main()
