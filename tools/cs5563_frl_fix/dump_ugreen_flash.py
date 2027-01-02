#!/usr/bin/env python3
"""
dump_ugreen_flash.py — 100% READ-ONLY full 256 KB SPI Flash dumper for
UGREEN CM875 8K USB-C to HDMI 2.1 Cable 140W PD (Capstone/ASL CS5563/CS556E)
via XIP window 0x10000000..0x1003FFFF (rotated by +0x1D000 mod 0x40000).

Reads ONLY valid XIP flash addresses; NEVER writes a single byte.
Verifies all 4 Capstone partition CRCs (boot, stage-1, app, cfg) on the dumped image.

Usage:
  python3 dump_ugreen_flash.py [--out-dir .]
"""
import argparse
import os
import struct
import time
import zlib

import usb.backend.libusb1 as libusb1
import usb.core


def get_backend():
    for path in ("/opt/homebrew/lib/libusb-1.0.dylib", "/usr/local/lib/libusb-1.0.dylib"):
        if os.path.exists(path):
            be = libusb1.get_backend(find_library=lambda x, p=path: p)
            if be is not None:
                return be
    return libusb1.get_backend()


def jamcrc(buf: bytes) -> int:
    return (~zlib.crc32(buf)) & 0xFFFFFFFF


def appcrc(buf: bytes) -> int:
    return ((~zlib.crc32(buf)) ^ 0x6BCB71CA) & 0xFFFFFFFF


def main():
    ap = argparse.ArgumentParser(description="Read-only SPI Flash dumper for UGREEN CM875 8K (CS5563)")
    ap.add_argument("--out-dir", default=".", help="Directory to save stock 256 KB and 240 KB dumps")
    args = ap.parse_args()

    os.makedirs(args.out_dir, exist_ok=True)
    out_256k = os.path.join(args.out_dir, "ugreen_cm875_stock_256k.bin")
    out_240k = os.path.join(args.out_dir, "ugreen_cm875_stock_240k.bin")

    dev = usb.core.find(idVendor=0x343C, idProduct=0x0000, backend=get_backend())
    if dev is None:
        raise SystemExit("ERROR: UGREEN CM875 (VID=343C PID=0000) not found on USB! Plug the main USB-C cable into your host.")

    vraw = bytes(dev.ctrl_transfer(0xC0, 18, 1, 0xC0, 8, timeout=3000))
    ver = (vraw[1] << 16) | (vraw[2] << 8) | vraw[3]
    print(f"[OK] Connected UGREEN CS5563: raw={vraw.hex(' ')} ver=0x{ver:06X}")

    probe64 = bytes(dev.ctrl_transfer(0xC0, 18, 0x1000, 0x0000, 64, timeout=3000))
    step = len(probe64)
    assert step in (8, 16, 32, 64), f"Unexpected chunk size: {step}"
    print(f"[OK] XIP 0x10000000 probe returned {step} bytes: {probe64[:8].hex(' ')}")

    xip = bytearray(0x40000)
    t0 = time.time()
    for pg_idx in range(4):
        page = 0x1000 + pg_idx
        base = pg_idx * 0x10000
        for off in range(0, 0x10000, step):
            chunk = bytes(dev.ctrl_transfer(0xC0, 18, page, off, step, timeout=3000))
            if len(chunk) != step:
                raise RuntimeError(f"Short read at page=0x{page:04x} off=0x{off:04x}: {len(chunk)} != {step}")
            xip[base + off : base + off + step] = chunk
        print(f"  Page 0x{page:04x} (64 KB) read OK ({time.time() - t0:.1f}s)", flush=True)

    # Un-rotate by +0x1D000 mod 0x40000 so file offset 0x00000 == SPI flash offset 0x00000
    flash = bytearray(0x40000)
    for f in range(0x40000):
        flash[f] = xip[(f - 0x1D000) & 0x3FFFF]

    raw256 = bytes(flash)
    raw240 = raw256[:245760]

    open(out_256k, "wb").write(raw256)
    open(out_240k, "wb").write(raw240)
    print(f"\n[SAVED] 256 KB -> {out_256k}")
    print(f"[SAVED] 240 KB -> {out_240k}")

    checks = [
        ("boot 0x0bffc", struct.unpack_from("<I", raw240, 0x0BFFC)[0], jamcrc(raw240[:0x0BFFC])),
        ("stg1 0x1bffc", struct.unpack_from("<I", raw240, 0x1BFFC)[0], jamcrc(raw240[0x18000:0x1BFFC])),
        ("app  0x3aff0", struct.unpack_from("<I", raw240, 0x3AFF0)[0], appcrc(raw240[0x1C000:0x3AFF0])),
        ("cfg  0x3bffc", struct.unpack_from("<I", raw240, 0x3BFFC)[0], jamcrc(raw240[0x3B000:0x3BFFC])),
    ]
    all_ok = True
    print("\n=== PARTITION CRC VERIFICATION ===")
    for label, stored, calc in checks:
        ok = stored == calc
        all_ok = all_ok and ok
        print(f"  {label}: stored=0x{stored:08x} calc=0x{calc:08x} -> {'PASS' if ok else 'DIFF'}")

    if all_ok:
        print("\n[100% PERFECT] ALL 4 CAPSTONE PARTITION CRCs VERIFIED BIT-FOR-BIT!")
    else:
        print("\n[NOTE] Some CRC offsets differed — inspect layout before patching.")


if __name__ == "__main__":
    main()
