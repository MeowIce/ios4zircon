#!/usr/bin/env python3
"""
Unpack a header v3/v4 Android boot image into its parts, so a stock image can be rebuilt and compared.

  unpackboot.py <boot.img> <out-dir>

Writes header.bin, kernel.bin (the compressed stream as LK sees it), kernel.unpacked (the arm64 Image or LZ4
payload it holds), ramdisk.bin and, when the image has them, signature.bin and vbmeta.bin. Prints every header
field and the offsets it used. A repack with the same inputs must give the same bytes outside the kernel.
"""
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import chainboot  # noqa: E402  (the packer owns the header layout and the LZ4 knowledge)


def main():
    if len(sys.argv) != 3:
        raise SystemExit(__doc__)
    src, out = sys.argv[1:3]
    d = open(src, 'rb').read()
    if d[:8] != b'ANDROID!':
        raise SystemExit(f'{src}: not an Android boot image')
    os.makedirs(out, exist_ok=True)
    ksize, rsize, os_version, header_size = struct.unpack_from('<4I', d, 8)
    hver = struct.unpack_from('<I', d, 40)[0]
    page = struct.unpack_from('<I', d, 36)[0] or 4096
    if hver not in (3, 4):
        raise SystemExit(f'{src}: header v{hver}; only v3/v4 are packed here')
    sig_size = struct.unpack_from('<I', d, 1580)[0] if hver == 4 else 0

    def pages(n):
        return (n + page - 1) // page * page

    off = page
    kernel = d[off:off + ksize]; off += pages(ksize)
    ramdisk = d[off:off + rsize]; off += pages(rsize)
    signature = d[off:off + sig_size]

    image, how = chainboot.unpack_kernel(kernel)
    parts = {
        'header.bin': d[:page],
        'kernel.bin': kernel,
        'kernel.unpacked': image,
        'ramdisk.bin': ramdisk,
    }
    if signature:
        parts['signature.bin'] = signature
    footer = d[-64:]
    if footer[:4] == b'AVBf':
        _major, _minor, _size, vb_off, vb_size = struct.unpack('>IIQQQ', footer[4:36])
        vbmeta = d[vb_off:vb_off + vb_size]
        if vbmeta[:4] == b'AVB0':
            parts['vbmeta.bin'] = vbmeta
    for name, blob in parts.items():
        open(os.path.join(out, name), 'wb').write(blob)
    print(f'{src}: {len(d)} bytes, header v{hver}, page {page:,}, header_size {header_size}')
    print(f'  kernel {ksize:,} ({how}) -> {len(image):,} unpacked, {image[0x38:0x3c]!r} at 0x38')
    print(f'  ramdisk {rsize:,}, signature {sig_size:,}, footer {footer[:4]!r}')
    print(f'  wrote {", ".join(sorted(parts))} to {out}')


if __name__ == '__main__':
    main()
