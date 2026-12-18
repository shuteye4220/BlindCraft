"""StarCraft 1.16.1 key-file cipher (font.gid / font.clh / font.ccd), written
from StarCraft.exe's own routines (see docs/KEYFILES.md) and checked against
them in an emulator by emu_test.py. Development reference for the C++ port."""
M = 0xFFFFFFFF


def sar(x, n):
    x &= M
    return ((x | ~M) >> n) & M if x & 0x80000000 else x >> n


def rol_bz(x, n):  # Blizzard's rotate: shl | sar (sign bits leak in)
    return ((x << n) & M) | sar(x, 32 - n)


class Rand:  # MSVC rand()
    def __init__(self, seed):
        self.s = seed & M

    def next(self):
        self.s = (self.s * 0x343FD + 0x269EC3) & M
        return (self.s >> 16) & 0x7FFF


def sha_transform(state, block):
    """fcn.0042ae90: SHA-0 shape, little-endian words, Blizzard rotates."""
    import struct
    w = list(struct.unpack('<16I', block))
    for t in range(16, 80):
        w.append(w[t - 3] ^ w[t - 8] ^ w[t - 14] ^ w[t - 16])
    a, b, c, d, e = state
    for t in range(80):
        if t < 20:
            f, k = (b & c) | (~b & d), 0x5A827999
        elif t < 40:
            f, k = b ^ c ^ d, 0x6ED9EBA1
        elif t < 60:
            f, k = (b & c) | (b & d) | (c & d), 0x8F1BBCDC
        else:
            f, k = b ^ c ^ d, 0xCA62C1D6
        tmp = (rol_bz(a, 5) + (f & M) + e + w[t] + k) & M
        a, b, c, d, e = tmp, a, rol_bz(b, 30), c, d
    return [(x + y) & M for x, y in zip(state, (a, b, c, d, e))]


SHA_INIT = [0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0]
