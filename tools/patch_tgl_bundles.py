#!/usr/bin/env python3
"""
patch_tgl_bundles.py - Automated Patcher for Intel Tiger Lake Xe-LP GPUBundles on macOS

Fixes:
1. AppleIntelTGLGraphicsVADriver:
   - Fix 1 (0x126520): Prevents NULL-dereference KERN_INVALID_ADDRESS at 0x48 (SIGSEGV)
     during VideoToolbox secondary plane processing in mediaanalysisd.
   - Fix 2 (0x12d312): Prevents NULL-dereference KERN_INVALID_ADDRESS at 0x0 (SIGSEGV)
     during plane interface dereference in VideoConversionService.
2. AppleIntelTGLGraphicsMTLDriver:
   - Fixes SIGTRAP assertion traps in blit, render, and compute command encoders
     when overlapping command encoders are requested during window/surface teardown,
     preventing subsequent kernel turnstile deadlock in WindowServer.
"""

import sys
import os
import shutil
import subprocess
import argparse

VA_ORIG_1 = bytes([
    0x55, 0x48, 0x89, 0xe5, 0x48, 0x89, 0x7d, 0xf8,
    0x48, 0x89, 0x75, 0xf0, 0x48, 0x89, 0x55, 0xe8,
    0x48, 0x8b, 0x45, 0xf8
])
VA_PATCH_1 = bytes([
    0x55, 0x48, 0x89, 0xe5, 0x48, 0x85, 0xff, 0x74,
    0x66, 0x48, 0x89, 0xf8, 0x48, 0x89, 0x75, 0xf0,
    0x48, 0x89, 0x55, 0xe8
])

VA_ORIG_2 = bytes([0x48, 0x8b, 0x45, 0xa8])
VA_PATCH_2 = bytes([0x85, 0xc0, 0x74, 0x15])

MTL_OFFSETS = [
    (0x7f429, bytes([0x75, 0x4d]), "blitCommandEncoder"),
    (0x7f4b6, bytes([0x75, 0x4e]), "renderCommandEncoderWithDescriptor"),
    (0x7f540, bytes([0x75, 0x50]), "computeCommandEncoder"),
]
NOP2 = bytes([0x66, 0x90])


def patch_vadriver(src_path: str, dst_path: str) -> bool:
    print(f"[*] Patching AppleIntelTGLGraphicsVADriver: {src_path} -> {dst_path}")
    with open(src_path, "rb") as f:
        data = bytearray(f.read())

    # Fix 1: 0x126520
    off1 = 0x126520
    if data[off1:off1 + 20] == VA_PATCH_1:
        print("  [+] Fix 1 (0x126520) already applied.")
    elif data[off1:off1 + 20] == VA_ORIG_1:
        data[off1:off1 + 20] = VA_PATCH_1
        print("  [+] Fix 1 (0x126520) applied successfully.")
    else:
        print(f"  [!] Fix 1 pattern mismatch at {hex(off1)}: {data[off1:off1+20].hex()}")
        return False

    # Fix 2: 0x12d312
    off2 = 0x12d312
    if data[off2:off2 + 4] == VA_PATCH_2:
        print("  [+] Fix 2 (0x12d312) already applied.")
    elif data[off2:off2 + 4] == VA_ORIG_2:
        data[off2:off2 + 4] = VA_PATCH_2
        print("  [+] Fix 2 (0x12d312) applied successfully.")
    else:
        print(f"  [!] Fix 2 pattern mismatch at {hex(off2)}: {data[off2:off2+4].hex()}")
        return False

    with open(dst_path, "wb") as f:
        f.write(data)

    subprocess.check_call(["codesign", "-f", "-s", "-", dst_path])
    print(f"  [✓] AppleIntelTGLGraphicsVADriver patched and signed successfully.")
    return True


def patch_mtldriver(src_path: str, dst_path: str) -> bool:
    print(f"[*] Patching AppleIntelTGLGraphicsMTLDriver: {src_path} -> {dst_path}")
    with open(src_path, "rb") as f:
        data = bytearray(f.read())

    for off, orig, name in MTL_OFFSETS:
        if data[off:off + 2] == NOP2:
            print(f"  [+] {name} (offset {hex(off)}) already NOP'd.")
        elif data[off:off + 2] == orig:
            data[off:off + 2] = NOP2
            print(f"  [+] {name} (offset {hex(off)}) NOP'd successfully.")
        else:
            print(f"  [!] {name} mismatch at {hex(off)}: {data[off:off+2].hex()}")
            return False

    with open(dst_path, "wb") as f:
        f.write(data)

    subprocess.check_call(["codesign", "-f", "-s", "-", dst_path])
    print(f"  [✓] AppleIntelTGLGraphicsMTLDriver patched and signed successfully.")
    return True


def main():
    parser = argparse.ArgumentParser(description="Patcher for Intel Tiger Lake GPUBundles")
    parser.add_argument("--va", default="/Library/GPUBundles/AppleIntelTGLGraphicsVADriver.bundle/Contents/MacOS/AppleIntelTGLGraphicsVADriver")
    parser.add_argument("--mtl", default="/Library/GPUBundles/AppleIntelTGLGraphicsMTLDriver.bundle/Contents/MacOS/AppleIntelTGLGraphicsMTLDriver")
    parser.add_argument("--out-dir", default="/tmp/tgl_patched_bundles")
    args = parser.parse_args()

    os.makedirs(args.out_dir, exist_ok=True)
    out_va = os.path.join(args.out_dir, "AppleIntelTGLGraphicsVADriver")
    out_mtl = os.path.join(args.out_dir, "AppleIntelTGLGraphicsMTLDriver")

    ok_va = patch_vadriver(args.va, out_va)
    ok_mtl = patch_mtldriver(args.mtl, out_mtl)

    if ok_va and ok_mtl:
        print("\n[SUCCESS] All Tiger Lake GPU bundles patched cleanly.")
        sys.exit(0)
    else:
        print("\n[FAILURE] One or more patches failed.")
        sys.exit(1)


if __name__ == "__main__":
    main()
