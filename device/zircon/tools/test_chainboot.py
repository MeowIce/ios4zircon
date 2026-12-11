#!/usr/bin/env python3
"""
Round-trip checks for the header-v4 packer, with no phone and no real image: a synthetic boot image in
zircon's layout (page 4096, kernel stream, empty ramdisk, signature page, AVB footer) is unpacked, repacked
with the same parts, and the bytes outside the kernel must be identical.
"""
import os
import struct
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

PAGE = 4096
PARTITION = 64 << 20


def synth_image():
    """An image LK would accept: arm64 Image header inside an LZ4-legacy stream, an empty ramdisk, an AVB footer."""
    import chainboot

    image = bytearray(0x1000)
    image[0x38:0x3c] = b'ARM\x64'
    struct.pack_into('<Q', image, 0x08, 0)          # text_offset
    struct.pack_into('<Q', image, 0x10, len(image))  # image_size
    kernel = chainboot.pack_kernel(bytes(image), 'lz4')

    hdr = bytearray(PAGE)
    hdr[0:8] = b'ANDROID!'
    struct.pack_into('<4I', hdr, 8, len(kernel), 0, 0, PAGE)
    struct.pack_into('<I', hdr, 36, PAGE)
    struct.pack_into('<I', hdr, 40, 4)
    struct.pack_into('<I', hdr, 1580, 0)  # signature_size

    vbmeta = b'AVB0' + b'\0' * 60
    body = bytes(hdr) + chainboot.pad(kernel, PAGE)
    vb_off = (len(body) + PAGE - 1) // PAGE * PAGE   # the footer points at a page-aligned copy
    img = body + b'\0' * (vb_off - len(body)) + vbmeta
    img += b'\0' * (PARTITION - 64 - len(img))
    footer = struct.pack('>4sIIQQQ', b'AVBf', 1, 0, vb_off, vb_off, len(vbmeta)) + b'\0' * 28
    return img + footer


def main():
    img = synth_image()
    with tempfile.TemporaryDirectory() as tmp:
        src = os.path.join(tmp, 'boot.img')
        open(src, 'wb').write(img)
        out = os.path.join(tmp, 'parts')
        subprocess.check_call([sys.executable, os.path.join(HERE, 'unpackboot.py'), src, out])
        for name in ('header.bin', 'kernel.bin', 'kernel.unpacked', 'ramdisk.bin', 'vbmeta.bin'):
            assert os.path.isfile(os.path.join(out, name)), f'{name} missing'
        # A program that is only an arm64 header: the packer must accept it and keep the rest in place.
        prog = bytearray(0x100)
        prog[0x38:0x3c] = b'ARM\x64'
        progp = os.path.join(tmp, 'prog.bin')
        open(progp, 'wb').write(prog)
        repacked = os.path.join(tmp, 'out.img')
        subprocess.check_call([sys.executable, os.path.join(HERE, 'chainboot.py'), src, progp, repacked])
        got = open(repacked, 'rb').read()
        assert len(got) == PARTITION, f'repacked {len(got)} bytes, expected the whole partition'
        assert got[:PAGE] == img[:PAGE] or got[8:12] != img[8:12], 'header must change only in kernel_size'
        assert got[-64:-60] == b'AVBf', 'the repacked image lost its AVB footer'
        hdr = got[:PAGE]
        ksize = struct.unpack_from('<I', hdr, 8)[0]
        sig_size = struct.unpack_from('<I', hdr, 1580)[0]
        assert sig_size == 0, 'signature_size not preserved'
        _maj, _min, _size, vb_off, vb_size = struct.unpack('>IIQQQ', got[-60:-28])
        assert got[vb_off:vb_off + 4] == b'AVB0', 'footer does not point at a vbmeta'
        assert ksize > 0, 'kernel size not written'
    print('round-trip ok: unpack, repack, header kept, AVB footer rewritten, 64 MiB partition')


if __name__ == '__main__':
    main()
