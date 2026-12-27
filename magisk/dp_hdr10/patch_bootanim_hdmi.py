#!/usr/bin/env python3
"""
Binary patcher for Pixel 8 (shiba) /system/lib64/libbootanimation_preapex.so
Unlocks external HDMI / DisplayPort boot animation rendering!

Android 17's BootAnimation already implements full multi-display EGL surfaces and
per-display rendering in initDisplaysAndSurfaces() and playAnimation(), but
hardcodes `ids.resize(1)` immediately after SurfaceComposerClient::getPhysicalDisplayIds()
so only the built-in phone panel is drawn.

Patching the single 4-byte `b.eq` skip branch to an unconditional `b` preserves all
physical displays (built-in OLED + external HDMI TV).

Usage:
    python3 patch_bootanim_hdmi.py <stock_libbootanimation_preapex.so> <patched_out.so>
"""
import struct
import sys


def main() -> None:
    if len(sys.argv) != 3:
        print(f"Usage: {sys.argv[0]} <stock_libbootanimation_preapex.so> <patched_out.so>")
        sys.exit(1)

    src_path, dst_path = sys.argv[1], sys.argv[2]
    with open(src_path, "rb") as f:
        data = bytearray(f.read())

    # Signature inside BootAnimation::initDisplaysAndSurfaces() right after getPhysicalDisplayIds():
    #   add  x20, x26, #0x8   (0x91002354)
    #   subs x8, x27, x20     (0xeb140368)
    #   b.eq +0x1c            (0x540000e0)  -> patch to unconditional `b +0x1c` (0x14000007)
    sig = struct.pack("<III", 0x91002354, 0xEB140368, 0x540000E0)
    idx = data.find(sig)
    if idx < 0:
        raise RuntimeError("Could not find ids.resize(1) signature in libbootanimation_preapex.so")
    if data.find(sig, idx + 4) >= 0:
        raise RuntimeError("Ambiguous signature match in libbootanimation_preapex.so")

    patch_off = idx + 8
    struct.pack_into("<I", data, patch_off, 0x14000007)  # b +0x1c (skips memmove + ids.resize(1))
    print(f"Patched ids.resize(1) branch at 0x{patch_off:x}: 0x540000e0 (b.eq) -> 0x14000007 (b)")

    with open(dst_path, "wb") as f:
        f.write(data)
    print(f"Successfully wrote {dst_path}")


if __name__ == "__main__":
    main()
