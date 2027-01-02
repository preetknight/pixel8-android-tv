#!/usr/bin/env python3
"""
flash_ugreen.py — Safe macOS/Linux USB Firmware Flasher for
UGREEN CM875 8K USB-C to HDMI 2.1 Cable 140W PD (Capstone/ASL CS5563/CS556E).

Safety guarantees:
  - Only flashes the 128 KB user app partition (file offsets 0x1C000..0x3BFFF).
  - Never touches boot (0x00000..0x0BFFF), Stage-1 USB Recovery Bootloader (0x18000..0x1BFFF, VID 0x1F29),
    or tail 16 KB NVRAM/keys (0x3C000..0x3FFFF).
  - Verifies all 4 partition CRCs before sending any write command.
  - Refuses to flash unless connected device is confirmed UGREEN CM875 (0x803924..0x803927) or Recovery Bootloader (VID 0x1F29).

Usage:
  python3 flash_ugreen.py --probe
  python3 flash_ugreen.py --flash path/to/ugreen_cm875_v3927.bin
  python3 flash_ugreen.py --flash path/to/ugreen_cm875_stock_240k.bin   # restore stock anytime
"""

import argparse
import os
import struct
import time
import zlib

import usb.backend.libusb1 as libusb1
import usb.core

ASL_VIDS = [0x343C, 0x1F29, 0x2222]
ASL_PIDS = [0x0000, 0xB361, 0x5361]
BOOTLOADER_VID = 0x1F29
VER3C1 = 0x1F668
ALLOWED_UGREEN_VERS = (0x803924, 0x803925, 0x803926, 0x803927)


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


def decode_version(v: int) -> str:
    return f"V{v >> 18:02X}.{(v & 0x3FFFF) >> 15:02X}.{(v & 0x7FFF) >> 8:02X}.{v & 0xFF:02X}_{v:06X}"


def verify_firmware_file(path: str):
    raw = open(path, "rb").read()
    if len(raw) != 245760:
        raise SystemExit(f"ERROR: expected 245760 bytes (240 KB), got {len(raw)}")
    checks = [
        ("boot 0x0bffc", struct.unpack_from("<I", raw, 0x0BFFC)[0], jamcrc(raw[:0x0BFFC])),
        ("stg1 0x1bffc", struct.unpack_from("<I", raw, 0x1BFFC)[0], jamcrc(raw[0x18000:0x1BFFC])),
        ("app  0x3aff0", struct.unpack_from("<I", raw, 0x3AFF0)[0], appcrc(raw[0x1C000:0x3AFF0])),
        ("cfg  0x3bffc", struct.unpack_from("<I", raw, 0x3BFFC)[0], jamcrc(raw[0x3B000:0x3BFFC])),
    ]
    for label, stored, calc in checks:
        if stored != calc:
            raise SystemExit(f"ERROR: CRC mismatch in {label}: stored=0x{stored:08x} calc=0x{calc:08x}")
    fw_128k = raw[0x1C000:0x3C000]
    ver = (fw_128k[VER3C1 + 1] << 16) | (fw_128k[VER3C1 + 5] << 8) | fw_128k[VER3C1 + 9]
    if ver not in ALLOWED_UGREEN_VERS:
        raise SystemExit(f"ERROR: firmware version 0x{ver:06X} is not a recognized UGREEN CM875 build!")
    print(f"[OK] Verified {os.path.basename(path)}: 240 KB, all 4 CRCs valid, target={decode_version(ver)}")
    return fw_128k, ver


def find_asl_device(be):
    for vid in ASL_VIDS:
        for pid in ASL_PIDS:
            dev = usb.core.find(idVendor=vid, idProduct=pid, backend=be)
            if dev is not None:
                return dev
    return None


def get_fw_version(dev):
    out = dev.ctrl_transfer(0xC0, 18, 1, 0xC0, 8, timeout=3000)
    raw_bytes = list(out)
    ver = (raw_bytes[1] << 16) | (raw_bytes[2] << 8) | raw_bytes[3]
    ver_flag = 1 if (((raw_bytes[1] << 8) | raw_bytes[2]) >= 4105) else 0
    return ver, ver_flag, raw_bytes


