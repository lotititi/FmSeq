#!/usr/bin/env python3
"""Convertit un fichier UF2 (RP2040) en image binaire plate + affiche les infos."""
import struct, sys

MAGIC0, MAGIC1, MAGIC_END = 0x0A324655, 0x9E5D5157, 0x0AB16F30
FAMILIES = {0xE48BFF56: "RP2040", 0xE48BFF59: "RP2350 ARM-S", 0xE48BFF5A: "RP2350 RISC-V"}

def crc32_mpeg2(data):
    crc = 0xFFFFFFFF
    for b in data:
        crc ^= b << 24
        for _ in range(8):
            crc = ((crc << 1) ^ 0x04C11DB7) & 0xFFFFFFFF if crc & 0x80000000 else (crc << 1) & 0xFFFFFFFF
    return crc

def main(src, dst):
    d = open(src, "rb").read()
    if len(d) % 512:
        sys.exit("Taille invalide : pas un multiple de 512 octets")
    blocks, fams = [], set()
    for i in range(len(d) // 512):
        b = d[i * 512:(i + 1) * 512]
        m0, m1, flags, addr, size, num, total, fam = struct.unpack("<8I", b[:32])
        if (m0, m1) != (MAGIC0, MAGIC1) or struct.unpack("<I", b[508:])[0] != MAGIC_END:
            sys.exit(f"Bloc {i} invalide")
        fams.add(fam)
        blocks.append((addr, b[32:32 + size]))
    blocks.sort()
    base = blocks[0][0]
    end = max(a + len(p) for a, p in blocks)
    img = bytearray(b"\xff" * (end - base))
    for a, p in blocks:
        img[a - base:a - base + len(p)] = p
    open(dst, "wb").write(img)
    sp, reset = struct.unpack("<II", img[0x100:0x108])
    print(f"Famille    : {', '.join(FAMILIES.get(f, hex(f)) for f in fams)}")
    print(f"Blocs      : {len(blocks)}   Base : {base:#010x}   Taille : {len(img)} octets")
    print(f"Stage 2    : CRC {'OK' if crc32_mpeg2(img[:252]) == struct.unpack('<I', img[252:256])[0] else 'KO'}")
    print(f"Vecteurs   : SP={sp:#010x}  Reset={reset:#010x}")

if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit("Usage : uf2_to_bin.py entree.uf2 sortie.bin")
    main(*sys.argv[1:])
