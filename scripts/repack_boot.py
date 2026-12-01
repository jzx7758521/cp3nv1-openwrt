#!/usr/bin/env python3
"""用原厂 GKI kernel + 自建 cpio.gz ramdisk 打一个可直刷的 boot.img（header v4）。

原厂事实（CP3NV1 / agn2262SG / UMS9620，取自 boot_a.img）：
  magic "ANDROID!"，header v4，page 4096，header_size 1584，os_version 436207993
  kernel 38,375,936 B（arm64 Image，带 EFI stub，前 4 字节 4d5a0091）
  ramdisk 1,471,233 B（gzip），cmdline 空，boot 分区 64 MiB
kernel 必须保持原厂（5.4.210-android12 GKI），否则 vendor 模块 vermagic 对不上。

用法：
  repack_boot.py --kernel kernel.bin --ramdisk ramdisk.cpio.gz --out boot_openwrt.img
"""
import argparse
import hashlib
import struct

PAGE = 4096
HEADER_SIZE = 1584
OS_VERSION = 436207993  # 原厂 boot 头里的值


def align(x, a):
    return (x + a - 1) // a * a


def build_header(kernel_len, ramdisk_len, cmdline=b""):
    hdr = bytearray(PAGE)
    hdr[0:8] = b"ANDROID!"
    struct.pack_into("<I", hdr, 8, kernel_len)
    struct.pack_into("<I", hdr, 12, ramdisk_len)
    struct.pack_into("<I", hdr, 16, OS_VERSION)
    struct.pack_into("<I", hdr, 20, HEADER_SIZE)
    struct.pack_into("<I", hdr, 40, 4)  # header_version
    hdr[44:44 + len(cmdline)] = cmdline
    # id[32] = sha1(20 B) + 12 B 填充
    hdr[1580:1612] = hashlib.sha1(hdr[8:16] + bytes(cmdline)).digest() + b"\x00" * 12
    return hdr


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--kernel", required=True, help="原厂 arm64 Image")
    ap.add_argument("--ramdisk", required=True, help="gzip 压缩的 cpio")
    ap.add_argument("--out", required=True)
    ap.add_argument("--size", default="0x4000000", help="输出大小，默认 64 MiB")
    ap.add_argument("--cmdline", default="", help="内核命令行，默认与原厂一致（空）")
    a = ap.parse_args()

    size = int(a.size, 0)
    kernel = open(a.kernel, "rb").read()
    rd = open(a.ramdisk, "rb").read()

    hdr = build_header(len(kernel), len(rd), a.cmdline.encode())
    # id 用真实内容重算
    hdr[1580:1612] = hashlib.sha1(kernel + rd).digest() + b"\x00" * 12

    out = bytearray(hdr)
    out += kernel
    out += b"\x00" * (align(len(out), PAGE) - len(out))
    out += rd
    out += b"\x00" * (align(len(out), PAGE) - len(out))

    if len(out) > size:
        raise SystemExit(f"超出分区容量: {len(out)} > {size}")
    out += b"\x00" * (size - len(out))
    open(a.out, "wb").write(out)

    print(f"kernel {len(kernel)} B, ramdisk {len(rd)/1048576:.2f} MiB, "
          f"镜像 {len(out)} B -> {a.out}")


if __name__ == "__main__":
    main()
