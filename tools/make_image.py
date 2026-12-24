#!/usr/bin/env python3
"""One file with all of SignalOS, for a blank or bricked board.

  python3 tools/make_image.py firmware/.pio/build/device out/

Joins the bootloader, the partition table, the slot marker and the system into
out/signalos-<version>-install.bin. Write it to address 0 over USB-C:

  esptool.py --chip esp32s3 write_flash 0x0 signalos-<version>-install.bin

It starts like new: places, friends and settings on the board are erased.
Later versions go in over Wi-Fi or from the phone page with firmware.bin, which keeps them.
"""
import binascii, os, re, struct, sys
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

def table(b):  # name -> (offset, size), from the binary partition table
    out = {}
    for i in range(0, len(b), 32):
        if b[i:i + 2] != b"\xAA\x50": break
        out[b[i + 12:i + 28].rstrip(b"\0").decode()] = struct.unpack("<II", b[i + 4:i + 12])
    return out

def main():
    if len(sys.argv) != 3: sys.exit(__doc__)
    src, out = sys.argv[1:]; read = lambda n: open(os.path.join(src, n), "rb").read()
    boot, parts, app = read("bootloader.bin"), read("partitions.bin"), read("firmware.bin")
    for n, b in (("bootloader.bin", boot), ("firmware.bin", app)):
        if b[:1] != b"\xE9" or b[12] != 9: sys.exit(f"{n} is not an ESP32-S3 image")
    t = table(parts); version = re.search(r'#define SS_FW_VERSION "([^"]+)"', open(os.path.join(ROOT, "firmware/include/board.h")).read()).group(1)
    if version.encode() not in app: sys.exit(f"firmware.bin does not say version {version}: build it again")
    if len(boot) > 0x8000: sys.exit("the bootloader does not fit")
    if len(app) > t["app0"][1]: sys.exit("the system does not fit its slot")
    first = struct.pack("<I", 1); slot = first + b"\xFF" * 24 + struct.pack("<I", binascii.crc32(first, 0xFFFFFFFF) & 0xFFFFFFFF)  # "start from the first slot"
    img = bytearray(b"\xFF" * (t["app0"][0] + len(app)))
    for at, b in ((0, boot), (0x8000, parts), (t["otadata"][0], slot), (t["otadata"][0] + 0x1000, bytes(4)), (t["app0"][0], app)): img[at:at + len(b)] = b
    os.makedirs(out, exist_ok=True); p = os.path.join(out, f"signalos-{version}-install.bin"); open(p, "wb").write(img); print(p, len(img))

if __name__ == "__main__": main()
