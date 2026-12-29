#!/usr/bin/env python3
"""
flash_cs5563.py — Safe macOS/Linux USB Firmware Flasher for Hagibis SWC10 (Capstone/ASL CS5563)
Uses the exact USB control transfer protocol of official ASL1.40.exe (libusb / pyusb).

Safety guarantees:
  - Only flashes the 128 KB user app partition (file offsets 0x1C000..0x3BFFF).
  - Never touches the 48 KB boot block (0x00000..0x0BFFF) or 16 KB Stage-1 USB Recovery Bootloader (VID 0x1F29).
  - Verifies all 4 partition CRCs before sending any write command.
  - Refuses to flash unless the connected device reports CS5563 (0x804101..0x804103) or Recovery Bootloader (VID 0x1F29).

Usage:
  python3 flash_cs5563.py --probe
  python3 flash_cs5563.py --flash path/to/cs5563_v4103.bin
  python3 flash_cs5563.py --flash path/to/CS5563_65_69_V20.00.41.01_804101_SW2SHORT.bin   # restore stock anytime
"""

import argparse
import os
import struct
import sys
import time
import zlib

import usb.backend.libusb1 as libusb1
import usb.core
import usb.util

ASL_VIDS = [0x343C, 0x1F29, 0x2222]
ASL_PIDS = [0x0000, 0xB361, 0x5361]
BOOTLOADER_VID = 0x1F29
VER3C1 = 0x1F668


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
    print(f"[OK] Verified {os.path.basename(path)}: 240 KB, all 4 CRCs valid, target={decode_version(ver)}")
    return fw_128k, ver


def find_asl_device(be):
    for vid in ASL_VIDS:
        for pid in ASL_PIDS:
            dev = usb.core.find(idVendor=vid, idProduct=pid, backend=be)
            if dev is not None:
                return dev
    for vid in ASL_VIDS:
        dev = usb.core.find(idVendor=vid, backend=be)
        if dev is not None:
            return dev
    return None


def get_fw_version(dev):
    out = list(dev.ctrl_transfer(0xC0, 18, 1, 0xC0, 8, timeout=3000))
    ver = (out[1] << 16) | (out[2] << 8) | out[3]
    ver_flag = 1 if (((out[1] << 8) | out[2]) >= 4105) else 0
    return ver, ver_flag, out


def flash_128k(dev, fw_128k: bytes, ver_flag: int):
    size_m1 = len(fw_128k) - 1
    w_val, w_idx = size_m1 & 0xFFFF, (size_m1 >> 16) & 0xFFFF
    zeros8 = bytes(8)

    if ver_flag == 1:
        dev.ctrl_transfer(0x40, 32, w_val, w_idx, zeros8, timeout=5000)
        dev.ctrl_transfer(0x40, 18, w_val, w_idx, zeros8, timeout=5000)
    else:
        dev.ctrl_transfer(0x40, 18, w_val, w_idx, zeros8, timeout=5000)
        dev.ctrl_transfer(0x40, 32, w_val, w_idx, zeros8, timeout=5000)

    print("[1/3] Erasing 128 KB user partition... DO NOT UNPLUG!")
    dev.ctrl_transfer(0x40, 19, 1024, 0, zeros8, timeout=10000)
    time.sleep(1.0)

    print("[2/3] Writing 131072 bytes in 4096 x 32-byte chunks... DO NOT UNPLUG!")
    t0 = time.time()
    for j in range(0, len(fw_128k), 32):
        ret = dev.ctrl_transfer(0x40, 17, 0, j & 0xFFFF, fw_128k[j : j + 32], timeout=5000)
        if ret != 32:
            raise RuntimeError(f"Short write at 0x{j:05x}: {ret}/32")
        if ((j + 32) % 16384) == 0:
            print(f"      {int(((j + 32) * 100) / len(fw_128k)):3d}% ({time.time() - t0:.1f}s)", flush=True)

    print(f"[3/3] Write complete in {time.time() - t0:.1f}s! Rebooting chip...")
    time.sleep(1.5)
    try:
        dev.ctrl_transfer(0xC0, 17, 4096, 8, zeros8, timeout=3000)
    except usb.core.USBError:
        pass


def main():
    ap = argparse.ArgumentParser(description="Safe Hagibis SWC10 (CS5563) USB Firmware Flasher")
    ap.add_argument("--probe", action="store_true", help="Read-only USB detection and version query")
    ap.add_argument("--flash", metavar="BIN", help="Path to verified 240 KB CS5563 firmware binary to flash")
    ap.add_argument("--force", action="store_true", help="Reflash even if version already matches")
    args = ap.parse_args()

    be = get_backend()
    if be is None:
        raise SystemExit("ERROR: libusb-1.0 not found (brew install libusb).")

    dev = find_asl_device(be)
    if dev is None:
        raise SystemExit("ERROR: No Capstone/ASL device (VID 343C / 1F29 / 2222) found. Connect Gold PD port via USB data cable.")

    print(f"[FOUND] VID={dev.idVendor:04X} PID={dev.idProduct:04X} bus={dev.bus} ports={dev.port_numbers}")
    is_bl = dev.idVendor == BOOTLOADER_VID

    if not args.flash:
        if is_bl:
            print("        Mode: ASL Recovery Bootloader (VID 1F29)")
        else:
            ver, flag, raw = get_fw_version(dev)
            print(f"        FW Version: {decode_version(ver)} (version_flag={flag}, raw={[hex(x) for x in raw]})")
        return

    fw_128k, target_ver = verify_firmware_file(args.flash)
    if is_bl:
        ver_flag = 1
    else:
        cur_ver, ver_flag, _ = get_fw_version(dev)
        print(f"        Current FW: {decode_version(cur_ver)}")
        if (cur_ver >> 8) != 0x8041:
            raise SystemExit(f"ABORT: Refusing to flash non-CS5563 chip (0x{cur_ver:06X})!")
        if cur_ver == target_ver and not args.force:
            print("        Already running target version. Use --force to reflash.")
            return

    flash_128k(dev, fw_128k, ver_flag)
    deadline = time.time() + 20.0
    time.sleep(2.0)
    while time.time() < deadline:
        ndev = find_asl_device(be)
        if ndev is not None and ndev.idVendor != BOOTLOADER_VID:
            try:
                new_ver, _, _ = get_fw_version(ndev)
                print(f"[VERIFIED] Live FW version: {decode_version(new_ver)}")
                if new_ver == target_ver:
                    print("[SUCCESS] Flash & verification passed!")
                    return
            except Exception:
                pass
        time.sleep(0.5)
    print("WARNING: Re-enumeration timed out; replug and run --probe to verify.")


if __name__ == "__main__":
    main()