def flash_128k(dev, fw_128k: bytes, ver_flag: int):
    assert len(fw_128k) == 131072
    size_m1 = len(fw_128k) - 1
    w_val = size_m1 & 0xFFFF
    w_idx = (size_m1 >> 16) & 0xFFFF
    zeros8 = bytes(8)

    print(f"[1/4] Preparing update (version_flag={ver_flag}, size=131072)...")
    if ver_flag == 1:
        dev.ctrl_transfer(0x40, 32, w_val, w_idx, zeros8, timeout=5000)
        dev.ctrl_transfer(0x40, 18, w_val, w_idx, zeros8, timeout=5000)
    else:
        dev.ctrl_transfer(0x40, 18, w_val, w_idx, zeros8, timeout=5000)
        dev.ctrl_transfer(0x40, 32, w_val, w_idx, zeros8, timeout=5000)

    print("[2/4] Erasing 128 KB user app flash (bRequest=19, wVal=1024)... DO NOT UNPLUG!")
    dev.ctrl_transfer(0x40, 19, 1024, 0, zeros8, timeout=10000)
    time.sleep(1.0)

    print("[3/4] Writing 131072 bytes in 4096 x 32-byte chunks... DO NOT UNPLUG!")
    t0 = time.time()
    for j in range(0, len(fw_128k), 32):
        chunk = fw_128k[j : j + 32]
        ret = dev.ctrl_transfer(0x40, 17, 0, j & 0xFFFF, chunk, timeout=5000)
        if ret != 32:
            raise RuntimeError(f"Short write at offset 0x{j:05x}: wrote {ret}/32 bytes")
        if ((j + 32) % 16384) == 0:
            pct = int(((j + 32) * 100) / len(fw_128k))
            print(f"      {pct:3d}% ({j + 32}/{len(fw_128k)} bytes, {time.time() - t0:.1f}s)", flush=True)

    print(f"[4/4] Write complete in {time.time() - t0:.1f}s! Waiting 1.5s then rebooting chip...")
    time.sleep(1.5)
    try:
        dev.ctrl_transfer(0xC0, 17, 4096, 8, zeros8, timeout=3000)
    except usb.core.USBError:
        print("      Device disconnected for reboot (expected).")


def main():
    ap = argparse.ArgumentParser(description="Safe USB Firmware Flasher for UGREEN CM875 8K (CS5563)")
    mode = ap.add_mutually_exclusive_group()
    mode.add_argument("--probe", action="store_true", help="Read connected device VID/PID and firmware version")
    mode.add_argument("--flash", metavar="BIN", help="Verify and flash a 240 KB UGREEN CM875 .bin image")
    ap.add_argument("--force", action="store_true", help="Reflash even if target version is already running")
    args = ap.parse_args()

    be = get_backend()
    dev = find_asl_device(be)
    if dev is None:
        raise SystemExit("[NOT FOUND] No Capstone/ASL device detected on USB. Plug UGREEN's main USB-C plug into your host.")

    if not args.flash:
        ver, ver_flag, raw_bytes = get_fw_version(dev)
        print(f"[FOUND] VID={dev.idVendor:04X} PID={dev.idProduct:04X} FW={decode_version(ver)} raw={[hex(x) for x in raw_bytes]}")
        return

    fw_128k, bin_ver = verify_firmware_file(args.flash)

    if dev.idVendor == BOOTLOADER_VID:
        print("[FOUND] Recovery Bootloader (VID 1F29) — using version_flag=1.")
        ver_flag = 1
    else:
        cur_ver, ver_flag, _ = get_fw_version(dev)
        print(f"[FOUND] UGREEN CM875 current FW: {decode_version(cur_ver)} (version_flag={ver_flag})")
        if cur_ver not in ALLOWED_UGREEN_VERS:
            raise SystemExit(f"ABORT: Refusing to flash non-UGREEN device 0x{cur_ver:06X}!")
        if cur_ver == bin_ver and not args.force:
            print(f"Already running {decode_version(bin_ver)}. Pass --force to reflash.")
            return

    flash_128k(dev, fw_128k, ver_flag)

    print("Waiting for device to re-enumerate and verifying new version...")
    deadline = time.time() + 20.0
    time.sleep(2.0)
    while time.time() < deadline:
        ndev = find_asl_device(be)
        if ndev is not None and ndev.idVendor != BOOTLOADER_VID:
            try:
                new_ver, _, raw_bytes = get_fw_version(ndev)
                print(f"\n[VERIFIED] New live FW version: {decode_version(new_ver)} (raw={[hex(x) for x in raw_bytes]})")
                if new_ver == bin_ver:
                    print("[SUCCESS] Flash & version verification 100% PASSED!")
                    return
                raise SystemExit(f"WARNING: Expected 0x{bin_ver:06X}, got 0x{new_ver:06X}!")
            except Exception:
                pass
        time.sleep(0.5)
    print("WARNING: Device did not re-enumerate within 20s. Unplug and replug to check --probe.")


if __name__ == "__main__":
    main()
