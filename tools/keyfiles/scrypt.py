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


# --- IDEA (standard algorithm; byte order chosen to match StarCraft) -------
def idea_mul(a, b):
    a = a or 0x10000
    b = b or 0x10000
    return (a * b % 0x10001) & 0xFFFF


def idea_inv(x):
    if x <= 1:
        return x
    return pow(x, 0x10001 - 2, 0x10001) & 0xFFFF


def idea_enc_subkeys(key16_words):
    """52 encryption subkeys from 8 16-bit key words."""
    bits = 0
    for w in key16_words:
        bits = (bits << 16) | w
    z = []
    while len(z) < 52:
        for i in range(8):
            if len(z) < 52:
                z.append((bits >> (112 - 16 * i)) & 0xFFFF)
        bits = ((bits << 25) | (bits >> 103)) & ((1 << 128) - 1)
    return z


def idea_dec_subkeys(z):
    dk = []
    dk += [idea_inv(z[48]), (-z[49]) & 0xFFFF, (-z[50]) & 0xFFFF, idea_inv(z[51]), z[46], z[47]]
    for r in range(1, 8):
        b = 48 - 6 * r
        dk += [idea_inv(z[b]), (-z[b + 2]) & 0xFFFF, (-z[b + 1]) & 0xFFFF, idea_inv(z[b + 3]), z[b - 2], z[b - 1]]
    dk += [idea_inv(z[0]), (-z[1]) & 0xFFFF, (-z[2]) & 0xFFFF, idea_inv(z[3])]
    return dk


def idea_block(words4, k):
    x1, x2, x3, x4 = words4
    for r in range(8):
        s = k[6 * r:6 * r + 6]
        x1 = idea_mul(x1, s[0]); x2 = (x2 + s[1]) & 0xFFFF; x3 = (x3 + s[2]) & 0xFFFF; x4 = idea_mul(x4, s[3])
        t0 = idea_mul(x1 ^ x3, s[4]); t1 = idea_mul(((x2 ^ x4) + t0) & 0xFFFF, s[5]); t0 = (t0 + t1) & 0xFFFF
        x1 ^= t1; x4 ^= t0; t0 ^= x2; x2 = x3 ^ t1; x3 = t0
    s = k[48:52]
    return [idea_mul(x1, s[0]), (x3 + s[1]) & 0xFFFF, (x2 + s[2]) & 0xFFFF, idea_mul(x4, s[3])]


# --- StarCraft's key-file container -----------------------------------------
import struct as _st


def _sha_bytes(state):
    return _st.pack('<5I', *state)


class Ctx:
    """fcn.004816b0 (setup) + fcn.004818c0 (decrypt) + its inverse."""

    def __init__(self, key, word_order='be'):
        key = key.split(b'\0')[0] or b'\0'
        r = Rand(0x4FA7)
        pad = bytearray(r.next() & 0xFF for _ in range(0x70))
        buf = bytes(key[i % len(key)] for i in range(64))
        d = _sha_bytes(sha_transform(SHA_INIT, buf))
        for i in range(0x70):
            pad[i] ^= d[i % 20]
        self.pad = bytes(pad)
        self.word_order = word_order
        fmt = '>8H' if word_order == 'be' else '<8H'
        self.enc = idea_enc_subkeys(list(_st.unpack(fmt, self.pad[0:16])))
        self.dec = idea_dec_subkeys(self.enc)
        self.state = sha_transform(SHA_INIT, self.pad[48:112])

    def _idea(self, block8, keys):
        fmt = '>4H' if self.word_order == 'be' else '<4H'
        return _st.pack(fmt, *idea_block(list(_st.unpack(fmt, block8)), keys))

    def decrypt(self, data):
        size = len(data)
        if size <= 8 or (size - 8) % 64:
            return None
        n = size - 8
        state = list(self.state)
        out = bytearray()
        for j in range(n // 64):
            ks = _sha_bytes(state)
            c = data[64 * j:64 * j + 64]
            if j % 8 == 0:
                c = b''.join(self._idea(c[i:i + 8], self.dec) for i in range(0, 64, 8))
            p = bytes((c[k] - ks[(63 - k) % 20]) & 0xFF for k in range(64))
            if j % 16 == 0:
                state = sha_transform(state, p)
            out += p
        t = data[n:]
        if t[4] != 0 or _st.unpack('<I', t[:4])[0] != state[0]:
            return None
        return bytes(out[:n + t[5] - 64])

    def encrypt(self, plain):
        blocks = max(1, (len(plain) + 63) // 64)
        used = len(plain) - 64 * (blocks - 1)
        padded = plain + bytes(64 * blocks - len(plain))
        state = list(self.state)
        out = bytearray()
        for j in range(blocks):
            ks = _sha_bytes(state)
            p = padded[64 * j:64 * j + 64]
            c = bytes((p[k] + ks[(63 - k) % 20]) & 0xFF for k in range(64))
            if j % 8 == 0:
                c = b''.join(self._idea(c[i:i + 8], self.enc) for i in range(0, 64, 8))
            if j % 16 == 0:
                state = sha_transform(state, p)
            out += c
        return bytes(out) + _st.pack('<I', state[0]) + bytes([0, used, 0, 0])


def gid_key():
    """fcn.00480a40(20): 19 non-zero low bytes of rand() seeded 0x150B."""
    r = Rand(0x150B)
    out = bytearray()
    while len(out) < 19:
        b = r.next() & 0xFF
        if b:
            out.append(b)
    return bytes(out)
